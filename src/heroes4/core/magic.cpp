/*
 * pico-heroes - see magic.h: the spells as the archives have them, who knows them and where they are learned.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "magic.h"
#include "skills.h"
#include "table.h"

#include <algorithm>
#include <strings.h>

namespace h4
{
    namespace
    {
        constexpr int SCHOOLS_ = 4; /* where the schools lie among the skills */
        constexpr uint8_t WELLS[5] = { 21, 24, 27, 30, 33 }, POWERS[5] = { 22, 25, 28, 31, 34 };
        constexpr int SORCERY = 32;

        const struct
        {
            const char * word;
            Does does;
            Ill ill = ILLS;
            uint8_t turns = 255, reach = 0;
            const char * missile = nullptr;
        } WHAT[] = {
            { "bless", PUTS, BLESSED }, { "mass bless", PUTS, BLESSED }, { "curse", PUTS, CURSED }, { "mass curse", PUTS, CURSED }, { "weakness", PUTS, WEAK }, { "mass weakness", PUTS, WEAK },
            { "bloodlust", PUTS, LUSTY }, { "bloodfrenzy", PUTS, LUSTY }, { "firebreathing", PUTS, FLAMING }, { "haste", PUTS, HASTED }, { "nature haste", PUTS, HASTED }, { "mass haste", PUTS, HASTED },
            { "slayer", PUTS, SLAYING }, { "mass slayer", PUTS, SLAYING }, { "confusion", PUTS, CONFUSED, 1 }, { "cloud of confusion", BURSTS, CONFUSED, 1, 4 }, { "first strike", PUTS, FIRST },
            { "mass first strike", PUTS, FIRST }, { "snake strike", PUTS, FIRST }, { "mass snake strike", PUTS, FIRST }, { "misfortune", PUTS, UNLUCKY }, { "mass misfortune", PUTS, UNLUCKY },
            { "spell shackle", PUTS, SHACKLED }, { "mana flare", PUTS, FLARING }, { "magic mirror", PUTS, MIRRORED }, { "reflexes", PUTS, QUICK }, { "ray of suffering", PUTS, RAYED },
            { "slow", PUTS, SLOWED }, { "order slow", PUTS, SLOWED }, { "mass slow", PUTS, SLOWED }, { "sorrow", PUTS, SAD }, { "mass sorrow", PUTS, SAD }, { "fear", PUTS, DREADED },
            { "magic leech", PUTS, LEECHED }, { "vampiric touch", PUTS, THIRSTY }, { "evil hour", PUTS, UNHOLY }, { "holy armor", PUTS, ARMOURED }, { "divine aura", PUTS, HARDENED },
            { "celestial armor", PUTS, SHIELDED }, { "divine protection", PUTS, DEFENDER }, { "holy retribution", PUTS, RETRIBUTES }, { "song of peace", PUTS, PEACEFUL, 1 },
            { "spiritual fervor", PUTS, GLAD }, { "mass spiritual fervor", PUTS, GLAD }, { "prayer", PUTS, PRAYED }, { "guardian angel", PUTS, GUARDED }, { "sanctuary", PUTS, HALLOWED, 3 },
            { "protection from order", PUTS, ORDER_SAFE }, { "protection from death", PUTS, DEATH_SAFE }, { "protection from chaos", PUTS, CHAOS_SAFE }, { "protection from nature", PUTS, NATURE_SAFE },
            { "mass protection from order", PUTS, ORDER_SAFE }, { "mass protection from death", PUTS, DEATH_SAFE }, { "mass protection from chaos", PUTS, CHAOS_SAFE },
            { "mass protection from nature", PUTS, NATURE_SAFE }, { "giant strength", PUTS, GIANT }, { "dragon strength", PUTS, DRAGON }, { "stoneskin", PUTS, STONY }, { "terrain walk", PUTS, SURE_FOOTED },
            { "fortune", PUTS, LUCKY }, { "mass fortune", PUTS, LUCKY }, { "summon stinkbug", PUTS, SWARMED, 1 }, { "anti magic", PUTS, CLOSED }, { "blur", PUTS, BLURRED }, { "mass blur", PUTS, BLURRED },
            { "precision", PUTS, PRECISE }, { "mass precision", PUTS, PRECISE }, { "cowardice", PUTS, COWARD, 3 }, { "flight", PUTS, WINGED }, { "power drain", PUTS, DRAINED }, { "forgetfulness", PUTS, FORGETS },
            { "berserk", PUTS, BERSERK }, { "blind", PUTS, BLIND, 3 }, { "hypnotize", PUTS, CHARMED, 3 }, { "pain mirror", PUTS, PAINFUL }, { "regeneration", PUTS, RENEWED }, { "terror", PUTS, SCARED, 2 },
            { "martyr", PUTS, PROTECTED }, { "sacred ground", FORBIDS },
            { "poison", SICKENS }, { "plague", SICKENS },
            { "magic arrow", HARMS, ILLS, 255, 0, "magic_arrow" }, { "fire bolt", HARMS, ILLS, 255, 0, "fire_bolt" }, { "ice bolt", HARMS, ILLS, 255, 0, "ice_bolt" }, { "magic fist", HARMS, ILLS, 255, 0, "magic_fist" },
            { "lightning", HARMS }, { "implosion", HARMS }, { "disintegrate", HARMS }, { "holy word", HARMS }, { "divine retribution", HARMS }, { "armageddon", HARMS },
            { "fireball", BURSTS, ILLS, 255, 4, "fireball" }, { "inferno", BURSTS, ILLS, 255, 7, "fireball" }, { "fire ring", ENCIRCLES, ILLS, 255, 4 }, { "chain lightning", CHAINS }, { "burning hands", SPARKS, ILLS, 255, 8 },
            { "life drain", DRAINS }, { "hand of death", KILLS }, { "banish", BANISHES }, { "bind wound", HEALS }, { "heal", HEALS }, { "mass healing", HEALS }, { "divine intervention", INTERVENES },
            { "resurrection", REVIVES }, { "raise skeletons", RAISES }, { "raise ghost", RAISES }, { "raise vampires", RAISES }, { "animate dead", RAISES }, { "death call", RAISES },
            { "illusionary ally", COPIES }, { "clone", COPIES }, { "sacrifice", SACRIFICES }, { "summon demon", SUMMONS },
            { "dispel", ENDS }, { "mass dispel", ENDS }, { "cancellation", ENDS, BLESSED }, { "mass cancellation", ENDS, BLESSED }, { "exorcism", ENDS, CURSED }, { "mass exorcism", ENDS, CURSED },
            { "steal enchantment", STEALS }, { "steal all enchantments", STEALS }, { "displacement", SHOVES, ILLS, 255, 8 }, { "teleport", TELEPORTS },
            /* of potions; TONIC: turns is the bit */
            { "acid", PUTS, RAYED }, { "despair", BURSTS, SAD, 255, 3 }, { "speed", PUTS, HASTED }, { "strength", PUTS, LUSTY }, { "quickness", PUTS, QUICK, 2 }, { "immortality", PUTS, GUARDED }, { "mana", FILLS_UP },
            { "simple healing", HEALS }, { "holy water", HALLOWS }, { "health boost", TONIC, ILLS, HARDY }, { "freeze", TONIC, ILLS, ICY }, { "fire resistance", TONIC, ILLS, FIREPROOF }, { "poison attack", TONIC, ILLS, VENOMOUS },
            { "magic resistance", TONIC, ILLS, WARDED }, { "smoke", TONIC, ILLS, SMOKED, 3 }, { "bind flyer", TONIC, ILLS, GROUNDED }, { "choking gas", TONIC, ILLS, CHOKED },
        };

        /* The maps count the spells by the letters of their names, which the game changed for some afterwards; those of the end came later. 187 is the last a map can have */
        const struct
        {
            const char *word, *stood;
        } STOOD[] = { { "choking gas", "gas" }, { "blur", "phantom" }, { "immortality", "prefer" }, { "mass blur", "random" }, { "endurance", "restore" }, { "stone gaze", "stoneskin z" }, { "summon elf", "summon a a" },
                      { "summon tiger", "summon a b" }, { "summon venom spawn", "summon demon y" }, { "summon devils", "summon demon z" }, { "frozen", "z 1" }, { "summon waspwort", "z 2" }, { "robe of the guardian", "z 3" }, { "vampirism", "z 4" },
                      { "sacrifice client", "z 5" }, { "physical protection", "z 8" }, { "ranged protection", "z 9" }, { "precognition", "z 91" } };
        const char * stoodAs( const char * const word )
        {
            for ( const auto & s : STOOD )
                if ( !strcmp( s.word, word ) )
                    return s.stood;
            return word;
        }
        const char * const SCHOOL[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
    }

    bool World::spells( const Store & s )
    {
        _spell = static_cast<Spell *>( bigAlloc( SPELL_ROOM * sizeof( Spell ) ) );
        Table t( s, "table.spells" );
        if ( !_spell || !t.rows ) {
            lastError = "no memory for the spells";
            return false;
        }
        t.row();
        t.row();
        while ( t.row() && _spells < SPELL_ROOM ) {
            if ( !t.cell( 0 ).n )
                continue;
            Spell n = {};
            copy( n.word, sizeof n.word, t.cell( 0 ) );
            n.icon = Store::hash( t.cell( 0 ).s, t.cell( 0 ).n );
            for ( char * c = n.word; *c; ++c )
                *c = *c == '_' ? ' ' : *c >= 'A' && *c <= 'Z' ? static_cast<char>( *c + 32 ) : *c;
            copy( n.name, sizeof n.name, t.cell( 1 ) );
            n.level = static_cast<uint8_t>( t.number( 3 ) );
            n.cost = static_cast<uint8_t>( t.number( 4 ) );
            n.school = TOWNS;
            for ( uint8_t k = 0; k < TOWNS; ++k )
                if ( t.cell( 5 ).is( SCHOOL[k] ) )
                    n.school = k;
            n.base = static_cast<int16_t>( t.number( 6 ) );
            n.more = static_cast<int16_t>( t.number( 7 ) );
            n.per = static_cast<uint8_t>( std::max<uint32_t>( t.number( 8 ), 1 ) );
            n.summons = -1;
            for ( int c = 0; c < _creatures && t.cell( 9 ).n; ++c )
                if ( t.cell( 9 ).is( _creature[c].word ) )
                    n.summons = static_cast<int16_t>( c );
            for ( uint32_t k = ADVENTURE; k <= TEACHABLE; ++k )
                n.marks |= t.cell( 10 + k ).n ? 1u << k : 0;
            n.marks |= ( t.cell( 37 ).n ? 1u << WANTED : 0 ) | ( t.cell( 41 ).n ? 1u << TO_ALL : 0 );
            n.ill = ILLS;
            for ( const auto & w : WHAT )
                if ( !strcmp( w.word, n.word ) ) {
                    n.does = w.does;
                    n.ill = w.ill;
                    n.turns = w.turns;
                    n.reach = w.reach;
                    n.missile = w.missile;
                }
            if ( n.does == NOTHING_YET && n.summons >= 0 )
                n.does = SUMMONS;
            int at = _spells++;
            for ( ; at && strcmp( stoodAs( _spell[at - 1].word ), stoodAs( n.word ) ) > 0; --at )
                _spell[at] = _spell[at - 1];
            _spell[at] = n;
        }
        return true;
    }
    const Spell & World::spell( const int i ) const
    {
        return _spell[i];
    }
    int spellOf( const World & w, const char * const word )
    {
        for ( int i = 0; i < w.spells(); ++i )
            if ( !strcmp( w.spell( i ).word, word ) )
                return i;
        return -1;
    }

    /* ---- heroes ---- */
    /* a new one, or one of the map: that says what it knows, or it knows what its class begins with; the levels it has more than that taught it something */
    void World::taught( const int hero )
    {
        Hero & h = _map->hero[hero];
        Deeds & d = _deeds[hero];
        h.first = static_cast<uint8_t>( basicOf( hero ) + 1 );
        uint8_t own[skill::SKILLS] = {};
        skill::begins( h.trade, own );
        for ( int i = 0; i < _spells && i < 188; ++i )
            if ( h.known[i >> 3] >> ( i & 7 ) & 1 && _spell[i].is( TEACHABLE ) )
                d.known[i >> 3] = static_cast<uint8_t>( d.known[i >> 3] | 1 << ( i & 7 ) );
        if ( !h.skilled )
            for ( int k = 0; k < skill::SKILLS; ++k )
                if ( own[k] )
                    learnSkill( hero, k, false );
        constexpr int HIGH = 40;
        int is = 1;
        for ( int k = 0; k < skill::SKILLS; ++k )
            is += h.skill[k] - ( h.trade < 11 ? own[k] : 0 );
        is = std::clamp( is, 1, HIGH );
        d.level = static_cast<uint8_t>( h.level ? std::min<int>( h.level, is ) : is );
        d.experience = h4::needs( std::min<int>( h.level ? h.level : is, skill::LAST_LEVEL ) );
        ripens( hero );
        h.trade = static_cast<uint8_t>( skill::tradeOf( h.skill, h.trade ) );
        d.points = static_cast<int16_t>( mostPoints( hero ) );
    }
    int World::schoolLevel( const int hero, const int school ) const
    {
        return school < 5 ? _map->hero[hero].skill[SCHOOLS_ + school] : 0;
    }
    int World::mostPoints( const int hero ) const
    {
        int is = 10 + _deeds[hero].more + boon( hero, B_WELL );
        for ( const int k : WELLS )
            is += 10 * _map->hero[hero].skill[k];
        return is;
    }
    void World::rests( const int hero )
    {
        _deeds[hero].points = static_cast<int16_t>( std::max<int>( _deeds[hero].points, mostPoints( hero ) ) );
    }
    int World::powerOf( const int hero, const int spell ) const
    {
        const Hero & h = _map->hero[hero];
        const Spell & s = _spell[spell];
        const int is = s.power( _deeds[hero].level, 100 + ( s.school < 5 ? 20 * h.skill[POWERS[s.school]] : 0 ) + ( s.is( DAMAGE ) ? 20 * h.skill[SORCERY] : 0 ) + mightOf( hero, spell ) );
        /* of a summoning it is the experience the creatures are worth */
        return s.is( SUMMONING ) && s.summons >= 0 ? std::max( 1, is / std::max<int>( _creature[s.summons].experience, 1 ) ) : is;
    }
    void World::spelled( char * const text, const uint32_t room, const int spell, const int32_t power, const char * const name, const bool man ) const
    {
        const Spell & s = _spell[spell];
        char n[16], what[64], lives[40];
        const auto many = [&]( char * const to, const uint32_t size, const char * const one, const char * const more ) {
            char word[32];
            phrase( power == 1 ? one : more, word, sizeof word );
            snprintf( to, size, "%s %s", n, word );
        };
        snprintf( n, sizeof n, "%d", static_cast<int>( power ) );
        what[0] = lives[0] = 0;
        if ( strstr( text, "%creatures" ) ) {
            if ( s.is( SUMMONING ) && s.summons >= 0 )
                snprintf( what, sizeof what, "%s %s", n, power == 1 ? _creature[s.summons].one : _creature[s.summons].name );
            else
                many( what, sizeof what, "creature.hero", "creatures.hero" );
        }
        if ( strstr( text, "%lives" ) )
            many( lives, sizeof lives, "life.hero", "lives.hero" );
        for ( const char * const key : { "%Spell_Name", "%Spell_name", "%spell_name", "%Capitalize_spell_name", "%capitalize_spell_name" } )
            replaced( text, room, key, s.name );
        for ( const char * const key : { "%hero_name", "%Hero_name" } )
            replaced( text, room, key, name ? name : "" );
        replaced( text, room, "%creatures", what );
        replaced( text, room, "%creature_name", s.summons >= 0 ? _creature[s.summons].name : "" );
        replaced( text, room, "%power", n );
        replaced( text, room, "%lives", lives );
        replaced( text, room, "%he", man ? "he" : "she" );
    }
    bool World::knows( const int hero, const int spell ) const
    {
        return ( ( learned( hero, spell ) || booked( hero, spell ) ) && schoolLevel( hero, _spell[spell].school ) >= _spell[spell].level ) || scrolled( hero, spell );
    }
    World::Told World::told( const int spell ) const
    {
        const Spell & s = _spell[spell];
        return { s.name, s.icon, s.school, s.level };
    }
    int World::oneOf( const int school, const int level )
    {
        const auto fits = [&]( const int i ) { return _spell[i].school == school && _spell[i].level == level && _spell[i].is( TEACHABLE ); };
        int all = 0;
        for ( int i = 0; i < _spells; ++i )
            all += fits( i );
        int one = all ? static_cast<int>( chance( static_cast<uint32_t>( all ) ) ) : -1;
        for ( int i = 0; i < _spells && one >= 0; ++i )
            if ( fits( i ) && !one-- )
                return i;
        return -1;
    }
    int World::caster( const int army ) const
    {
        if ( army >= 0 )
            for ( const Stack & s : _army[army].stack )
                if ( s.what != NONE && s.what & HERO && reads( s.what & ~HERO ) )
                    return s.what & ~HERO;
        return -1;
    }
    bool World::reads( const int hero ) const
    {
        for ( int i = 0; i < _spells && !_deeds[hero].dead; ++i )
            if ( knows( hero, i ) )
                return true;
        return false;
    }
    bool World::learnSpell( const int hero, const int spell )
    {
        uint8_t & at = _deeds[hero].known[spell >> 3];
        if ( at >> ( spell & 7 ) & 1 || schoolLevel( hero, _spell[spell].school ) < _spell[spell].level )
            return false;
        at = static_cast<uint8_t>( at | 1 << ( spell & 7 ) );
        return true;
    }

    /* ---- the guilds: three spells of the first two levels, then two, two and one; of the schools beside two and one ---- */
    void World::guilds( Town & t, const uint8_t * const must, const uint8_t * const may_ )
    {
        memset( t.spells, 0, sizeof t.spells );
        if ( t.type >= 5 )
            return;
        static const uint8_t MANY[2][5] = { { 3, 3, 2, 2, 1 }, { 2, 2, 2, 1, 1 } };
        const auto has = [&]( const uint8_t * const bits, const int i ) { return i < 188 && bits[i >> 3] >> ( i & 7 ) & 1; };
        const auto put = [&]( const int i ) { t.spells[i >> 3] = static_cast<uint8_t>( t.spells[i >> 3] | 1 << ( i & 7 ) ); };
        for ( int level = 1; level <= 5; ++level )
            for ( int k = 0; k < 5; ++k ) {
                const int far = ( k - t.type + 5 ) % 5;
                if ( far == 2 || far == 3 )
                    continue;
                int n = MANY[far != 0][level - 1];
                bool wanted = false;
                const auto of = [&]( const int i ) { return _spell[i].school == k && _spell[i].level == level && _spell[i].is( TEACHABLE ); };
                for ( int i = 0; i < _spells && must && n; ++i )
                    if ( of( i ) && has( must, i ) ) {
                        put( i );
                        --n;
                        wanted = wanted || _spell[i].is( WANTED );
                    }
                /* one of the important ones, then what the map allows, then any */
                for ( int round = 0; round < 3; ++round )
                    while ( n ) {
                        int all = 0;
                        const auto good = [&]( const int i ) { return of( i ) && !has( t.spells, i ) && ( round == 2 || !may_ || has( may_, i ) ) && ( round || _spell[i].is( WANTED ) ); };
                        for ( int i = 0; i < _spells; ++i )
                            all += good( i );
                        if ( !all || ( !round && wanted ) )
                            break;
                        int is = static_cast<int>( chance( static_cast<uint32_t>( all ) ) );
                        for ( int i = 0; i < _spells; ++i )
                            if ( good( i ) && !is-- ) {
                                put( i );
                                break;
                            }
                        --n;
                        wanted = true;
                    }
            }
    }
    /* taught there now: the guild's levels, and the libraries for the schools beside it */
    bool World::teaches( const int town, const int spell ) const
    {
        const Town & t = _town[town];
        const Spell & s = _spell[spell];
        if ( !( t.spells[spell >> 3] >> ( spell & 7 ) & 1 ) || !( t.built >> ( GUILD + s.level - 1 ) & 1 ) )
            return false;
        if ( s.school == t.type )
            return true;
        /* their names say which school each is of */
        for ( int i = 0; i < 2; ++i )
            if ( const char * const w = wordOf( t.type, LIBRARY + i ); w && t.built >> ( LIBRARY + i ) & 1 && !strncasecmp( w, SCHOOL[s.school], strlen( SCHOOL[s.school] ) ) )
                return true;
        return false;
    }
    void World::study( const int town, const Stack ( &s )[STACKS] )
    {
        for ( const Stack & k : s )
            if ( k.what != NONE && k.what & HERO )
                for ( int i = 0; i < _spells; ++i )
                    if ( teaches( town, i ) )
                        learnSpell( k.what & ~HERO, i );
    }
}
