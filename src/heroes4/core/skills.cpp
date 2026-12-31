/*
 * pico-heroes - see skills.h: what a skill needs, what a hero is offered at a new level, who chooses when nobody is asked, the classes,
 * and what the skills bring on the map: each morning, after a battle, in a town. What they do in a battle is in battle.cpp.
 *
 * How likely each skill is for a class is read from the player's own archives (table.skill_weights).
 * Elsewhere: Diplomacy and Charm (joins.cpp), Stealth (shade.cpp), the gifts of the higher classes (relics.cpp), places and schools that teach.
 *
 * The rules were learned from the reconstructed source of homm4-decomp and the game's own texts; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"
#include "skills.h"
#include "table.h"

#include <algorithm>
#include <numeric>
#include <strings.h>

namespace h4
{
    static_assert( sizeof( Hero::skill ) == skill::SKILLS );
    namespace skill
    {
        const char * const WORD[SKILLS] = { "tactics",   "toughness",    "scouting", "nobility", "life",    "order",  "death",      "chaos",      "nature",      "offense",   "defense", "leadership",
                                            "combat",    "archery",      "resistance", "pathfinding", "seamanship", "stealth", "estates", "mining", "diplomacy",  "healing",   "spirit",  "resurrection",
                                            "enchantment", "mind",       "charm",    "black",    "demonology", "necromancy", "conjuration", "pyromancy", "sorcery", "herbalism", "meditation", "summoning" };
        const char * const MASTERY[MOST + 1] = { "", "basic", "advanced", "expert", "master", "grandmaster" };
        const char * const CLASS[CLASSES] = { "knight",      "priest",      "lord",       "mage",           "death_knight", "necromancer", "thief",     "sorcerer",   "archer",         "druid",       "barbarian",  "crusader",
                                              "paladin",     "prophet",     "cardinal",   "monk",           "illusionist",  "battle_mage", "seer",      "wizard_king", "wizard",        "enchanter",   "reaver",     "assassin",
                                              "ninja",       "dark_lord",   "dark_priest", "shadow_mage",   "demonologist", "pyromancer",  "fireguard", "fire_diviner", "witch_king",   "heretic",     "lich",       "warlock",
                                              "warden",      "green_knight", "bard",      "beast_lord",     "summoner",     "guildmaster", "general",   "lord_commander", "warlord",    "ranger",      "field_marshal", "archmage" };
        namespace
        {
            constexpr uint16_t of( const int a, const int b = -1 )
            {
                return static_cast<uint16_t>( 1 << a | ( b < 0 ? 0 : 1 << b ) );
            }
            constexpr uint16_t MADE[CLASSES] = {
                of( TACTICS ), of( LIFE ), of( NOBILITY ), of( ORDER ), of( TACTICS ), of( DEATH ), of( SCOUTING ), of( CHAOS ), of( TOUGHNESS ), of( NATURE ), of( TOUGHNESS ),
                of( TACTICS, LIFE ), of( TOUGHNESS, LIFE ), of( SCOUTING, LIFE ), of( NOBILITY, LIFE ), of( LIFE, ORDER ),
                of( TACTICS, ORDER ), of( TOUGHNESS, ORDER ), of( SCOUTING, ORDER ), of( NOBILITY, ORDER ), of( ORDER, CHAOS ), of( ORDER, NATURE ),
                of( TACTICS, DEATH ), of( TOUGHNESS, DEATH ), of( SCOUTING, DEATH ), of( NOBILITY, DEATH ), of( LIFE, DEATH ), of( ORDER, DEATH ), of( DEATH, NATURE ),
                of( TACTICS, CHAOS ), of( TOUGHNESS, CHAOS ), of( SCOUTING, CHAOS ), of( NOBILITY, CHAOS ), of( LIFE, CHAOS ), of( DEATH, CHAOS ), of( CHAOS, NATURE ),
                of( TACTICS, NATURE ), of( TOUGHNESS, NATURE ), of( SCOUTING, NATURE ), of( NOBILITY, NATURE ), of( LIFE, NATURE ),
                of( SCOUTING, NOBILITY ), of( TACTICS, TOUGHNESS ), of( TACTICS, NOBILITY ), of( TOUGHNESS, NOBILITY ), of( TOUGHNESS, SCOUTING ), of( TACTICS, SCOUTING ),
                of( LIFE ) | of( ORDER ) | of( DEATH ) | of( CHAOS ) | of( NATURE ),
            };
            constexpr uint8_t FIRST[11][3] = { { TACTICS, DEFENSE, SKILLS }, { LIFE, HEALING, SKILLS }, { NOBILITY, ESTATES, SKILLS }, { ORDER, ENCHANTMENT, SKILLS }, { TACTICS, OFFENSE, SKILLS }, { DEATH, BLACK, SKILLS },
                                               { SCOUTING, STEALTH, SKILLS }, { CHAOS, CONJURATION, SKILLS }, { TOUGHNESS, ARCHERY, SKILLS }, { NATURE, HERBALISM, SKILLS }, { TOUGHNESS, FIGHTING, RESISTANCE } };

            /* how well the other must be known for each step of this one */
            struct Need
            {
                uint8_t of, at[MOST];
            };
            constexpr uint8_t EASY[MOST] = { 1, 1, 2, 2, 3 }, HIDDEN[MOST] = { 1, 2, 3, 4, 5 }, LEADS[MOST] = { 0, 0, 1, 2, 3 }, FINDS[MOST] = { 0, 0, 1, 2, 4 };
            constexpr uint8_t SCHOOL[2][MOST] = { { 0, 1, 2, 3, 5 }, { 0, 0, 1, 3, 5 } } /* a school: of its first and its second */, OF_SCHOOL[3][MOST] = { { 1, 2, 3, 4, 4 }, { 2, 3, 3, 4, 4 }, { 1, 1, 2, 2, 3 } };
            int needs( const int k, Need ( &to )[2] )
            {
                int n = 0;
                const auto add = [&]( const int of_, const uint8_t ( &at )[MOST] ) {
                    to[n].of = static_cast<uint8_t>( of_ );
                    memcpy( to[n++].at, at, MOST );
                };
                if ( k >= FAMILIES )
                    add( familyOf( k ), k >= HEALING ? OF_SCHOOL[( k - FAMILIES ) % 3] : k == STEALTH ? HIDDEN : EASY );
                else if ( k >= LIFE )
                    for ( int i = 0; i < 2; ++i )
                        add( FAMILIES + 3 * k + i, SCHOOL[i] );
                else if ( k == TACTICS )
                    add( OFFENSE, LEADS ), add( DEFENSE, LEADS );
                else if ( k == SCOUTING )
                    add( PATHFINDING, FINDS );
                else if ( k == NOBILITY )
                    add( ESTATES, LEADS ), add( MINING, LEADS );
                return n;
            }
            void sums( const uint8_t ( &has )[SKILLS], int ( &to )[FAMILIES] )
            {
                std::fill( to, to + FAMILIES, 0 );
                for ( int k = 0; k < SKILLS; ++k )
                    to[familyOf( k )] += has[k];
            }
        }

        uint16_t familiesOf( const int trade )
        {
            return trade >= 0 && trade < CLASSES ? MADE[trade] : 0;
        }
        bool lacks( const uint8_t ( &has )[SKILLS], const int k, const int to, uint8_t & need, uint8_t & well )
        {
            Need of_[2];
            for ( int i = 0, n = needs( k, of_ ); i < n; ++i )
                if ( const uint8_t at = of_[i].at[to - 1]; has[of_[i].of] < at ) {
                    need = of_[i].of;
                    well = at;
                    return true;
                }
            return false;
        }
        int families( const uint8_t ( &has )[SKILLS] )
        {
            return static_cast<int>( std::count_if( has, has + FAMILIES, []( const uint8_t v ) { return v != 0; } ) );
        }
        bool ripe( const uint8_t ( &has )[SKILLS], const int k )
        {
            const int is = has[k];
            if ( is >= MOST || ( !is && k < FAMILIES && families( has ) >= MOST ) )
                return false;
            Need need[2];
            for ( int i = needs( k, need ); i--; )
                if ( has[need[i].of] < need[i].at[is] )
                    return false;
            return true;
        }
        /* it is of the class whose families it knows the best; more families must be known better */
        int tradeOf( const uint8_t ( &has )[SKILLS], const int now )
        {
            int all[FAMILIES];
            sums( has, all );
            const auto fits = [&all]( const int trade ) {
                int n = 0, is = 0;
                for ( int k = 0; k < FAMILIES; ++k )
                    if ( MADE[trade] >> k & 1 )
                        ++n, is += all[k];
                return is - ( n < 2 ? 0 : n == 2 ? 1 : 3 );
            };
            int best = 0;
            for ( int i = 1; i < CLASSES; ++i )
                if ( fits( i ) >= fits( best ) )
                    best = i;
            return best < 11 || ( now < CLASSES && fits( best ) <= fits( now ) ) ? now : best;
        }
        void begins( const int basic, uint8_t ( &has )[SKILLS] )
        {
            for ( const uint8_t k : FIRST[std::clamp( basic, 0, 10 )] )
                if ( k < SKILLS )
                    has[k] = 1;
        }
    }

    using namespace skill;
    namespace
    {
        constexpr uint64_t NOT_ALIVE = 1ull << UNDEAD | 1ull << MACHINE | 1ull << ELEMENTAL;
        /* a school that is begun brings one of these */
        const char * const GIFT[5][5] = { { "bind wound", "bless", "holy armor" }, { "blur", "precision", "magic fist" }, { "curse", "poison", "raise skeletons", "ray of suffering" },
                                          { "bloodlust", "burning hands", "firebreathing", "haste", "magic arrow" }, { "nature haste", "stoneskin", "summon leprechaun", "summon sprite", "summon wolf" } };
        const char * const DEMON[] = { "summon imps", "summon cerberus", "summon ice demon", "summon venom spawn", "summon devils" };
        constexpr int8_t REVIVES_[MOST + 1] = { 0, 20, 30, 40, 45, 50 }, CALLS_UP[MOST + 1] = { 0, 10, 15, 20, 25, 30 };
        constexpr uint8_t DIGS[2][MOST + 1] = { { 0, 8, 8, 8, 12, 16 }, { 0, 0, 2, 4, 5, 6 } }; /* wood and ore, the others: for each level and nine, by 200 */
        constexpr int DUG = 200;
        const char * const CALLED[3][4] = { { "leprechaun", "sprite", "wolf", nullptr }, { "elf", "satyr", "white tiger", nullptr }, { "air elemental", "earth elemental", "fire elemental", "water elemental" } };
        const char * const RISEN[3] = { "skeleton", "ghost", "vampire" };
    }

    bool World::weights( const Store & s )
    {
        _weight = static_cast<uint8_t *>( bigAlloc( CLASSES * SKILLS ) );
        Table t( s, "table.skill_weights" );
        if ( !_weight || !t.rows ) {
            lastError = _weight ? "no table of the skills" : "no memory for the skills";
            return false;
        }
        memset( _weight, 0, CLASSES * SKILLS );
        uint8_t column[SKILLS + 1] = {};
        t.row();
        for ( uint32_t i = 1; i <= SKILLS; ++i )
            for ( int k = 0; k < SKILLS; ++k )
                if ( t.cell( i ).is( WORD[k] ) )
                    column[i] = static_cast<uint8_t>( k + 1 );
        int rows = 0;
        while ( t.row() )
            for ( int trade = 0; trade < CLASSES; ++trade )
                if ( t.cell( 0 ).is( CLASS[trade] ) ) {
                    ++rows;
                    for ( uint32_t i = 1; i <= SKILLS; ++i )
                        if ( column[i] )
                            _weight[trade * SKILLS + column[i] - 1] = static_cast<uint8_t>( t.number( i ) );
                }
        missing += rows != CLASSES || std::count( column, column + SKILLS + 1, 0 ) != 1;
        return true;
    }

    /* ---- what it learns ---- */
    int World::earned( const int hero ) const
    {
        const Deeds & d = _deeds[hero];
        int is = d.level;
        while ( is < LAST_LEVEL && d.experience >= h4::needs( is + 1 ) )
            ++is;
        return is;
    }
    void World::learnSkill( const int hero, const int k, const bool tells_ )
    {
        Hero & h = _map->hero[hero];
        if ( k < 0 || k >= SKILLS || h.skill[k] >= MOST )
            return;
        const int is = ++h.skill[k];
        if ( _spells ) {
            Tiding t = { Tiding::STUDIES, 0, static_cast<uint8_t>( k ), static_cast<uint16_t>( hero ), {} };
            std::fill( t.what, t.what + STACKS, Stack{ NONE, 0 } );
            int n = 0;
            const auto gets = [&]( const int spell ) {
                if ( spell >= 0 && learnSpell( hero, spell ) && n < STACKS )
                    t.what[n++] = { static_cast<uint16_t>( spell ), 1 };
            };
            if ( is == 1 && k >= LIFE && k <= NATURE ) {
                int all = 0, had = 0, one[5];
                for ( const char * const word : GIFT[k - LIFE] )
                    if ( const int spell = word ? spellOf( *this, word ) : -1; spell >= 0 ) {
                        one[all++] = spell;
                        had += _deeds[hero].known[spell >> 3] >> ( spell & 7 ) & 1;
                    }
                if ( all && !had )
                    gets( one[chance( static_cast<uint32_t>( all ) )] );
            }
            if ( k == NATURE || k == DEMONOLOGY )
                for ( const char * const word : DEMON )
                    if ( const int spell = spellOf( *this, word ); spell >= 0 && _spell[spell].level == is && h.skill[k == NATURE ? DEMONOLOGY : NATURE] >= is )
                        gets( spell );
            if ( n && tells_ )
                tide( t, eye );
        }
        const uint8_t was = h.trade;
        h.trade = static_cast<uint8_t>( tradeOf( h.skill, h.trade ) );
        if ( tells_ && h.trade != was && h.trade < CLASSES ) {
            Tiding t = { Tiding::CLASSED, 0, 0, static_cast<uint16_t>( hero ), {} };
            std::fill( t.what, t.what + STACKS, Stack{ NONE, 0 } );
            tide( t, eye );
        }
    }
    /* wounds stay the same part of its health */
    void World::levelUp( const int hero, const int k, const bool tells_ )
    {
        Deeds & d = _deeds[hero];
        const int was = 100 + 10 * ( d.level - 1 );
        ++d.level;
        d.hurt = static_cast<int16_t>( d.hurt * ( was + 10 ) / was );
        learnSkill( hero, k, tells_ );
    }

    /* ---- what is offered ---- */
    int World::weightOf( const int hero, const int k ) const
    {
        const Hero & h = _map->hero[hero];
        const int is = h.trade < CLASSES ? _weight[h.trade * SKILLS + k] : 1;
        return h.skill[k] ? std::max( is, 2 ) : is;
    }
    int World::choices( const int hero, uint8_t ( &to )[OFFERS] )
    {
        Hero & h = _map->hero[hero];
        int n = 0;
        const int many = families( h.skill );
        const auto free = [&]( const int k ) { return std::find( to, to + n, k ) == to + n && ( h.skill[k] || _map->mayLearn( k ) ) && skill::ripe( h.skill, k ); };
        const auto add = [&]( const int k ) { to[n++] = static_cast<uint8_t>( k ); };
        /* one step more in a family it knows: at first in one of its class, and better in another than those that are offered */
        const auto grows = [&]() {
            uint16_t in = 0, had = 0;
            for ( int k = 0; k < SKILLS; ++k )
                if ( h.skill[familyOf( k )] && free( k ) )
                    in = static_cast<uint16_t>( in | 1 << familyOf( k ) );
            if ( const uint16_t own = in & familiesOf( basicOf( hero ) ); n < 2 && own )
                in = own;
            for ( int i = 0; i < n; ++i )
                had = static_cast<uint16_t>( had | 1 << familyOf( to[i] ) );
            if ( in & ~had )
                in = static_cast<uint16_t>( in & ~had );
            uint8_t may_[SKILLS];
            int all = 0;
            for ( int k = 0; k < SKILLS; ++k )
                if ( in >> familyOf( k ) & 1 && h.skill[familyOf( k )] && free( k ) )
                    may_[all++] = static_cast<uint8_t>( k );
            if ( all )
                add( may_[chance( static_cast<uint32_t>( all ) )] );
        };
        /* any of these: weighed for its class, or each as likely as the others */
        const auto draws = [&]( const auto & fits, const bool weighed ) {
            int all = 0;
            const auto is = [&]( const int k ) { return !free( k ) || !fits( k ) ? 0 : weighed ? weightOf( hero, k ) : 1; };
            for ( int k = 0; k < SKILLS; ++k )
                all += is( k );
            if ( !all )
                return false;
            int at = static_cast<int>( chance( static_cast<uint32_t>( all ) ) ), k = 0;
            while ( ( at -= is( k ) ) >= 0 )
                ++k;
            add( k );
            return true;
        };
        const auto any = []( int ) { return true; };
        for ( int i = 0; i < 2 + ( many >= MOST ); ++i )
            grows();
        const int level = _deeds[hero].level;
        if ( n < OFFERS && level >= h.offered + 3 && _map->mayLearn( TOUGHNESS ) && free( TOUGHNESS ) )
            add( TOUGHNESS );
        bool anew = false;
        if ( n < OFFERS ) {
            if ( std::accumulate( h.skill, h.skill + SKILLS, 0 ) / 6 < many )
                grows();
            else if ( many < MOST ) {
                draws( [&]( const int k ) { return k < FAMILIES && !h.skill[k]; }, true );
                anew = true;
            }
        }
        if ( n < 2 || anew )
            while ( n < OFFERS && ( draws( any, true ) || draws( any, false ) ) )
                ;
        if ( std::find( to, to + n, TOUGHNESS ) != to + n )
            h.offered = static_cast<uint8_t>( level );
        return n;
    }
    /* who chooses for himself: toughness and resistance as it grows, else by chance */
    int World::likes( const int hero, const uint8_t ( &from )[OFFERS], const int n )
    {
        const Hero & h = _map->hero[hero];
        const int level = _deeds[hero].level;
        for ( const auto & [k, by] : { std::pair<int, int>{ TOUGHNESS, 3 }, std::pair<int, int>{ RESISTANCE, 6 } } )
            if ( std::find( from, from + n, k ) != from + n && h.skill[k] < level / by )
                return k;
        return n ? from[chance( static_cast<uint32_t>( n ) )] : -1;
    }
    void World::ripens( const int hero )
    {
        for ( const int to = earned( hero ); _deeds[hero].level < to; ) {
            uint8_t from[OFFERS];
            const int n = choices( hero, from );
            levelUp( hero, likes( hero, from, n ), false );
        }
    }
    int World::ripe() const
    {
        const auto in = [this]( const Stack ( &s )[STACKS] ) {
            for ( const Stack & k : s )
                if ( k.what != NONE && k.what & HERO && _deeds[k.what & ~HERO].level < earned( k.what & ~HERO ) )
                    return k.what & ~HERO;
            return -1;
        };
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there && _army[i].owner == eye )
                if ( const int is = in( _army[i].stack ); is >= 0 )
                    return is;
        for ( int i = 0; i < _towns; ++i )
            if ( where( _town[i] ).owner == eye )
                if ( const int is = in( _town[i].stack ); is >= 0 )
                    return is;
        return -1;
    }

    /* ---- what the person is told afterwards ---- */
    void World::tide( const Tiding & t, const int player )
    {
        if ( !human( player ) || _tides >= static_cast<int>( sizeof _tide / sizeof *_tide ) )
            return;
        _tide[_tides] = t;
        _tide[_tides++].whose = static_cast<uint8_t>( player & 15 );
    }
    bool World::tidings( Say & s )
    {
        /* who rose and what was learnt first, then the news (heroes in prison), then what was taken: the game's order (the film has the prison before the spoils) */
        const auto next = [this]( const bool spoils ) {
            int i = 0;
            while ( i < _tides && ( _tide[i].whose != eye || ( _tide[i].kind == Tiding::SPOILS ) != spoils ) )
                ++i;
            return i;
        };
        int is = next( false );
        if ( is >= _tides ) {
            if ( unheard( s ) )
                return true;
            is = next( true );
        }
        if ( is >= _tides )
            return false;
        const Tiding t = _tide[is];
        std::copy( _tide + is + 1, _tide + _tides, _tide + is );
        --_tides;
        memset( static_cast<void *>( &s ), 0, sizeof s );
        s.kind = Say::TELLS;
        if ( t.kind == Tiding::SPOILS ) { /* the game's window: an artifact is given to the hero one chooses; they are with the first heroes already, as its button leaves them */
            s.layout = Say::BOOTY;
            phrase( "post_combat_booty_title", s.title, sizeof s.title );
            int n = 0;
            for ( const Stack & k : t.what )
                n += k.what != NONE;
            phrase( n == 1 ? "post_combat_booty_text_singular" : "post_combat_booty_text_plural", s.text, sizeof s.text );
            for ( const Stack & k : t.what )
                if ( k.what != NONE && s.icons < 5 ) {
                    Say::Icon & i = s.icon[s.icons];
                    looks( k.what, i.set, i.name );
                    s.of[s.icons++] = static_cast<int16_t>( k.what );
                }
            s.of[Say::ALLOTTED] = s.icons;
            for ( int i = 0, seen = 0; t.hero < _armies && i < STACKS && s.icons < 8; ++i )
                if ( const Stack & k = _army[t.hero].stack[i]; k.what != NONE && k.what & HERO && !_deeds[k.what & ~HERO].dead ) {
                    const int hero = k.what & ~HERO;
                    Say::Icon & to = s.icon[s.icons];
                    to = {};
                    to.set = static_cast<Say::Set>( Say::FACE + schoolOf( hero ) % TOWNS );
                    to.name = _map->hero[hero].face;
                    s.of[Say::SEAT + seen++] = static_cast<int16_t>( i );
                    s.of[s.icons++] = static_cast<int16_t>( hero );
                }
            return true;
        }
        const Hero & h = _map->hero[t.hero];
        const char * const name = h.name[0] ? h.name : "a hero";
        static const char * const TEXT[] = { "hero_learned_spell.misc", "resurrection.misc", "necromancy.misc", "enemy_charm_result", "enemy_diplomacy_result", "hero_new_class_text.misc" };
        phrase( TEXT[t.kind], s.text, sizeof s.text );
        if ( t.kind == Tiding::CLASSED ) {
            char key[40], word[40];
            const size_t n = strlen( s.text );
            snprintf( key, sizeof key, "description_%s", CLASS[h.trade] );
            snprintf( s.text + n, sizeof s.text - n, "\n\n" );
            phrase( key, s.text + n + 2, static_cast<uint32_t>( sizeof s.text - n - 2 ) );
            if ( !phrase( CLASS[h.trade], word, sizeof word ) )
                snprintf( word, sizeof word, "%s", CLASS[h.trade] );
            replaced( s.text, sizeof s.text, "%hero_class", word );
            snprintf( word, sizeof word, "%d", _deeds[t.hero].level );
            replaced( s.text, sizeof s.text, "%level", word );
            s.lives = true;
            s.of[0] = static_cast<int16_t>( schoolOf( t.hero ) % TOWNS );
            called( s.row[0], sizeof s.row[0], static_cast<uint16_t>( HERO | t.hero ) );
            s.tune = "dialogue.new_class";
        }
        if ( t.kind == Tiding::CHARMED || t.kind == Tiding::BRIBED )
            phrase( t.kind == Tiding::CHARMED ? "enemy_charm_result_title" : "enemy_diplomacy_result_title", s.title, sizeof s.title );
        char list[200] = "", as[48];
        uint32_t at = 0;
        if ( t.kind == Tiding::STUDIES ) { /* who, then what */
            Say::Icon & i = s.icon[s.icons++];
            i = {};
            i.set = static_cast<Say::Set>( Say::FACE + schoolOf( t.hero ) % TOWNS );
            i.name = h.face;
            snprintf( i.words, sizeof i.words, "%s", name );
        }
        if ( t.kind == Tiding::RETURNS || t.kind == Tiding::RISES ) { /* the game's window: the skill, then who lives again or who was raised */
            s.layout = t.kind == Tiding::RETURNS ? Say::REVIVED : Say::RAISED;
            Say::Icon & i = s.icon[s.icons++];
            i = {};
            i.set = static_cast<Say::Set>( Say::SKILL + familyOf( t.skill ) );
            i.name = Store::hash( WORD[t.skill], static_cast<uint32_t>( strlen( WORD[t.skill] ) ) );
            i.well = h.skill[t.skill];
            nameOfSkill( t.skill, i.words, sizeof i.words );
        }
        for ( const Stack & k : t.what ) {
            if ( k.what == NONE || s.icons >= sizeof s.icon / sizeof *s.icon )
                continue;
            Say::Icon & i = s.icon[s.icons++];
            i.well = 0;
            i.framed = false;
            const char * const between = at ? ", " : "";
            if ( t.kind == Tiding::STUDIES ) {
                const Spell & is = _spell[k.what];
                i.set = static_cast<Say::Set>( Say::SPELL + std::min<int>( is.school, 4 ) );
                i.name = is.icon;
                snprintf( i.words, sizeof i.words, "%s", is.name );
                at += static_cast<uint32_t>( snprintf( list + at, sizeof list - at, "%s%s", between, is.name ) );
            }
            else {
                const Creature & c = _creature[k.what];
                i.set = Say::CREATURE;
                i.name = Store::hash( c.word, static_cast<uint32_t>( strlen( c.word ) ) );
                snprintf( i.words, sizeof i.words, "%d", k.many );
                at += static_cast<uint32_t>( snprintf( list + at, sizeof list - at, "%s%d %s", between, k.many, k.many == 1 && c.one[0] ? c.one : c.name ) );
            }
            at = std::min<uint32_t>( at, sizeof list - 1 );
        }
        replaced( s.text, sizeof s.text, "%spell_list", list );
        replaced( s.text, sizeof s.text, "%creatures", list );
        replaced( s.text, sizeof s.text, "%Hero_name", name );
        replaced( s.text, sizeof s.text, "%hero_name", name );
        speaks( s.text, sizeof s.text, h.man );
        if ( t.kind == Tiding::STUDIES ) {
            nameOfSkill( t.skill, as, sizeof as );
            replaced( s.text, sizeof s.text, "%skill_name", as );
        }
        return true;
    }
    void World::nameOfSkill( const int k, char * const to, const uint32_t room ) const
    {
        static const char * const KEY[SKILLS] = { "Tactics",       "Toughness", "Scouting", "Nobility",  "Life_Magic", "Order_Magic", "Death_Magic", "Chaos_Magic", "Nature_Magic", "Offense",      "Defense",    "Leadership",
                                                  "Combat",        "Archery",   "Magic_Resistance", "Pathfinding", "Seamanship", "Stealth", "Estates", "Mining", "Diplomacy", "Healing",      "Spirituality", "Resurrection",
                                                  "Enchantment",   "Wizardry",  "Charm",    "Occultism", "Demonology", "Necromancy",  "Conjuration", "Pyromancy",   "Sorcery",      "Herbalism",    "Meditation", "Summoning" };
        char key[32];
        snprintf( key, sizeof key, "%s.skill", KEY[k] );
        if ( !phrase( key, to, room ) )
            snprintf( to, room, "%s", WORD[k] );
        for ( size_t n = strlen( to ); n && to[n - 1] == ' '; ) /* one of them ends with two */
            to[--n] = 0;
    }

    void World::titleOfSkill( const int k, const int well, char * const to, const uint32_t room ) const
    {
        char key[40];
        snprintf( key, sizeof key, "%s_%s", WORD[k], MASTERY[std::clamp<int>( well, 1, MOST )] );
        to[0] = 0;
        Table t( *_store, "table.skills" );
        while ( t.row() )
            if ( t.cell( 0 ).is( key ) )
                copy( to, room, t.cell( 1 ) );
        if ( !to[0] )
            nameOfSkill( k, to, room );
    }

    void World::tellSkill( const int hero, const int k, Say & s ) const
    {
        char key[40];
        const int well = _map->hero[hero].skill[k];
        snprintf( key, sizeof key, "%s_%s", WORD[k], MASTERY[well] );
        Table t( *_store, "table.skills" );
        while ( t.row() )
            if ( t.cell( 0 ).is( key ) ) {
                copy( s.title, sizeof s.title, t.cell( 1 ) );
                copy( s.text, sizeof s.text, t.cell( 2 ) );
            }
        s.icons = 1;
        s.icon[0].well = static_cast<uint8_t>( well );
        s.icon[0].framed = false;
        s.icon[0].set = static_cast<Say::Set>( Say::SKILL + familyOf( k ) );
        s.icon[0].name = Store::hash( WORD[k], static_cast<uint32_t>( strlen( WORD[k] ) ) );
    }

    /* ---- in an army ---- */
    int World::bestOf( const Stack ( &s )[STACKS], const int k, int * const who ) const
    {
        int is = 0;
        for ( const Stack & a : s )
            if ( a.what != NONE && a.what & HERO && !_deeds[a.what & ~HERO].dead && _map->hero[a.what & ~HERO].skill[k] > is ) {
                is = _map->hero[a.what & ~HERO].skill[k];
                if ( who )
                    *who = a.what & ~HERO;
            }
        return is;
    }
    int World::eases( const Stack ( &s )[STACKS] ) const
    {
        static const uint8_t LESS[MOST + 1] = { 0, 25, 50, 100, 100, 100 };
        return LESS[bestOf( s, PATHFINDING )];
    }

    /* ---- the morning of who is alive ---- */
    void World::pays( const int hero, int32_t ( &to )[MATERIALS] ) const
    {
        const Deeds & d = _deeds[hero];
        const Hero & h = _map->hero[hero];
        if ( d.dead )
            return;
        const int by = d.level + 9, date = day + 1;
        to[GOLD] += 100 * h.skill[ESTATES] * by / 10;
        for ( int k = WOOD; k < MATERIALS; ++k ) {
            const int all = DIGS[k > ORE][h.skill[MINING]] * by, rest = all % DUG;
            to[k] += all / DUG;
            if ( rest ) { /* the rest comes as one piece on some of the days, each material on others */
                const int every = DUG / rest, on = date + ( k <= ORE ? every * ( k - WOOD ) / 2 : every * ( k - CRYSTAL ) / 4 );
                to[k] += on * rest / DUG > ( on - 1 ) * rest / DUG;
            }
        }
        worn( hero, [&]( const Boon & b ) {
            if ( b.what >= B_PAYS )
                to[b.what - B_PAYS] += b.n;
        } );
    }
    void World::wakes( const int hero, const int owner, Stack ( &with )[STACKS] )
    {
        Deeds & d = _deeds[hero];
        const Hero & h = _map->hero[hero];
        if ( d.dead )
            return;
        int32_t brings[MATERIALS] = {};
        pays( hero, brings );
        for ( int k = 0; k < MATERIALS; ++k )
            gain( owner, k, brings[k] );
        if ( const int is = std::min<int>( h.skill[skill::SUMMONING] + trained( hero, "summoning" ), MOST ) ) {
            d.calls = static_cast<uint16_t>( std::min( d.calls + 10 * is, 60000 ) );
            for ( int k = ( is - 1 ) / 2; k >= 0; --k ) {
                int may_[4], n = 0;
                for ( const char * const word : CALLED[k] )
                    for ( int c = 0; c < _creatures && word; ++c )
                        if ( !strcasecmp( _creature[c].word, word ) &&
                             std::any_of( with, with + STACKS, [c]( const Stack & s ) { return s.what == NONE || s.what == c; } ) )
                            may_[n++] = c;
                if ( !n )
                    continue;
                const int c = may_[chance( static_cast<uint32_t>( n ) )], cost = std::max<int>( _creature[c].experience, 1 );
                if ( const int come = d.calls / cost; come && into( with, static_cast<uint16_t>( c ), come ) )
                    d.calls = static_cast<uint16_t>( d.calls - come * cost );
                break;
            }
        }
        if ( const int most = mostPoints( hero ); d.points < most ) {
            int more_ = 2;
            for ( int k = skill::HEALING; k < SKILLS; k += 3 )
                more_ += 2 * h.skill[k];
            d.points = static_cast<int16_t>( std::min( d.points + more_ + boon( hero, B_SPRING ), most ) );
        }
    }

    /* the undead transformer of a town. Its building says who becomes what: the first two levels skeletons, the third ghosts, the fourth vampires. How many is said nowhere:
       by their experience, as necromancy counts, and never more than there were (a guess; "You don't have enough experience" is the game's word when none comes of it) */
    int World::transforms( const int town, const int row, const int slot, const bool does )
    {
        Stack * const all = slot >= 0 && slot < STACKS ? rowOf( town, row, false ) : nullptr;
        if ( !all )
            return -1;
        Stack & s = all[slot];
        if ( s.what == NONE || s.what & HERO || !s.many || abilities( _creature[s.what].word ) & NOT_ALIVE )
            return -1;
        const int level = _creature[s.what].level;
        const char * const to = RISEN[level <= 2 ? 0 : level == 3 ? 1 : 2];
        for ( int c = 0; c < _creatures; ++c )
            if ( const int one = _creature[c].experience; one && !strcasecmp( _creature[c].word, to ) ) {
                const int n = std::min<int>( s.many, ( s.many * _creature[s.what].experience + one / 2 ) / one );
                if ( does && n )
                    s = { static_cast<uint16_t>( c ), static_cast<uint16_t>( n ) };
                return n;
            }
        return -1;
    }

    /* ---- after a battle that was won ---- */
    void World::afterwards( Stack ( &won )[STACKS], const Stack ( &own )[STACKS], const Stack ( &theirs )[STACKS], const int player )
    {
        const auto lives = [this]( const Stack & s ) { return s.what != NONE && !( s.what & HERO ) && s.many && !( abilities( _creature[s.what].word ) & NOT_ALIVE ); };
        int who = -1;
        /* the skill, and the artifacts that help it or stand for it */
        const auto helped = [&]( const int k, const char * const word, const int8_t * const by, int & hero ) {
            int best = 0;
            for ( const Stack & s : won )
                if ( const int h = s.what != NONE && s.what & HERO && !_deeds[s.what & ~HERO].dead ? s.what & ~HERO : -1; h >= 0 )
                    if ( const int is = by[_map->hero[h].skill[k]] + trained( h, word ); is > best ) {
                        best = is;
                        hero = h;
                    }
            return best;
        };
        if ( const int is = helped( RESURRECTION, "resurrection", REVIVES_, who ) ) {
            Tiding t = { Tiding::RETURNS, 0, RESURRECTION, static_cast<uint16_t>( who ), {} };
            int n = 0;
            std::fill( t.what, t.what + STACKS, Stack{ NONE, 0 } );
            for ( const Stack & s : own )
                if ( const int back = lives( s ) ? s.many * is / 100 : 0; back && into( won, s.what, back ) )
                    t.what[n++] = { s.what, static_cast<uint16_t>( back ) };
            if ( n )
                tide( t, player );
        }
        if ( const int part_ = helped( NECROMANCY, "necromancy", CALLS_UP, who ) ) {
            const int is = std::max<int>( _map->hero[who].skill[NECROMANCY], 1 );
            int limit = 40 * is, worth = 0, dead = 0;
            limit += limit * ( _deeds[who].level - 1 ) / 10;
            for ( const Stack & s : theirs )
                if ( const int part = lives( s ) ? s.many * _creature[s.what].experience * part_ / 100 : 0 ) {
                    dead += s.many;
                    worth += part;
                }
            worth = std::min( worth, limit );
            for ( int k = is == MOST ? 2 : is > 2; k >= 0 && worth; --k )
                for ( int c = 0; c < _creatures; ++c )
                    if ( const int one = _creature[c].experience; !strcasecmp( _creature[c].word, RISEN[k] ) && one && one <= worth ) {
                        const int n = std::min( ( worth + one / 2 ) / one, dead );
                        if ( n && into( won, static_cast<uint16_t>( c ), n ) ) {
                            Tiding t = { Tiding::RISES, 0, NECROMANCY, static_cast<uint16_t>( who ), { { static_cast<uint16_t>( c ), static_cast<uint16_t>( n ) } } };
                            std::fill( t.what + 1, t.what + STACKS, Stack{ NONE, 0 } );
                            tide( t, player );
                        }
                        k = -1;
                        break;
                    }
        }
    }

    /* ---- the towns: the best of those who took it as theirs makes its creatures come faster ---- */
    int World::playerOf( const int hero ) const
    {
        const auto in = [hero]( const Stack ( &s )[STACKS] ) { return std::any_of( s, s + STACKS, [hero]( const Stack & k ) { return k.what == ( HERO | hero ); } ); };
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there && in( _army[i].stack ) )
                return _army[i].owner;
        for ( int i = 0; i < _towns; ++i )
            if ( in( _town[i].stack ) )
                return where( _town[i] ).owner;
        for ( int i = 0; i < caravans(); ++i )
            if ( in( caravan( i ).stack ) )
                return caravan( i ).owner;
        return _convoys && in( _convoys->load ) ? me : NOBODY;
    }
    int World::governor( const int town ) const
    {
        const int owner = where( _town[town] ).owner;
        int best = -1;
        const auto more = [this]( const int a, const int b ) {
            const int x = _map->hero[a].skill[NOBILITY], y = b < 0 ? 0 : _map->hero[b].skill[NOBILITY];
            return x != y ? x > y : b >= 0 && _deeds[a].leads > _deeds[b].leads;
        };
        for ( uint32_t i = 0; i < _map->heroes && owner < PLAYERS; ++i )
            if ( const Hero & h = _map->hero[i]; h.town == town + 1 && more( static_cast<int>( i ), best ) && !_deeds[i].dead && playerOf( static_cast<int>( i ) ) == owner )
                best = static_cast<int>( i );
        return best;
    }
    /* it stays with the first one, but goes where it is of more use */
    void World::settles( const int town, const Stack ( &s )[STACKS] )
    {
        if ( town >= 255 )
            return;
        for ( const Stack & k : s )
            if ( k.what != NONE && k.what & HERO && !_deeds[k.what & ~HERO].dead ) {
                const int hero = k.what & ~HERO, now = _map->hero[hero].town - 1;
                if ( now == town || ( now >= 0 && now < _towns && governor( now ) == hero ) )
                    continue;
                const int there = governor( town );
                if ( now < 0 || there < 0 || _map->hero[there].skill[NOBILITY] < _map->hero[hero].skill[NOBILITY] )
                    _map->hero[hero].town = static_cast<uint8_t>( town + 1 );
            }
    }
}
