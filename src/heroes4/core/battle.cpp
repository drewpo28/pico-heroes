/*
 * pico-heroes - see battle.h: the rules of a battle.
 *
 * Not yet: skills (but for the schools of magic) and artifacts of the heroes, walls, a river with a bridge. Magic is in casting.cpp.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"
#include "skills.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace h4
{
    namespace
    {
        constexpr int STEP = 100, AFAR = 65535, HEAP = 30000, MOST_FOOT = 12;

        template <typename... T> constexpr uint64_t of( const T... c )
        {
            return ( ( uint64_t{ 1 } << c ) | ... );
        }
        struct Able
        {
            const char * word;
            uint64_t can;
        };
        constexpr Able CREATURES[] = {
            { "orc", of( SHOOTS, HAND_TO_HAND, SHORT_SHOT ) },
            { "pirate", of( AT_SEA ) },
            { "troglodyte", of( SEES_NOT ) },
            { "beholder", of( FLIES, SHOOTS ) },
            { "medusa", of( SHOOTS, HAND_TO_HAND, ENDLESS, STONES ) },
            { "minotaur", of( BLOCKS ) },
            { "troll", of( MENDS ) },
            { "efreet", of( FIRE_SHIELD, NO_FIRE, FIRE, FLIES ) },
            { "black dragon", of( NO_MAGIC, BREATH, FLIES ) },
            { "hydra", of( ALL_AROUND, NO_ANSWER ) },
            { "imp", of( FLIES ) },
            { "skeleton", of( BONES, UNDEAD ) },
            { "zombie", of( UNDEAD ) },
            { "cerberus", of( THREE_HEADS, NO_ANSWER ) },
            { "gargoyle", of( FLIES, STONE_SKIN, ELEMENTAL ) },
            { "ghost", of( AGES, FLIES, GHOSTLY, UNDEAD ) },
            { "mummy", of( CURSES, UNDEAD ) },
            { "ice demon", of( FREEZES, NO_COLD, COLD ) },
            { "vampire", of( DRINKS, NO_ANSWER, FLIES, UNDEAD ) },
            { "venom spawn", of( SHOOTS, POISONS ) },
            { "archdevil", of( JUMPS, LIFE_WARD ) },
            { "bone dragon", of( FRIGHTENS, BONES, FLIES, UNDEAD ) },
            { "crossbowman", of( SHOOTS, FAR_SHOT ) },
            { "squire", of( STUNS ) },
            { "ballista", of( SHOOTS, FAR_SHOT, OVER_ALL, MACHINE ) },
            { "pikeman", of( LONG_WEAPON, NEVER_SECOND ) },
            { "crusader", of( TWO_BLOWS, DEATH_WARD ) },
            { "monk", of( SHOOTS, DEATH_WARD ) },
            { "archangel", of( FLIES ) },
            { "champion", of( CHARGES, STRIKES_FIRST ) },
            { "berserker", of( TWO_BLOWS, RAGES ) },
            { "centaur", of( SHOOTS, SHORT_SHOT, HAND_TO_HAND ) },
            { "harpy", of( FLIES, RETURNS, NO_ANSWER ) },
            { "mermaid", of( HYPNOTIZES ) },
            { "nomad", of( STRIKES_FIRST ) },
            { "cyclops", of( SHOOTS, AREA ) },
            { "sea monster", of( DEVOURS ) },
            { "thunderbird", of( FLIES, LIGHTNING ) },
            { "sprite", of( FLIES, NO_ANSWER ) },
            { "wolf", of( TWO_BLOWS ) },
            { "elf", of( SHOOTS, TWO_SHOTS, SHOT_FIRST ) },
            { "white tiger", of( STRIKES_FIRST ) },
            { "air elemental", of( FLIES, GHOSTLY, ELEMENTAL ) },
            { "earth elemental", of( HALF_MAGIC, ELEMENTAL ) },
            { "fire elemental", of( SHOOTS, NO_FIRE, FIRE, ELEMENTAL ) },
            { "water elemental", of( NO_COLD, COLD, ELEMENTAL ) },
            { "griffin", of( FLIES, ALWAYS_ANSWERS ) },
            { "unicorn", of( BLINDS ) },
            { "waspwort", of( SHOOTS, WEAKENS ) },
            { "faerie dragon", of( FLIES ) },
            { "mantis", of( FLIES, STRIKES_FIRST, BINDS ) },
            { "phoenix", of( FLIES, REBORN, BREATH, FIRE ) },
            { "dwarf", of( HALF_MAGIC ) },
            { "halfling", of( SHOOTS, SLAYS_GIANTS ) },
            { "gold golem", of( MOST_MAGIC, MACHINE ) },
            { "genie", of( FLIES ) },
            { "naga", of( NO_ANSWER ) },
            { "dragon golem", of( STRIKES_FIRST, NEVER_SECOND, MACHINE ) },
            { "titan", of( SHOOTS, HAND_TO_HAND, CHAOS_WARD ) },
            { "goblin knight", of( HALF_MAGIC, STONE_SKIN, NEVER_SECOND ) },
            { "evil sorceress", of( JUMPS ) },
            { "gargantuan", of( SHOOTS, TWO_SHOTS, AREA, HAND_TO_HAND ) },
            { "dark champion", of( CHARGES, UNDEAD, FRIGHTENS, MENDS ) },
            { "catapult", of( SHOOTS, MACHINE, FAR_SHOT, OVER_ALL, GREAT_AREA ) },
            { "frenzied gnasher", of( NO_MAGIC, RAGES ) },
            { "mega dragon", of( HALF_MAGIC, WIDE_BREATH, FLIES ) },
        };

        /* who can cast what, besides the heroes */
        const struct
        {
            const char *word, *spell[6];
        } CASTERS[] = { { "archangel", { "resurrection" } },
                        { "archdevil", { "summon demon" } },
                        { "faerie dragon", { "lightning", "confusion", "fire ring", "fireball" } },
                        { "genie", { "ice bolt", "order slow", "cowardice", "illusionary ally", "song of peace", "spiritual fervor" } },
                        { "leprechaun", { "fortune" } },
                        { "mage", { "magic fist", "curse", "poison", "raise skeletons", "blur" } },
                        { "nightmare", { "terror" } },
                        { "dark champion", { "terror" } },
                        { "ogre mage", { "bloodlust" } },
                        { "satyr", { "spiritual fervor" } },
                        { "water elemental", { "ice bolt", "quicksand", "slow", "weakness" } },
                        { "evil sorceress", { "implosion", "mass cancellation", "banish", "mass slow" } } };

        /* the ground each of the towns is at home on */
        constexpr uint8_t HOME[TOWNS] = { GRASS, SNOW, LAVA, SWAMP, GRASS, ROUGH };
        constexpr uint8_t HARD[] = { 100, 100, 125, 150, 125, 150, 150, 100, 100 };

        /* a square of n cells with its corners cut: the cells of each of its rows */
        struct Span
        {
            uint8_t from, to;
        };
        const Span * spans( const int foot )
        {
            static Span all[MOST_FOOT + 1][MOST_FOOT] H3_COLD;
            Span * const s = all[foot];
            if ( !s[foot / 2].to )
                for ( int r = 0; r < foot; ++r ) {
                    int a = foot, b = 0;
                    for ( int c = 0; c < foot; ++c )
                        if ( Battle::covers( foot, r, c ) ) {
                            a = std::min( a, c );
                            b = c + 1;
                        }
                    s[r] = { static_cast<uint8_t>( a ), static_cast<uint8_t>( b ) };
                }
            return s;
        }
        /* degrees from the upper right, clockwise, as the directions go */
        float degrees( const float rows, const float columns )
        {
            const float a = atan2f( columns, -rows ) * 57.29578f;
            return a < 0 ? a + 360 : a;
        }
        float apart( const float a, const float b )
        {
            const float d = fabsf( fmodf( a - b + 540, 360 ) - 180 );
            return d;
        }
        float middle( const int at, const int foot )
        {
            return static_cast<float>( at ) + static_cast<float>( foot ) * 0.5f;
        }
    }

    uint64_t abilities( const char * const word )
    {
        for ( const auto & c : CREATURES )
            if ( !strcasecmp( c.word, word ) )
                return c.can;
        return 0;
    }

    bool Battle::taught( const World & w, const int creature, uint8_t ( &spells )[26] )
    {
        bool some = false;
        for ( const auto & a : CASTERS )
            if ( !strcasecmp( a.word, w.creature( creature ).word ) )
                for ( const char * const word : a.spell )
                    if ( const int i = word ? spellOf( w, word ) : -1; i >= 0 ) {
                        spells[i >> 3] = static_cast<uint8_t>( spells[i >> 3] | 1 << ( i & 7 ) );
                        some = true;
                    }
        return some;
    }
    bool Battle::covers( const int foot, const int row, const int column )
    {
        const int x = 1 - foot + 2 * column, y = 1 - foot + 2 * row;
        return x * x + y * y <= foot * foot + 2;
    }
    /* a cell of 32 x 16 whose middle is inside of the picture of 1180 x 1024; what is too far up is the end of the field */
    bool Battle::there( const int row, const int column )
    {
        return row >= 0 && column >= 0 && row < SIZE && column < SIZE && abs( column - row ) <= 35 && row + column > 54 && row + column <= 163;
    }

    int32_t Battle::chance( const int32_t below )
    {
        _chance ^= _chance << 13;
        _chance ^= _chance >> 17;
        _chance ^= _chance << 5;
        return below > 1 ? static_cast<int32_t>( _chance % static_cast<uint32_t>( below ) ) : 0;
    }

    void Battle::close()
    {
        for ( void * p : { static_cast<void *>( _cell ), static_cast<void *>( _who ), static_cast<void *>( _sum ), static_cast<void *>( _slow ), static_cast<void *>( _node ), static_cast<void *>( _heap ), static_cast<void *>( _act ),
                           static_cast<void *>( _step ) } )
            bigFree( p );
        *this = {};
    }

    bool Battle::open( const World & w, const Side & first, const Side & second, const Ground ground, const bool sea, const uint32_t seed, const Fort * const fort, const bool goes )
    {
        close();
        constexpr uint32_t CELLS = SIZE * SIZE, SUMS = SIZE * ( SIZE + 1 );
        _cell = static_cast<uint8_t *>( bigAlloc( CELLS ) );
        _who = static_cast<uint8_t *>( bigAlloc( CELLS ) );
        _sum = static_cast<uint8_t *>( bigAlloc( SUMS ) );
        _slow = static_cast<uint8_t *>( bigAlloc( SUMS ) );
        _node = goes ? static_cast<Node *>( bigAlloc( CELLS * sizeof( Node ) ) ) : nullptr;
        _heap = goes ? static_cast<uint32_t *>( bigAlloc( HEAP * sizeof( uint32_t ) ) ) : nullptr;
        _act = static_cast<Act *>( bigAlloc( ACTS * sizeof( Act ) ) );
        _step = static_cast<Cell2 *>( bigAlloc( STEPS * sizeof( Cell2 ) ) );
        if ( !_cell || !_who || !_sum || !_slow || ( goes && ( !_node || !_heap ) ) || !_act || !_step ) {
            lastError = "no memory for a battle";
            close();
            return false;
        }
        for ( int r = 0; r < SIZE; ++r )
            for ( int c = 0; c < SIZE; ++c )
                _cell[r * SIZE + c] = there( r, c ) ? 0 : NOT_THERE;
        memset( _who, 255, CELLS );
        _chance = seed ? seed : 1;
        _ground = ground;
        _sea = sea;
        _world = &w;
        if ( fort )
            stands( *fort );
        if ( !add( w, first, 0 ) || !add( w, second, 1 ) )
            return false;
        hexes( w );
        return true;
    }

    void Battle::become( const World & w, Fighter & f, const Stack & k )
    {
        f = {};
        f.what = k.what;
        f.many = f.first = k.many;
        f.bound = f.leech = f.saviour = -1;
        f.origin = -1;
        f.tower = -1;
        f.foot = 4;
        f.brings[0] = f.brings[1] = ILLS;
        f.wand = -1;
        if ( k.what & HERO ) {
            const Deeds & d = w.deeds( k.what & ~HERO );
            const int over = std::max<int>( d.level, 1 ) - 1;
            f.level = d.level;
            f.many = f.first = 1;
            f.alignment = static_cast<uint8_t>( w.schoolOf( k.what & ~HERO ) );
            f.least = static_cast<int16_t>( 16 + 16 * over / 10 );
            f.most = static_cast<int16_t>( 24 + 24 * over / 10 );
            f.health = static_cast<int16_t>( std::max( 10, 100 + 10 * over + d.body ) );
            if ( d.spells & 1 ) { /* what the fountains gave till this battle */
                f.least = static_cast<int16_t>( f.least + ( f.least + 3 ) / 4 );
                f.most = static_cast<int16_t>( f.most + ( f.most + 3 ) / 4 );
            }
            if ( d.spells & 4 )
                f.health = static_cast<int16_t>( f.health + ( f.health + 2 ) / 4 );
            f.hurt = std::min<int32_t>( d.hurt, f.health - 1 );
            f.speed = static_cast<int16_t>( std::max( 1, 6 + d.speed + ( d.spells & 2 ? 3 : 0 ) ) );
            f.move = 2400;
            /* what its skills make of it */
            static const float STRIKES[] = { 1, 1.5f, 2, 3, 4, 4 }, AIMS[] = { 0.7f, 1, 1.5f, 2, 3, 3 }, STANDS_[] = { 1, 1.5f, 2, 3, 4, 6 }, CUTS[] = { 1, 1.5f, 2, 3, 4, 6 }, PRICKS[] = { 1, 1, 1.5f, 2, 2, 2 };
            static const uint8_t WARDS[] = { 0, 30, 50, 70, 80, 100 };
            const uint8_t( &knows )[skill::SKILLS] = w.hero( k.what & ~HERO ).skill;
            const int fights = knows[skill::FIGHTING], shoots = knows[skill::ARCHERY], sails = _sea ? knows[skill::SEAMANSHIP] : 0;
            f.offence[0] = std::max( 0.5f, STRIKES[fights] + d.attack * 0.1f );
            f.offence[1] = std::max( 0.5f, AIMS[shoots] + d.attack * 0.07f );
            f.defence[0] = f.defence[1] = std::max( 0.5f, STANDS_[knows[skill::TOUGHNESS]] + d.defence * 0.1f );
            f.skin = 1;
            f.pierce[0] = CUTS[fights];
            f.pierce[1] = PRICKS[shoots];
            f.ward = WARDS[knows[skill::RESISTANCE]];
            f.finds = knows[skill::PATHFINDING];
            f.can = of( HAND_TO_HAND ) | ( fights > 2 ? of( STRIKES_FIRST ) : 0 ) | ( fights > 4 ? of( TWO_BLOWS ) : 0 ) | ( shoots ? of( SHOOTS ) : 0 ) | ( shoots > 1 ? of( OVER_ALL ) : 0 ) | ( shoots > 2 ? of( FAR_SHOT ) : 0 ) |
                    ( shoots > 3 ? of( SHOT_FIRST ) : 0 ) | ( shoots > 4 ? of( TWO_SHOTS ) : 0 ) | ( f.ward == 100 ? of( NO_MAGIC ) : 0 );
            f.own = f.can;
            f.shots = static_cast<int16_t>( shoots ? shoots > 4 ? 24 : 12 : 0 );
            f.leads[Fighter::TACTICS] = std::max<uint8_t>( knows[skill::TACTICS], sails );
            f.leads[Fighter::OFFENCE] = std::max<uint8_t>( knows[skill::OFFENSE], sails );
            f.leads[Fighter::DEFENCE] = std::max<uint8_t>( knows[skill::DEFENSE], sails );
            f.leads[Fighter::SPIRITS] = knows[skill::LEADERSHIP];
            f.worth = ( d.level + 1 ) * 100u;
            f.points = d.points;
            /* what it wears */
            w.worn( k.what & ~HERO, [&]( const Boon & b ) {
                const float by = static_cast<float>( b.n ) * 0.1f;
                const auto adds = []( int16_t & v, const int n ) { v = static_cast<int16_t>( v + n ); };
                switch ( b.what ) {
                case B_STRIKE:
                    f.offence[0] += by;
                    break;
                case B_SHOT:
                    f.offence[1] += by;
                    break;
                case B_GUARD:
                    f.defence[1] += by;
                    [[fallthrough]];
                case B_GUARD_NEAR:
                    f.defence[0] += by;
                    break;
                case B_SPEED:
                    f.speed = static_cast<int16_t>( std::max( 1, f.speed + b.n ) );
                    break;
                case B_MOVE:
                    adds( f.move, b.n * 300 );
                    break;
                case B_HEALTH:
                    f.health = static_cast<int16_t>( f.health + f.health * b.n / 100 );
                    break;
                case B_WARD:
                    f.ward = static_cast<uint8_t>( 100 - ( 100 - f.ward ) * ( 100 - b.n ) / 100 );
                    break;
                case B_ROBE:
                    f.robe = static_cast<uint8_t>( b.n );
                    break;
                case B_CAN:
                    f.can |= of( static_cast<Can>( b.n ) );
                    break;
                case B_BLOW_PUTS:
                case B_SHOT_PUTS:
                    f.brings[b.what == B_SHOT_PUTS] = static_cast<uint8_t>( b.n );
                    break;
                case B_FIRE:
                case B_BOLT:
                    adds( b.what == B_FIRE ? f.burns : f.bolts, b.n );
                    break;
                case B_FIRE_MORE:
                case B_BOLT_MORE:
                    adds( b.what == B_FIRE_MORE ? f.burns : f.bolts, b.n * f.level );
                    break;
                case B_SLIPS:
                    f.slips = true;
                    break;
                case B_PIERCES:
                    f.pierces = true;
                    break;
                case B_READS_MINDS:
                    f.reads = true;
                    break;
                case B_BARES:
                    f.bares = true;
                    break;
                case B_CHAINS:
                    f.chains = true;
                    break;
                case B_HAS:
                    f.ill[b.n] = 255;
                    if ( const int s = b.word ? spellOf( w, b.word ) : -1; s >= 0 )
                        f.power[b.n] = static_cast<int16_t>( std::max( w.powerOf( k.what & ~HERO, s ), 1 ) );
                    break;
                case B_WAND:
                    f.wand = static_cast<int16_t>( spellOf( w, b.word ) );
                    f.gains = b.n;
                    if ( f.wand >= 0 ) /* enough for once */
                        f.charge = static_cast<int16_t>( ( w.spell( f.wand ).cost + b.n - 1 ) / b.n * b.n );
                    break;
                default:
                    break;
                }
            } );
            if ( f.ward == 100 )
                f.can |= of( NO_MAGIC );
            if ( f.is( SHOOTS ) && !f.shots )
                f.shots = 12;
            f.own = f.can;
            for ( const auto & p : { std::pair<int, Ill>( LUCKY_, LUCKY ), { MERRY_, GLAD }, { ANGEL_, GUARDED } } )
                if ( d.spells & p.first )
                    f.ill[p.second] = 255;
            f.power[GUARDED] = d.spells & ANGEL_ ? 1 : 0;
            f.tonic = d.spells & ICY_ ? 1 << ICY : 0;
            f.can |= d.spells & ICY_ ? of( FREEZES ) : 0;
            const auto sets = []( uint8_t ( &b )[26], const int i ) { b[i >> 3] = static_cast<uint8_t>( b[i >> 3] | 1 << ( i & 7 ) ); };
            for ( int i = 0; i < w.spells(); ++i ) {
                if ( w.knows( k.what & ~HERO, i ) )
                    sets( f.learnt, i ), sets( f.book, i );
                if ( f.wand == i )
                    sets( f.book, i );
            }
            for ( uint32_t i = 0; i < w.relics(); ++i )
                if ( const Boon * const b = w.gift( i ).of == ( OF_HERO | ( k.what & ~HERO ) ) ? w.boons( w.gift( i ).relic ) : nullptr; b && b->what == B_BOTTLE )
                    if ( const int s = spellOf( w, b->word ); s >= 0 && w.spell( s ).is( COMBAT ) )
                        sets( f.flask, s ), sets( f.book, s );
        }
        else {
            const Creature & c = w.creature( k.what );
            f.can = f.own = abilities( c.word );
            f.points = c.points;
            f.mind = c.mind;
            taught( w, k.what, f.book );
            memcpy( f.learnt, f.book, sizeof f.learnt );
            f.level = c.level;
            f.alignment = c.alignment;
            f.least = c.least;
            f.most = c.most;
            f.health = static_cast<int16_t>( std::max<int>( c.health, 1 ) );
            f.speed = c.speed;
            f.move = static_cast<int16_t>( c.move * 100 );
            f.shots = f.is( ENDLESS ) ? 1 : c.shots;
            f.offence[0] = f.offence[1] = c.attack * 0.1f;
            if ( f.is( SHOOTS ) && !f.is( HAND_TO_HAND ) )
                f.offence[0] *= 0.5f;
            f.defence[0] = f.defence[1] = std::max<int>( c.defence, 1 ) * 0.1f * ( f.is( GHOSTLY ) ? 2 : 1 ) * ( f.is( STONE_SKIN ) ? 1.25f : 1 );
            f.skin = std::max<int>( c.defence, 1 ) * 0.1f;
            f.pierce[0] = f.pierce[1] = 1;
            if ( f.is( BONES ) )
                f.defence[1] *= 2;
            if ( _sea && f.is( AT_SEA ) ) {
                for ( float * const v : { &f.offence[0], &f.offence[1], &f.defence[0], &f.defence[1] } )
                    *v *= 1.5f;
                f.move = static_cast<int16_t>( f.move + 600 );
            }
            f.worth = c.experience;
        }
        f.flesh = f.health;
    }
    const Fighter & Battle::muster( const World & w, const Stack & k, const bool sea )
    {
        _sea = sea;
        become( w, _f[0], k );
        return _f[0];
    }
    bool Battle::review( const World & w, const Side & s, const bool sea, Sum ( &to )[STACKS] )
    {
        Side none = {};
        for ( Stack & k : none.stack )
            k = { NONE, 0 };
        memset( static_cast<void *>( to ), 0, sizeof to );
        if ( !open( w, s, none, static_cast<Ground>( sizeof HARD ), sea, 1, nullptr, false ) ) /* on no ground anybody is at home on */
            return false;
        led();
        for ( int i = 0; i < _n; ++i ) {
            _f[i].roll = 100; /* neither glad nor sad */
            to[_f[i].slot] = sum( _f[i] );
        }
        close();
        return true;
    }
    Battle::Sum Battle::sum( const Fighter & f ) const
    {
        const auto tens = []( const float v ) { return static_cast<int16_t>( v * 10 + 0.5f ); };
        return { f.least, f.most, f.health, f.hurt, { tens( offenceOf( f, false ) ), tens( offenceOf( f, true ) ) }, { tens( defenceOf( f, false ) ), tens( defenceOf( f, true ) ) }, static_cast<int16_t>( std::abs( speedOf( f ) ) % 1000 ),
                 static_cast<int16_t>( !f.is( SHOOTS ) ? -1 : f.is( ENDLESS ) ? 0 : f.shots ), f.points, static_cast<int16_t>( std::clamp( luckOf( f ), -10, 10 ) ), static_cast<int16_t>( std::clamp( moraleOf( f ), -10, 10 ) ) };
    }
    bool Battle::add( const World & w, const Side & s, const int side )
    {
        /* the middles: the loose order, the tight one, the square */
        static const uint8_t AT[FORMS][2][STACKS][2] = { { { { 76, 51 }, { 85, 55 }, { 76, 60 }, { 85, 64 }, { 76, 69 }, { 85, 73 }, { 76, 78 } }, { { 33, 32 }, { 24, 37 }, { 33, 41 }, { 24, 46 }, { 33, 50 }, { 24, 55 }, { 33, 59 } } },
                                                         { { { 77, 54 }, { 84, 57 }, { 77, 61 }, { 84, 64 }, { 77, 68 }, { 84, 71 }, { 77, 75 } }, { { 32, 35 }, { 25, 39 }, { 32, 42 }, { 25, 46 }, { 32, 49 }, { 25, 53 }, { 32, 56 } } },
                                                         { { { 77, 57 }, { 84, 57 }, { 77, 64 }, { 84, 64 }, { 77, 71 }, { 84, 71 }, { 91, 64 } }, { { 32, 39 }, { 25, 39 }, { 32, 46 }, { 25, 46 }, { 32, 53 }, { 25, 53 }, { 18, 46 } } } };
        _form[side] = s.form;
        /* the garrison of a fort or a citadel, and of a castle: three on its towers */
        static const uint8_t BEHIND[2][STACKS][2] = { { { 43, 23 }, { 43, 31 }, { 43, 40 }, { 43, 49 }, { 43, 57 }, { 43, 67 }, { 43, 74 } }, { { 43, 23 }, { 36, 38 }, { 43, 40 }, { 25, 50 }, { 43, 57 }, { 36, 61 }, { 43, 74 } } };
        static const uint8_t ORDER[2][STACKS] = { { 2, 4, 0, 6, 3, 1, 5 }, { 3, 1, 5, 2, 4, 0, 6 } }; /* who strikes, who shoots */
        const uint8_t( &place )[STACKS][2] = side && _level ? BEHIND[_level == 3] : AT[s.form][side];
        uint32_t taken = 0;
        /* who marches together: at one with their own, less so with others; nobody likes the undead */
        bool there_[TOWNS + 1] = {}, undead = false;
        for ( const Stack & k : s.stack )
            if ( k.what != NONE && k.many ) {
                const int a = k.what & HERO ? w.schoolOf( k.what & ~HERO ) : w.creature( k.what ).alignment;
                there_[a] = true;
                undead = undead || ( !( k.what & HERO ) && abilities( w.creature( k.what ).word ) >> UNDEAD & 1 );
            }
        const auto spirit = [&]( const int a ) {
            int is = 1;
            for ( int b = 0; b < TOWNS; ++b )
                if ( there_[b] && b != a ) {
                    const int far = ( a - b + 5 ) % 5;
                    is -= a >= 5 || b >= 5 ? 2 : far == 1 || far == 4 ? 1 : 5;
                }
            return is - ( undead && a != 2 ? 2 : 0 );
        };
        for ( int i = 0; i < STACKS; ++i ) {
            const Stack & k = s.stack[i];
            if ( k.what == NONE || !k.many || ( k.what & HERO && w.deeds( k.what & ~HERO ).dead ) )
                continue;
            Fighter & f = _f[_n];
            become( w, f, k );
            f.side = static_cast<uint8_t>( side );
            f.slot = static_cast<uint8_t>( i );
            f.luck = static_cast<int16_t>( std::clamp<int>( s.luck, -10, 10 ) );
            f.morale = f.is( UNDEAD ) || f.is( MACHINE ) ? 0 : static_cast<int16_t>( s.morale + spirit( f.alignment ) );
            f.facing = side ? 4 : 0;
            int k_ = i;
            for ( int j = 0; j < STACKS && s.drawn; ++j )
                if ( k_ = ORDER[f.hero() || f.is( SHOOTS ) || f.casts()][j]; !( taken >> k_ & 1 ) )
                    break;
            taken |= 1u << k_;
            f.row = place[k_][0];
            f.column = place[k_][1];
            ++_n;
        }
        equips( w, side );
        return true;
    }
    void Battle::equips( const World & w, const int side )
    {
        for ( int h = 0; h < _n; ++h ) {
            if ( _f[h].side != side || !_f[h].hero() )
                continue;
            w.worn( _f[h].what & ~HERO, [&]( const Boon & b ) {
                for ( int i = 0; i < _n; ++i ) {
                    Fighter & f = _f[i];
                    if ( f.side != side )
                        continue;
                    const float by = 1 + static_cast<float>( b.n ) * 0.01f;
                    if ( b.what == B_MORALE && !f.is( UNDEAD ) && !f.is( MACHINE ) )
                        f.morale = static_cast<int16_t>( f.morale + b.n );
                    if ( b.what == B_FEARS_NO_DEATH )
                        f.hunts = static_cast<uint8_t>( b.n );
                    if ( b.what == B_LUCK )
                        f.luck = static_cast<int16_t>( std::min( f.luck + b.n, 10 ) );
                    if ( b.what == B_SAFE ) {
                        f.safe = static_cast<uint8_t>( f.safe | b.n );
                        if ( b.n == SAFE_BLIND )
                            f.own |= of( SEES_NOT ), f.can |= of( SEES_NOT );
                    }
                    if ( f.hero() )
                        continue;
                    switch ( b.what ) {
                    case B_ALL_GUARD:
                        f.defence[0] *= by;
                        f.defence[1] *= by;
                        break;
                    case B_ALL_HARM:
                        f.offence[0] *= by;
                        f.offence[1] *= by;
                        break;
                    case B_ALL_SPEED:
                        f.speed = static_cast<int16_t>( f.speed + b.n );
                        break;
                    case B_ALL_MOVE:
                        f.move = static_cast<int16_t>( f.move + 300 * b.n );
                        break;
                    case B_ALL_WARD:
                        f.ward = static_cast<uint8_t>( std::max<int>( f.ward, b.n ) );
                        break;
                    case B_ALL_CAN:
                        if ( b.n == HAND_TO_HAND && f.is( SHOOTS ) && !f.is( HAND_TO_HAND ) )
                            f.offence[0] *= 2;
                        f.own |= of( static_cast<Can>( b.n ) );
                        f.can = f.own;
                        break;
                    case B_ALL_CUT:
                        f.thrift = static_cast<uint8_t>( b.n );
                        break;
                    default:
                        break;
                    }
                }
            } );
        }
    }
    void Battle::hexes( const World & w )
    {
        for ( int h = 0; h < _n; ++h )
            if ( _f[h].hero() )
                w.worn( _f[h].what & ~HERO, [&]( const Boon & b ) {
                    for ( int i = 0; b.what == B_FOES_HAVE && i < _n; ++i )
                        if ( _f[i].side != _f[h].side && !_f[i].is( NO_MAGIC ) )
                            _f[i].ill[b.n] = 255;
                } );
    }

    /* the feet are known to who has the pictures: feet( i, n ) comes before begin() */
    void Battle::feet( const int i, const int n )
    {
        _f[i].foot = static_cast<uint8_t>( std::clamp( n, 1, MOST_FOOT ) );
    }

    bool Battle::put( const Bush & b )
    {
        const auto free = [&]( const int r, const int c ) { return there( r, c ) && !( _cell[r * SIZE + c] & ( BLOCKED | SLOW ) ); };
        for ( int r = 0; r < b.rows; ++r )
            for ( int c = 0; c < b.columns; ++c )
                if ( !free( b.row + r, b.column + c ) )
                    return false;
        for ( int r = 0; r < b.rows; ++r )
            for ( int c = 0; c < b.columns; ++c )
                _cell[( b.row + r ) * SIZE + b.column + c] |= static_cast<uint8_t>( ( b.blocks ? BLOCKED : 0 ) | ( b.slows ? SLOW : 0 ) | ( b.hides ? HIDES : 0 ) );
        return true;
    }

    void Battle::begin()
    {
        for ( int i = 0; i < _n; ++i ) {
            Fighter & f = _f[i];
            f.row = static_cast<int16_t>( f.row - f.foot / 2 );
            f.column = static_cast<int16_t>( f.column - f.foot / 2 );
            _hits[f.side] += f.hits();
            f.roll = static_cast<int8_t>( chance( 10 ) );
            if ( !_level || !f.side )
                mark( i, true );
        }
        for ( int k = 0; k < 2; ++k )
            if ( _form[k] && !( _level && k ) )
                closes( k );
        led();
        if ( _level )
            musters();
        _turn = 1;
        next();
    }

    /* in the tight order and in the square all go to each other as far as they can */
    void Battle::closes( const int side )
    {
        const auto of_ = [&]( const int slot ) {
            for ( int i = 0; i < _n; ++i )
                if ( _f[i].side == side && _f[i].slot == slot )
                    return i;
            return -1;
        };
        const auto to = [&]( const int slot, const int other, int steps ) {
            const int a = of_( slot ), b = of_( other );
            bool some = false;
            while ( a >= 0 && b >= 0 && steps-- ) {
                Fighter & f = _f[a];
                const int down = _f[b].row + _f[b].foot / 2 - f.row - f.foot / 2, right = _f[b].column + _f[b].foot / 2 - f.column - f.foot / 2;
                const int r = down ? down / std::abs( down ) : 0, c = right ? right / std::abs( right ) : 0;
                if ( ( !r && !c ) || !fits( f.foot, f.row + r, f.column + c, a ) )
                    break;
                mark( a, false );
                f.row = static_cast<int16_t>( f.row + r );
                f.column = static_cast<int16_t>( f.column + c );
                mark( a, true );
                some = true;
            }
            return some;
        };
        static const uint8_t WHO[2][8][2] = { { { 0, 2 }, { 6, 4 }, { 1, 3 }, { 5, 3 } }, { { 2, 3 }, { 0, 2 }, { 4, 2 }, { 1, 3 }, { 5, 3 }, { 6, 3 }, { 0, 1 }, { 4, 5 } } };
        while ( _form[side] == TIGHT && to( 2, 4, 1 ) && to( 4, 2, 1 ) )
            ;
        for ( const auto & w : WHO[_form[side] == SQUARE] )
            to( w[0], w[1], w[0] == w[1] ? 0 : SIZE );
    }

    void Battle::mark( const int who, const bool is )
    {
        const Fighter & f = _f[who];
        if ( f.tower >= 0 ) {
            const Span * const s = spans( _high );
            for ( int r = 0; r < _high; ++r )
                memset( _who + ( _tower[f.tower].row + r ) * SIZE + _tower[f.tower].column + s[r].from, is ? who : 255, s[r].to - s[r].from );
            return;
        }
        const Span * const s = spans( f.foot );
        for ( int r = 0; r < f.foot; ++r )
            for ( int c = s[r].from; c < s[r].to; ++c )
                _who[( f.row + r ) * SIZE + f.column + c] = is ? static_cast<uint8_t>( who ) : 255;
    }
    int Battle::at( const int row, const int column ) const
    {
        if ( row < 0 || column < 0 || row >= SIZE || column >= SIZE || _who[row * SIZE + column] == 255 )
            return -1;
        return _who[row * SIZE + column];
    }
    float Battle::away( const Fighter & a, const Fighter & b )
    {
        const float r = middle( a.row, a.foot ) - middle( b.row, b.foot ), c = middle( a.column, a.foot ) - middle( b.column, b.foot );
        return sqrtf( r * r + c * c ) - static_cast<float>( a.width() + b.width() ) * 0.5f;
    }
    bool Battle::fits( const int foot, const int row, const int column, const int but ) const
    {
        const Span * const s = spans( foot );
        for ( int r = 0; r < foot; ++r )
            for ( int c = s[r].from; c < s[r].to; ++c ) {
                const int y = row + r, x = column + c;
                if ( y < 0 || x < 0 || y >= SIZE || x >= SIZE || _cell[y * SIZE + x] & TOWER || bars( _cell[y * SIZE + x], true ) || ( _who[y * SIZE + x] != 255 && _who[y * SIZE + x] != but ) )
                    return false;
            }
        return true;
    }

    /* ---- ways ---- */
    void Battle::rows()
    {
        const bool stranger = !commander( _acting );
        for ( int r = 0; r < SIZE; ++r ) {
            uint8_t hard = 0, slow = 0;
            uint8_t *const h = _sum + r * ( SIZE + 1 ), *const s = _slow + r * ( SIZE + 1 );
            const uint8_t *const cell = _cell + r * SIZE, *const who = _who + r * SIZE;
            for ( int c = 0; c < SIZE; ++c ) {
                h[c] = hard;
                s[c] = slow;
                hard = static_cast<uint8_t>( hard + ( bars( cell[c], stranger ) || ( who[c] != 255 && who[c] != _acting ) ) );
                slow = static_cast<uint8_t>( slow + ( ( cell[c] & SLOW ) != 0 ) );
            }
            h[SIZE] = hard;
            s[SIZE] = slow;
        }
    }
    int Battle::inTheWay( const int foot, const int row, const int column, const uint8_t * const sums ) const
    {
        if ( row < 0 || column < 0 || row + foot > SIZE || column + foot > SIZE )
            return 1000;
        const Span * const s = spans( foot );
        const uint8_t * p = sums + row * ( SIZE + 1 ) + column;
        int n = 0;
        for ( int r = 0; r < foot; ++r, p += SIZE + 1 )
            n += p[s[r].to] - p[s[r].from];
        return n;
    }
    bool Battle::threatens( const Fighter & by, const float row, const float column, const float half, const float more ) const
    {
        const float r = row - middle( by.row, by.foot ), c = column - middle( by.column, by.foot );
        const float far = static_cast<float>( by.foot ) * 0.5f + static_cast<float>( by.range() ) + half + more;
        if ( r * r + c * c > far * far )
            return false;
        return by.is( ALL_AROUND ) || apart( degrees( r, c ), by.facing * 45.0f ) <= 100;
    }
    /* beside an enemy every step but straight to it or away from it costs a quarter of the movement more */
    uint8_t Battle::kept( const Fighter & f, const int row, const int column ) const
    {
        const float r = middle( row, f.foot ), c = middle( column, f.foot );
        const int side = commander( _acting );
        uint8_t is = 0;
        if ( f.slips )
            return 0;
        bool some = false;
        for ( int i = 0; i < _n; ++i ) {
            const Fighter & e = _f[i];
            if ( !e.alive() || commander( i ) == side || i == _acting || ( f.is( FLIES ) && !e.is( FLIES ) ) || !threatens( e, r, c, static_cast<float>( f.foot ) * 0.5f, 0 ) )
                continue;
            if ( !some )
                is = 255;
            some = true;
            const int d = static_cast<int>( degrees( r - middle( e.row, e.foot ), c - middle( e.column, e.foot ) ) / 45 + 0.5f ) & 3;
            is = static_cast<uint8_t>( is & ~( 17 << d ) );
        }
        return is;
    }
    void Battle::ways()
    {
        const Fighter & f = _f[_acting];
        rows();
        for ( int i = 0; i < SIZE * SIZE; ++i )
            _node[i] = { AFAR, AFAR };
        const bool above = f.is( FLIES ) || f.is( JUMPS );
        const bool sure = f.ill[SURE_FOOTED] || f.finds > 2;
        const int move = moveOf( f ), more = f.is( JUMPS ) ? 0 : move / 4;
        int bare = STEP, brush = STEP;
        if ( !above && !sure && _ground < static_cast<int>( sizeof HARD ) ) {
            const int less = ( f.alignment < TOWNS && HOME[f.alignment] == _ground ? 25 : 0 ) + ( f.finds ? 25 : 0 );
            bare = std::max( STEP, HARD[_ground] - less );
            brush = std::max( STEP, HARD[_ground] + 50 - less );
        }
        int n = 0;
        const auto push = [&]( const uint32_t v ) {
            if ( n == HEAP )
                return;
            int i = n++;
            for ( ; i && _heap[( i - 1 ) / 2] > v; i = ( i - 1 ) / 2 )
                _heap[i] = _heap[( i - 1 ) / 2];
            _heap[i] = v;
        };
        const auto pop = [&]() {
            const uint32_t is = _heap[0], v = _heap[--n];
            int i = 0;
            for ( int k; ( k = i * 2 + 1 ) < n; i = k ) {
                k += k + 1 < n && _heap[k + 1] < _heap[k];
                if ( _heap[k] >= v )
                    break;
                _heap[i] = _heap[k];
            }
            _heap[i] = v;
            return is;
        };
        const int begin = f.row * SIZE + f.column;
        _node[begin].cost = 0;
        if ( f.tower >= 0 ) { /* down from it, to every side */
            const Tower & t = _tower[f.tower];
            for ( int r = t.row - f.foot; r <= t.row + _high; ++r )
                for ( int c = t.column - f.foot; c <= t.column + _high; ++c ) {
                    const bool y = r == t.row - f.foot || r == t.row + _high, x = c == t.column - f.foot || c == t.column + _high;
                    if ( ( y ? c < t.column || c > t.column + _high - f.foot : !x || r < t.row || r > t.row + _high - f.foot ) || inTheWay( f.foot, r, c, _sum ) )
                        continue;
                    _node[r * SIZE + c] = { 400, static_cast<uint16_t>( begin ) };
                    push( 400u << 16 | static_cast<uint32_t>( r * SIZE + c ) );
                }
        }
        else
            push( static_cast<uint32_t>( begin ) );
        const int wall = f.is( JUMPS ) ? STEP : std::max( STEP, ( move - 200 ) / ( f.foot + 1 ) ); /* over it into the castle */
        const auto overWall = [&]( const int r, const int c ) {
            if ( r > _inside + 2 || r + f.foot <= _inside )
                return false;
            for ( int y = std::max( r, _inside ); y < std::min( r + f.foot, _inside + 2 ); ++y )
                for ( int x = c; x < c + f.foot; ++x )
                    if ( const uint8_t is = _cell[y * SIZE + x]; is & WALL || ( is & GATE && shut() ) )
                        return true;
            return false;
        };
        looked = 0;
        while ( n && !f.ill[BOUND] ) {
            const uint32_t v = pop();
            const int cell_ = static_cast<int>( v & 0xFFFF ), cost = static_cast<int>( v >> 16 );
            if ( _node[cell_].cost != cost )
                continue;
            ++looked;
            const int row = cell_ / SIZE, column = cell_ % SIZE;
            if ( _towers && towerAt( f.foot, row, column ) >= 0 )
                continue; /* up there the way ends */
            const uint8_t dear = f.is( JUMPS ) ? 0 : kept( f, row, column );
            for ( int d = 0; d < DIRECTIONS; ++d ) {
                const int r = row + ROW_BY[d], c = column + COLUMN_BY[d];
                if ( r < 0 || c < 0 || r + f.foot > SIZE || c + f.foot > SIZE )
                    continue;
                const int to = r * SIZE + c;
                if ( _node[to].cost <= cost )
                    continue;
                if ( above ? !there( r + f.foot / 2, c + f.foot / 2 ) : inTheWay( f.foot, r, c, _sum ) != 0 )
                    continue;
                int by = above ? STEP : brush != bare && inTheWay( f.foot, r, c, _slow ) ? brush : bare;
                if ( above && _level && ROW_BY[d] < 0 && overWall( r, c ) )
                    by = wall;
                else if ( !above && _towers && towerAt( f.foot, r, c ) >= 0 )
                    by = 400;
                if ( dear >> d & 1 )
                    by += more;
                if ( d & 1 )
                    by += by / 2;
                const int all = cost + by;
                if ( all < _node[to].cost && all < 60000 ) {
                    _node[to] = { static_cast<uint16_t>( all ), static_cast<uint16_t>( cell_ ) };
                    push( static_cast<uint32_t>( all ) << 16 | static_cast<uint32_t>( to ) );
                }
            }
        }
    }
    int Battle::moveOf( const Fighter & f ) const
    {
        const int k = led( f, Fighter::TACTICS );
        const int is = f.move + ( f.ill[HASTED] ? 300 : 0 ) + ( k ? 150 + 150 * k : 0 );
        return f.ill[AGED] || f.ill[SLOWED] ? is / 2 : is;
    }
    int Battle::costTo( const int row, const int column ) const
    {
        return row < 0 || column < 0 || row >= SIZE || column >= SIZE ? AFAR : _node[row * SIZE + column].cost;
    }
    bool Battle::lands( const int row, const int column ) const
    {
        if ( _acting < 0 )
            return false;
        const Fighter & f = _f[_acting];
        return costTo( row, column ) <= moveOf( f ) && !inTheWay( f.foot, row, column, _sum );
    }
    bool Battle::landing( const int row, const int column, int & toRow, int & toColumn ) const
    {
        if ( _acting < 0 )
            return false;
        if ( row >= 0 && column >= 0 && row < SIZE && column < SIZE && cell( row, column ) & TOWER )
            return climb( towerAt( 1, row, column ), toRow, toColumn );
        const int foot = _f[_acting].foot, r0 = row - foot / 2, c0 = column - foot / 2;
        int best = 1 << 30;
        for ( int r = row - foot + 1; r <= row; ++r )
            for ( int c = column - foot + 1; c <= column; ++c ) {
                const int far = ( r - r0 ) * ( r - r0 ) + ( c - c0 ) * ( c - c0 );
                if ( far < best && covers( foot, row - r, column - c ) && lands( r, c ) ) {
                    best = far;
                    toRow = r;
                    toColumn = c;
                }
            }
        return best < 1 << 30 && costTo( toRow, toColumn );
    }

    bool Battle::angle( const int whom, const int asked, int & row, int & column, int & is ) const
    {
        if ( _acting < 0 || whom == _acting || !_f[whom].alive() || barred( _acting, whom ) )
            return false;
        const Fighter &f = _f[_acting], &t = _f[whom];
        const int reach = f.range() + 1, more = t.tower >= 0 ? _high - t.foot : 0;
        float best = 1e9f;
        for ( int r = t.row - f.foot - reach - more; r <= t.row + t.foot + reach + more; ++r )
            for ( int c = t.column - f.foot - reach - more; c <= t.column + t.foot + reach + more; ++c ) {
                const bool stays = r == f.row && c == f.column;
                const int cost = costTo( r, c );
                if ( cost > moveOf( f ) || ( _within && r + f.foot > _inside ) || ( !stays && _towers && towerAt( f.foot, r, c ) >= 0 ) )
                    continue;
                const float y = middle( r, f.foot ) - middle( t.row, t.foot ), x = middle( c, f.foot ) - middle( t.column, t.foot );
                const float far = static_cast<float>( reach ) + static_cast<float>( ( stays ? f.width() : f.foot ) + t.width() ) * 0.5f;
                if ( y * y + x * x >= far * far || inTheWay( f.foot, r, c, _sum ) )
                    continue;
                const float a = degrees( y, x );
                /* of those about as good the nearest */
                const float bad = ( asked < 0 ? 0 : static_cast<float>( static_cast<int>( apart( a, static_cast<float>( asked ) ) / 11.25f ) * 4000 ) ) + static_cast<float>( cost );
                if ( bad < best ) {
                    best = bad;
                    row = r;
                    column = c;
                    is = static_cast<int>( a );
                }
            }
        return best < 1e9f;
    }

    /* ---- numbers ---- */
    float Battle::offenceOf( const Fighter & f, const bool shot ) const
    {
        float v = f.offence[shot] * ( f.tower >= 0 ? 2 : 1 ) * ( 1 + 0.1f * static_cast<float>( led( f, Fighter::OFFENCE ) ) );
        if ( !shot && inWater( f ) )
            v *= 0.75f;
        if ( f.ill[BOUND] )
            v *= 0.5f;
        if ( f.ill[AGED] )
            v *= 0.75f;
        if ( f.ill[WEAK] )
            v *= 0.75f;
        if ( f.ill[LUSTY] && !shot )
            v *= 1.25f;
        if ( f.tonic >> CHOKED & 1 )
            v *= 0.85f;
        if ( f.tonic >> SMOKED & 1 && shot )
            v *= 0.5f;
        if ( f.ill[PRECISE] && shot )
            v *= 1.25f;
        if ( f.ill[GIANT] )
            v *= 1.25f;
        if ( f.ill[DRAGON] )
            v *= 2;
        if ( f.alignment == 0 )
            v *= ( f.ill[PRAYED] ? 1.25f : 1 ) * ( f.ill[UNHOLY] ? 0.8f : 1 );
        if ( f.roll < moraleOf( f ) )
            v *= 1.25f;
        else if ( f.roll < -moraleOf( f ) )
            v *= 0.8f;
        return v;
    }
    float Battle::defenceOf( const Fighter & f, const bool shot ) const
    {
        float v = f.defence[shot] * ( f.tower >= 0 ? 2 : 1 ) * ( 1 + 0.1f * static_cast<float>( led( f, Fighter::DEFENCE ) ) );
        if ( inWater( f ) )
            v *= 0.8f;
        if ( f.defends )
            v *= 1.25f;
        if ( f.ill[AGED] )
            v *= 0.8f;
        for ( const Ill i : { ARMOURED, STONY, HARDENED } )
            v *= f.ill[i] ? 1.25f : 1;
        if ( f.ill[RAYED] )
            v *= 0.8f;
        if ( f.tonic >> CHOKED & 1 )
            v *= 0.85f;
        if ( f.ill[UNHOLY] && f.alignment == 0 )
            v *= 0.8f;
        if ( f.ill[DEFENDER] && f.defends )
            v *= 1.5f;
        if ( f.ill[BLURRED] && shot )
            v *= 1.5f;
        if ( _ground < static_cast<int>( sizeof HARD ) && f.alignment < TOWNS && HOME[f.alignment] == _ground && !f.is( FLIES ) && inTheWay( f.foot, f.row, f.column, _slow ) )
            v *= 1.25f; /* at home in the brush */
        return v;
    }
    /* what is no better than nothing of a skin is not overcome */
    float Battle::overcomes( const Fighter & by, const float skin, const bool shot )
    {
        return by.pierce[shot] > skin ? std::max( skin, 1.0f ) : by.pierce[shot];
    }
    void Battle::led()
    {
        memset( _led, 0, sizeof _led );
        for ( int i = 0; i < _n; ++i )
            for ( int k = 0; k < 4 && _f[i].hero() && _f[i].alive(); ++k ) {
                uint8_t & is = _led[commander( i )][k];
                is = std::max( is, _f[i].leads[k] );
            }
    }
    int32_t Battle::harm( int32_t damage, const Fighter & by, const Fighter & to, const bool shot, const int far ) const
    {
        if ( !shot && by.is( CHARGES ) && far > 500 )
            damage = damage * ( far * 10 / 350 + 85 ) / 100;
        if ( by.is( SLAYS_GIANTS ) && to.level == 4 && !to.hero() )
            damage *= 2;
        if ( by.hunts && to.alignment == 2 && !to.hero() )
            damage += damage * by.hunts / 100;
        if ( by.ill[SLAYING] && to.level == 4 && !to.hero() )
            damage += damage / 2;
        if ( const int is = shot ? 0 : over( by, to ) ) {
            static const float BONUS[4] = { 1, 1.25f, 1.5f, 2 };
            damage = static_cast<int32_t>( is == 1 ? static_cast<float>( damage ) / BONUS[_level] : static_cast<float>( damage ) * BONUS[_level] );
        }
        damage = static_cast<int32_t>( static_cast<float>( damage ) * std::clamp( offenceOf( by, shot ) * overcomes( by, to.skin, shot ) / defenceOf( to, shot ), 0.05f, 20.0f ) );
        if ( ( by.alignment == 0 && to.is( LIFE_WARD ) ) || ( by.alignment == 2 && to.is( DEATH_WARD ) ) || ( by.alignment == 3 && to.is( CHAOS_WARD ) ) || ( by.alignment == 1 && to.is( ORDER_WARD ) ) ||
             ( by.alignment == 4 && to.is( NATURE_WARD ) ) )
            damage = damage * 2 / 3;
        if ( ( by.is( FIRE ) || by.is( BREATH ) || by.is( WIDE_BREATH ) || ( by.is( GREAT_AREA ) && shot ) ) && to.is( NO_FIRE ) )
            damage /= 2;
        if ( by.is( COLD ) && to.is( NO_COLD ) )
            damage /= 2;
        return std::max<int32_t>( damage, 1 );
    }
    int32_t Battle::roll( const Fighter & by, const Fighter & to, const bool shot, const int far )
    {
        const int least = by.ill[BLESSED] ? by.most : by.least, most = by.ill[CURSED] ? by.least : by.most;
        const int n = std::min<int32_t>( by.many, 10 );
        int32_t sum = 0;
        for ( int i = 0; i < n; ++i )
            sum += least + chance( most - least + 1 );
        if ( by.many > 10 )
            sum = static_cast<int32_t>( static_cast<int64_t>( sum ) * by.many / 10 );
        return harm( sum, by, to, shot, far );
    }
    void Battle::range( const int who, const int whom, const bool shot, int32_t & least, int32_t & most ) const
    {
        const Fighter &a = _f[who], &b = _f[whom];
        const int by = shot ? std::max( 1, harms( who, whom ) ) : 1;
        least = std::max<int32_t>( 1, harm( ( a.ill[BLESSED] ? a.most : a.least ) * a.many, a, b, shot, 0 ) / by );
        most = std::max<int32_t>( 1, harm( ( a.ill[CURSED] ? a.least : a.most ) * a.many, a, b, shot, 0 ) / by );
    }

    /* ---- shots ---- */
    bool Battle::near( const int who ) const
    {
        const Fighter & f = _f[who];
        for ( int i = 0; i < _n && f.tower < 0; ++i )
            if ( _f[i].awake() && i != who && commander( i ) != commander( who ) && threatens( _f[i], middle( f.row, f.foot ), middle( f.column, f.foot ), static_cast<float>( f.foot ) * 0.5f, 1 ) )
                return true;
        return false;
    }
    bool Battle::canShoot( const int who ) const
    {
        return who >= 0 && _f[who].alive() && _f[who].is( SHOOTS ) && _f[who].shots > 0 && !_f[who].ill[FORGETS] && !_f[who].ill[PEACEFUL] && !near( who );
    }
    /* what is between the two: the first enemy catches the shot; behind what hides it does half the harm */
    int Battle::harms( const int who, const int whom ) const
    {
        if ( who == whom || !_f[whom].alive() || barred( who, whom ) || !canShoot( who ) )
            return 0;
        const Fighter & t = _f[whom];
        int hidden = 0;
        return aimed( who, middle( t.row, t.foot ), middle( t.column, t.foot ), whom, hidden ) ? farther( _f[who], away( _f[who], t ), hidden ) : 0;
    }
    bool Battle::aimed( const int who, const float row, const float column, const int whom, int & hidden ) const
    {
        const Fighter & f = _f[who];
        const float r = middle( f.row, f.foot ), c = middle( f.column, f.foot );
        const int n = static_cast<int>( std::max( fabsf( row - r ), fabsf( column - c ) ) );
        hidden = 0;
        int first = 0, last = 0, own = 0; /* the steps to the wall, and out of its own cells */
        /* over a wall: into the castle to who is close behind it, out of it from close behind it; and to and from the towers */
        const auto over_ = [&]( const int i, const int to ) {
            if ( to >= 0 && _f[to].tower >= 0 && first ) {
                hidden = 1;
                return true;
            }
            if ( !first || f.tower >= 0 )
                return true;
            if ( row >= r )
                return last - own <= 4;
            hidden = 1;
            return i - first <= 4;
        };
        for ( int i = 1; i <= n; ++i ) {
            const int y = static_cast<int>( r + ( row - r ) * static_cast<float>( i ) / static_cast<float>( n ) ), x = static_cast<int>( c + ( column - c ) * static_cast<float>( i ) / static_cast<float>( n ) );
            if ( y < 0 || x < 0 || y >= SIZE || x >= SIZE )
                continue;
            if ( const uint8_t c_ = _cell[y * SIZE + x]; c_ & WALL || ( c_ & GATE && shut() ) ) {
                first = first ? first : i;
                last = i;
            }
            else if ( c_ & HIDES )
                hidden = 1;
            const int is = _who[y * SIZE + x];
            if ( is == who )
                own = i;
            if ( is == 255 || is == who )
                continue;
            if ( is == whom )
                return over_( i, is );
            if ( commander( is ) != commander( who ) && whom >= 0 && over_( i, is ) )
                return false;
        }
        return over_( n, at( static_cast<int>( row ), static_cast<int>( column ) ) );
    }
    int Battle::farther( const Fighter & f, const float far, const int hidden ) const
    {
        const int by = f.is( FAR_SHOT ) ? 1 : f.is( SHORT_SHOT ) ? ( far >= 40 ? 4 : far >= 20 ? 2 : 1 ) : far >= 40 ? 2 : 1;
        return hidden && !f.is( OVER_ALL ) ? by * 2 : by;
    }

    /* ---- what is told ---- */
    Act & Battle::tell( const Act::Kind k, const int who, const int whom )
    {
        static Act none H3_COLD;
        Act & a = _acts < ACTS ? _act[_acts++] : none;
        a = {};
        a.kind = k;
        a.who = static_cast<uint8_t>( who );
        a.whom = static_cast<uint8_t>( whom );
        a.facing = who < _n ? _f[who].facing : 0;
        return a;
    }
    int Battle::facingTo( const Fighter & a, const Fighter & b ) const
    {
        return static_cast<int>( degrees( middle( b.row, b.foot ) - middle( a.row, a.foot ), middle( b.column, b.foot ) - middle( a.column, a.foot ) ) / 45 + 0.5f ) & 7;
    }
    void Battle::face( const int who, const int whom )
    {
        _f[who].facing = static_cast<uint8_t>( facingTo( _f[who], _f[whom] ) );
    }

    /* the way there is written down from its beginning */
    void Battle::go( const int row, const int column )
    {
        Fighter & f = _f[_acting];
        const int to = row * SIZE + column, begin = f.row * SIZE + f.column;
        _far = _node[to].cost;
        if ( to == begin )
            return;
        const int tower = _towers ? towerAt( f.foot, row, column ) : -1;
        const int last = tower < 0 ? to : ( _tower[tower].row + ( _high - f.foot ) / 2 ) * SIZE + _tower[tower].column + ( _high - f.foot ) / 2;
        const auto apart_ = []( const int a, const int b ) { return std::max( abs( a / SIZE - b / SIZE ), abs( a % SIZE - b % SIZE ) ); };
        const auto from = [&]( const int i ) -> int { return i == last && last != to ? to : _node[i].from; };
        bool gates = shut() && atGate( f.foot, row, column );
        int n = 1;
        for ( int i = last; i != begin; i = from( i ) ) {
            n += apart_( i, from( i ) );
            gates = gates || ( shut() && !f.is( FLIES ) && !f.is( JUMPS ) && atGate( f.foot, i / SIZE, i % SIZE ) );
        }
        if ( gates )
            opens();
        const bool room = _steps + n <= STEPS;
        if ( room ) {
            int k = _steps + n - 1;
            for ( int i = last; i != begin; i = from( i ) ) /* down from a tower and up to it is more than a step */
                for ( int b = from( i ), all = apart_( i, b ), j = all; j; --j )
                    _step[k--] = { static_cast<int16_t>( b / SIZE + ( i / SIZE - b / SIZE ) * j / all ), static_cast<int16_t>( b % SIZE + ( i % SIZE - b % SIZE ) * j / all ) };
            _step[k] = { f.row, f.column };
        }
        const int before_ = from( last );
        mark( _acting, false );
        const int d = static_cast<int>( degrees( static_cast<float>( last / SIZE - before_ / SIZE ), static_cast<float>( last % SIZE - before_ % SIZE ) ) / 45 + 0.5f ) & 7;
        f.row = static_cast<int16_t>( last / SIZE );
        f.column = static_cast<int16_t>( last % SIZE );
        f.tower = static_cast<int8_t>( tower );
        f.on = static_cast<uint8_t>( _high );
        f.facing = static_cast<uint8_t>( d );
        mark( _acting, true );
        Act & a = tell( Act::WALK, _acting );
        a.row = f.row;
        a.column = f.column;
        a.from = static_cast<int16_t>( _steps );
        a.steps = static_cast<int16_t>( room ? n : 0 );
        if ( room )
            _steps += n;
        for ( int i = 0; i < _n; ++i ) /* who was held by it is free */
            if ( _f[i].ill[BOUND] && _f[i].bound == _acting ) {
                _f[i].ill[BOUND] = 0;
                _f[i].bound = -1;
            }
    }

    /* ---- blows ---- */
    void Battle::blow( const int who, const int whom, const bool answer, const bool with )
    {
        face( who, whom );
        const Fighter & f = _f[who];
        Act & a = tell( answer ? Act::ANSWER : Act::STRIKE, who, whom );
        a.with = with;
        const auto hit = [&]( const int t ) {
            if ( _blows < static_cast<int>( sizeof _blow / sizeof *_blow ) )
                _blow[_blows++] = { static_cast<uint8_t>( who ), static_cast<uint8_t>( t ), roll( f, _f[t], false, who == _acting ? _far : 0 ), f.many };
        };
        hit( whom );
        const bool wide = f.is( WIDE_BREATH ), many = f.is( THREE_HEADS ) || f.is( ALL_AROUND );
        if ( wide || many ) {
            const float arc = f.is( ALL_AROUND ) ? 360 : 135, y = middle( f.row, f.foot ), x = middle( f.column, f.foot ), far = static_cast<float>( f.foot ) * 0.5f + static_cast<float>( f.range() + ( wide ? 9 : 2 ) );
            for ( int i = 0; i < _n; ++i ) {
                const Fighter & t = _f[i];
                if ( i == who || i == whom || !t.alive() || ( !wide && commander( i ) == commander( who ) ) || ( wide && t.is( NO_FIRE ) ) )
                    continue;
                bool in = false;
                for ( int r = 0; r < t.foot && !in; ++r )
                    for ( int c = 0; c < t.foot && !in; ++c ) {
                        const float dy = static_cast<float>( t.row + r ) + 0.5f - y, dx = static_cast<float>( t.column + c ) + 0.5f - x;
                        in = covers( t.foot, r, c ) && dy * dy + dx * dx <= far * far && apart( degrees( dy, dx ), f.facing * 45.0f ) * 2 <= arc;
                    }
                if ( in )
                    hit( i );
            }
        }
        else if ( f.is( BREATH ) ) { /* who stands behind in the same line, friends too */
            const float y = middle( f.row, f.foot ), x = middle( f.column, f.foot );
            const float dy = middle( _f[whom].row, _f[whom].foot ) - y, dx = middle( _f[whom].column, _f[whom].foot ) - x, d = std::max( sqrtf( dy * dy + dx * dx ), 1.0f );
            const float far = static_cast<float>( f.range() + 9 ) + static_cast<float>( f.foot ) * 0.5f;
            uint32_t had = 1u << who | 1u << whom;
            for ( float k = 1; k <= far; k += 0.5f ) {
                const int is = at( static_cast<int>( y + dy / d * k ), static_cast<int>( x + dx / d * k ) );
                if ( is < 0 || had >> is & 1 || _f[is].is( NO_FIRE ) )
                    continue;
                had |= 1u << is;
                hit( is );
            }
        }
    }
    bool Battle::resists( const Fighter & f )
    {
        const int most = f.is( NO_MAGIC ) ? 100 : f.is( MOST_MAGIC ) ? 75 : f.is( HALF_MAGIC ) ? 50 : 0;
        const int is = 100 - ( 100 - most ) * ( 100 - f.ward ) / 100;
        return is && chance( 100 ) < is;
    }
    void Battle::infect( const int by, const int whom, const Ill ill, const int turns, const char * const word )
    {
        Fighter & f = _f[whom];
        if ( !f.alive() || resists( f ) )
            return;
        f.ill[ill] = static_cast<uint8_t>( turns < 255 && whom == _acting ? turns + 1 : turns );
        tell( Act::TELLS, whom, by ).word = word;
    }
    int32_t Battle::hurt( const int who, const int whom, int32_t damage, const bool lucky, const bool with, const char * const word )
    {
        Fighter & f = _f[whom];
        if ( !f.alive() )
            return 0;
        int8_t luck = 0;
        if ( lucky ) {
            const int is = chance( 10 );
            if ( is < luckOf( f ) )
                damage = std::max<int32_t>( 1, damage * 2 / 3 ), luck = 1;
            else if ( is < -luckOf( f ) )
                damage += damage / 2, luck = -1;
        }
        if ( f.ill[PROTECTED] && f.saviour >= 0 && _f[f.saviour].alive() )
            return hurt( who, f.saviour, damage, false, with, "martyr_protector" );
        if ( f.ill[SHIELDED] ) {
            const int32_t kept_ = std::min<int32_t>( f.power[SHIELDED], damage );
            f.power[SHIELDED] = static_cast<int16_t>( f.power[SHIELDED] - kept_ );
            damage -= kept_;
            if ( !f.power[SHIELDED] )
                f.ill[SHIELDED] = 0;
            if ( !damage ) {
                Act & a = tell( Act::TELLS, whom, who );
                a.with = with;
                a.word = "celestial armor";
                return 0;
            }
        }
        damage = std::min( damage, f.hits() );
        const int32_t before_ = f.many;
        int32_t left = f.hits() - damage;
        if ( f.ill[GUARDED] ) { /* some of those who would fall live on */
            const int32_t falls_ = f.many - ( left + f.health - 1 ) / f.health, saved = std::min<int32_t>( falls_, f.power[GUARDED] );
            if ( saved ) {
                left = std::min( f.hits(), left + saved * f.health );
                damage = f.hits() - left;
                f.power[GUARDED] = static_cast<int16_t>( f.power[GUARDED] - saved );
                if ( !f.power[GUARDED] )
                    f.ill[GUARDED] = 0;
                tell( Act::TELLS, whom, who ).word = "guardian_angel";
            }
        }
        f.many = ( left + f.health - 1 ) / f.health;
        f.hurt = f.many ? f.many * f.health - left : 0;
        f.ill[BLIND] = 0;
        Act & a = tell( Act::HURT, whom, who );
        a.with = with;
        a.n = damage;
        a.dead = before_ - f.many;
        a.left = f.many;
        a.word = word;
        a.luck = luck;
        if ( !f.many )
            falls( whom );
        return damage;
    }
    void Battle::falls( const int who )
    {
        Fighter & f = _f[who];
        if ( f.is( REBORN ) && !f.rose ) { /* it rises from its ashes, once, a fifth of them */
            f.rose = true;
            f.many = std::max<int32_t>( 1, f.first / 5 );
            f.gone = std::min( f.gone, f.first - f.many ); /* those too of whom nothing was left */
            f.hurt = 0;
            memset( f.ill, 0, sizeof f.ill );
            renew( f );
            Act & a = tell( Act::MENDED, who );
            a.n = f.many * f.health;
            a.left = f.many;
            a.word = "rebirth";
            return;
        }
        mark( who, false );
        tell( Act::FALLS, who );
        for ( Fighter & o : _f )
            if ( o.saviour == who ) {
                o.saviour = -1;
                take( o, PROTECTED );
            }
        for ( int i = 0; i < _n; ++i )
            if ( _f[i].ill[BOUND] && _f[i].bound == who ) {
                _f[i].ill[BOUND] = 0;
                _f[i].bound = -1;
            }
    }

    /* what the blows do, all of them after they were struck */
    void Battle::after( const bool shot )
    {
        const int n = _blows;
        _blows = 0;
        int32_t did[sizeof _blow / sizeof *_blow];
        for ( int i = 0; i < n; ++i ) {
            Blow & b = _blow[i];
            Fighter & t = _f[b.whom];
            if ( t.is( BLOCKS ) && t.awake() && chance( 100 ) < 30 ) {
                tell( Act::BLOCKED, b.whom, b.who ).word = "block";
                did[i] = 0;
                continue;
            }
            if ( t.robe ) { /* it has turned so many away then */
                --t.robe;
                tell( Act::BLOCKED, b.whom, b.who ).word = "block";
                did[i] = 0;
                continue;
            }
            did[i] = hurt( b.who, b.whom, b.damage, true, i > 0 );
        }
        for ( int i = 0; i < n; ++i ) {
            const int who = _blow[i].who, whom = _blow[i].whom;
            Fighter &f = _f[who], &t = _f[whom];
            const int32_t many = _blow[i].many;
            if ( !did[i] )
                continue;
            if ( !shot && t.is( FIRE_SHIELD ) && f.alive() && !f.is( NO_FIRE ) && !f.is( NO_MAGIC ) )
                hurt( whom, who, f.is( CHAOS_WARD ) ? ( ( did[i] + 3 ) / 4 + 1 ) / 2 : ( did[i] + 3 ) / 4, false, false, "fire_shield" );
            if ( !shot && t.ill[RETRIBUTES] && f.alive() && commander( who ) != commander( whom ) )
                hurt( whom, who, t.power[RETRIBUTES], false, false, "holy retribution" );
            if ( t.ill[PAINFUL] && f.alive() )
                hurt( whom, who, ( did[i] + 1 ) / 2, false, false, "pain_mirror" );
            if ( !t.alive() )
                continue;
            if ( !shot && f.ill[FLAMING] && !t.is( NO_FIRE ) )
                hurt( who, whom, f.power[FLAMING], false, false, "firebreathing" );
            if ( !shot && f.burns && t.alive() && !t.is( NO_FIRE ) )
                hurt( who, whom, f.burns, false, false, "firebreathing" );
            if ( !shot && f.bolts && t.alive() )
                hurt( who, whom, f.bolts, false, false, "lightning" );
            if ( !t.alive() )
                continue;
            if ( ( f.is( POISONS ) || f.brings[shot] == POISONED ) && t.living() && !resists( t ) ) {
                const int32_t sick = ( t.is( DEATH_WARD ) ? did[i] / 2 : did[i] ) / 4;
                if ( sick > t.poison ) {
                    t.poison = sick;
                    t.ill[POISONED] = 255;
                    tell( Act::TELLS, whom, who ).word = "poison";
                }
            }
            if ( f.is( STONES ) && t.living() && !t.hero() && !t.is( SEES_NOT ) ) {
                static const int16_t OF_1000[4] = { 250, 100, 50, 20 };
                const int one = OF_1000[std::clamp<int>( t.level, 1, 4 ) - 1] * ( t.is( NO_MAGIC ) ? 0 : t.is( HALF_MAGIC ) ? 50 : t.is( MOST_MAGIC ) ? 25 : 100 ) / 100;
                int32_t k = 0;
                if ( many * one >= 500 )
                    for ( int j = 0; j < std::min<int32_t>( many, 100 ); ++j )
                        k += chance( 1000 ) < one;
                if ( many > 100 )
                    k = k * many / 100;
                if ( k )
                    hurt( who, whom, k >= t.many ? t.hits() : k * t.health, false, false, "stone_gaze" );
            }
            if ( t.alive() && f.is( WEAKENS ) && t.living() && !t.ill[WEAK] )
                infect( who, whom, WEAK, 255, "weakness" );
            if ( const uint8_t with = f.brings[shot]; t.alive() && ( with == SAD || with == SLOWED ) && !t.ill[with] && !( with == SAD && !t.living() ) )
                infect( who, whom, static_cast<Ill>( with ), 255, with == SAD ? "sorrow" : "slow" );
            else if ( t.alive() && with == BOUND && t.is( FLIES ) && !resists( t ) ) {
                t.tonic |= 1 << GROUNDED;
                renew( t );
            }
            if ( t.alive() && ( shot ? f.brings[1] == STUNNED : f.is( STUNS ) ) && !( t.safe & SAFE_STUN ) && t.living() && chance( 100 ) < did[i] * 100 / ( t.hits() + did[i] ) - 5 )
                infect( who, whom, STUNNED, 1, "stun" );
            if ( shot || !t.alive() )
                continue;
            if ( f.is( AGES ) && t.living() && !t.ill[AGED] )
                infect( who, whom, AGED, 255, "aging" );
            if ( f.is( BLINDS ) && t.living() && !t.is( SEES_NOT ) && chance( 100 ) < 30 )
                infect( who, whom, BLIND, 3, "blind" );
            if ( f.is( CURSES ) && !t.ill[CURSED] )
                infect( who, whom, CURSED, 255, "curse" );
            if ( f.is( FREEZES ) && !t.is( NO_COLD ) && !t.is( ELEMENTAL ) && chance( 100 ) < 30 )
                infect( who, whom, FROZEN, 2, "frozen" );
            if ( f.is( DEVOURS ) && !t.hero() ) {
                int32_t k = 0;
                for ( int j = 0; j < std::min<int32_t>( many, 100 ); ++j )
                    k += !chance( 10 );
                if ( many > 100 )
                    k = k * many / 100;
                k = std::min( k, ( many + 9 ) / 10 );
                if ( k )
                    hurt( who, whom, k >= t.many ? t.hits() : k * t.health, false, false, "devour" );
            }
            if ( t.alive() && f.is( HYPNOTIZES ) && t.living() && chance( 10 ) < 3 )
                infect( who, whom, CHARMED, 1, "hypnotize" );
            if ( t.alive() && f.is( BINDS ) && f.alive() && !t.is( GHOSTLY ) ) {
                t.ill[BOUND] = 255;
                t.bound = static_cast<int8_t>( who );
                tell( Act::TELLS, whom, who ).word = "binding";
            }
            if ( t.alive() && f.is( LIGHTNING ) && !resists( t ) )
                hurt( who, whom, many * 30, false, false, "lightning" );
        }
        for ( int i = 0; i < n && !shot; ++i ) {
            Fighter & f = _f[_blow[i].who];
            const Fighter & t = _f[_blow[i].whom];
            if ( !f.is( DRINKS ) || !f.alive() || !did[i] || !t.living() )
                continue;
            const int32_t before_ = f.hits(), want = ( did[i] + 1 ) / 2;
            const int32_t left = std::min<int32_t>( f.first * f.health, before_ + ( t.is( DEATH_WARD ) ? ( want + 1 ) / 2 : want ) );
            if ( left <= before_ )
                continue;
            f.many = ( left + f.health - 1 ) / f.health;
            f.hurt = f.many * f.health - left;
            f.gone = std::min( f.gone, f.first - f.many );
            Act & a = tell( Act::MENDED, _blow[i].who );
            a.n = left - before_;
            a.left = f.many;
            a.word = "vampirism";
        }
    }
    bool Battle::answers( const int who, const int by, const bool shot ) const
    {
        const Fighter &f = _f[who], &a = _f[by];
        if ( !f.awake() || f.answered || commander( who ) == commander( by ) || barred( who, by ) )
            return false;
        if ( shot )
            return canShoot( who ) && harms( who, by ) > 0;
        if ( a.is( NO_ANSWER ) || ( a.range() > f.range() && away( a, f ) >= static_cast<float>( f.range() + 1 ) ) )
            return false;
        return !( ( a.is( FRIGHTENS ) || a.ill[DREADED] ) && f.living() && !f.is( DEATH_WARD ) && !( f.safe & ( SAFE_FEAR | SAFE_MIND ) ) );
    }

    bool Battle::walk( const int row, const int column )
    {
        if ( _acting < 0 || !lands( row, column ) || !costTo( row, column ) )
            return false;
        go( row, column );
        done();
        return true;
    }
    bool Battle::strike( const int whom, const int row, const int column )
    {
        if ( _acting < 0 || whom < 0 || whom >= _n || whom == _acting || !_f[whom].alive() || barred( _acting, whom ) || !lands( row, column ) || ( commander( whom ) == commander( _acting ) && !rages( _acting ) ) )
            return false;
        const int who = _acting;
        Fighter &f = _f[who], &t = _f[whom];
        Fighter there_ = f;
        if ( row != f.row || column != f.column ) {
            if ( _towers && towerAt( f.foot, row, column ) >= 0 )
                return false;
            there_.tower = -1;
        }
        there_.row = static_cast<int16_t>( row );
        there_.column = static_cast<int16_t>( column );
        if ( away( there_, t ) >= static_cast<float>( f.range() + 1 ) )
            return false;
        const int homeRow = f.row, homeColumn = f.column, homeTower = f.tower;
        acts_( f );
        go( row, column );
        int left = 1 + f.is( TWO_BLOWS ) + ( f.ill[QUICK] != 0 );
        bool answered = false;
        if ( answers( whom, who, false ) || ( rages( who ) && commander( whom ) == commander( who ) && t.awake() && !t.answered ) ) {
            bool first = f.is( STRIKES_FIRST ) && !t.is( NEVER_SECOND ), second = t.is( STRIKES_FIRST ) && !f.is( NEVER_SECOND );
            if ( !first && _far < 400 )
                second = false;
            answered = true;
            const auto back = [&]() { t.answered = !t.is( ALWAYS_ANSWERS ); };
            if ( first == second ) {
                blow( who, whom, false, false );
                blow( whom, who, true, true );
                back();
                after( false );
                --left;
            }
            else if ( first ) {
                blow( who, whom, false, false );
                after( false );
                --left;
                if ( t.awake() && f.alive() && !t.ill[CHARMED] ) {
                    blow( whom, who, true, false );
                    back();
                    after( false );
                }
                else
                    answered = false;
            }
            else {
                blow( whom, who, true, false );
                back();
                after( false );
            }
        }
        while ( left-- > 0 && f.awake() && t.alive() ) {
            blow( who, whom, false, false );
            after( false );
        }
        const auto runs = [&]( const int from, const int is ) { /* in fear, straight away from it */
            Fighter & r = _f[is];
            if ( !r.alive() || r.tower >= 0 || r.hero() || !r.living() || r.is( DEATH_WARD ) || r.ill[BOUND] || r.ill[FROZEN] || resists( r ) )
                return;
            const int d = facingTo( _f[from], r );
            int n = 0;
            const int begin_ = _steps;
            const bool room = _steps + 7 <= STEPS;
            if ( room )
                _step[_steps++] = { r.row, r.column };
            mark( is, false );
            for ( int far = 0; far < 6; far += d & 1 ? 2 : 1 ) {
                const int y = r.row + ROW_BY[d], x = r.column + COLUMN_BY[d];
                if ( !fits( r.foot, y, x, is ) )
                    break;
                r.row = static_cast<int16_t>( y );
                r.column = static_cast<int16_t>( x );
                ++n;
                if ( room )
                    _step[_steps++] = { r.row, r.column };
            }
            mark( is, true );
            if ( !n ) {
                _steps = begin_;
                return;
            }
            r.facing = static_cast<uint8_t>( d );
            tell( Act::TELLS, is, from ).word = "panic";
            Act & a = tell( Act::WALK, is );
            a.row = r.row;
            a.column = r.column;
            a.from = static_cast<int16_t>( begin_ );
            a.steps = static_cast<int16_t>( room ? n + 1 : 0 );
        };
        take( f, BERSERK );
        if ( f.is( FRIGHTENS ) && f.alive() )
            runs( who, whom );
        else if ( answered && t.is( FRIGHTENS ) && t.alive() )
            runs( whom, who );
        if ( f.is( RETURNS ) )
            home( who, homeRow, homeColumn, homeTower, whom );
        done();
        return true;
    }

    void Battle::fire( const int who, const int whom, const bool answer )
    {
        Fighter & f = _f[who];
        const Fighter & t = _f[whom];
        const int by = std::max( 1, harms( who, whom ) );
        face( who, whom );
        if ( !f.is( ENDLESS ) )
            --f.shots;
        Act & a = tell( Act::SHOT, who, whom );
        a.with = answer;
        a.row = static_cast<int16_t>( t.row + t.foot / 2 );
        a.column = static_cast<int16_t>( t.column + t.foot / 2 );
        _blow[_blows++] = { static_cast<uint8_t>( who ), static_cast<uint8_t>( whom ), std::max<int32_t>( 1, roll( f, t, true, 0 ) / by ), f.many };
    }
    bool Battle::shoot( const int whom )
    {
        if ( _acting < 0 || whom < 0 || whom >= _n || ( commander( whom ) == commander( _acting ) && !rages( _acting ) ) )
            return false;
        const int who = _acting;
        Fighter &f = _f[who], &t = _f[whom];
        if ( f.is( AREA ) || f.is( GREAT_AREA ) )
            return shootAt( t.row + t.foot / 2, t.column + t.foot / 2 );
        if ( !harms( who, whom ) )
            return false;
        acts_( f );
        int left = std::min<int>( 1 + f.is( TWO_SHOTS ) + ( f.ill[QUICK] != 0 ), f.is( ENDLESS ) ? 9 : f.shots );
        const bool answer = answers( whom, who, true ), first = f.is( SHOT_FIRST ) && !t.is( SHOT_FIRST );
        fire( who, whom, false );
        --left;
        if ( answer && !first ) {
            t.answered = !t.is( ALWAYS_ANSWERS );
            fire( whom, who, true );
        }
        after( true );
        if ( answer && first && t.awake() && t.shots > 0 && !t.answered ) {
            t.answered = !t.is( ALWAYS_ANSWERS );
            fire( whom, who, false );
            _act[_acts - 1].with = 0;
            after( true );
        }
        while ( left-- > 0 && f.awake() && t.alive() && harms( who, whom ) ) {
            fire( who, whom, false );
            after( true );
        }
        done();
        return true;
    }
    bool Battle::shootAt( const int row, const int column )
    {
        const int who = _acting;
        if ( who < 0 || !there( row, column ) || !canShoot( who ) || !( _f[who].is( AREA ) || _f[who].is( GREAT_AREA ) ) )
            return false;
        Fighter & f = _f[who];
        const float y = static_cast<float>( row ) + 0.5f, x = static_cast<float>( column ) + 0.5f, r = middle( f.row, f.foot ), c = middle( f.column, f.foot ), radius = f.is( GREAT_AREA ) ? 8 : 5;
        const float far = sqrtf( ( y - r ) * ( y - r ) + ( x - c ) * ( x - c ) ) - static_cast<float>( f.foot ) * 0.5f;
        int hidden = 0;
        if ( !aimed( who, y, x, -1, hidden ) )
            return false;
        const int by = farther( f, far, hidden );
        acts_( f );
        for ( int left = 1 + f.is( TWO_SHOTS ) + ( f.ill[QUICK] != 0 ); left-- > 0 && f.awake() && f.shots > 0; ) {
            f.facing = static_cast<uint8_t>( static_cast<int>( degrees( y - r, x - c ) / 45 + 0.5f ) & 7 );
            --f.shots;
            Act & a = tell( Act::SHOT, who );
            a.row = static_cast<int16_t>( row );
            a.column = static_cast<int16_t>( column );
            for ( int i = 0; i < _n; ++i ) {
                const Fighter & t = _f[i];
                if ( !t.alive() || t.ill[HALLOWED] || ( guards( t ) && row >= _inside ) )
                    continue;
                const float dy = middle( t.row, t.foot ) - y, dx = middle( t.column, t.foot ) - x, d = sqrtf( dy * dy + dx * dx ) - static_cast<float>( t.foot ) * 0.5f;
                if ( d < radius && !( f.is( GREAT_AREA ) && t.is( NO_FIRE ) && d > 0 ) )
                    _blow[_blows++] = { static_cast<uint8_t>( who ), static_cast<uint8_t>( i ), std::max<int32_t>( 1, roll( f, t, true, 0 ) / by ), f.many };
            }
            after( true );
        }
        done();
        return true;
    }

    void Battle::wait()
    {
        if ( _acting < 0 )
            return;
        if ( _f[_acting].waits )
            return defend();
        _f[_acting].waits = true;
        tell( Act::WAITS, _acting ).word = "wait";
        next();
    }
    void Battle::defend()
    {
        if ( _acting < 0 )
            return;
        _f[_acting].defends = true;
        tell( Act::DEFENDS, _acting ).word = "defend";
        done();
    }
    int Battle::binds() const
    {
        for ( int i = 0; i < _n; ++i )
            if ( _f[i].chains && _f[i].alive() )
                return i;
        return -1;
    }
    bool Battle::flee( const int side, const int32_t paid )
    {
        if ( _over != GOES_ON || binds() >= 0 )
            return false;
        _paid = paid;
        _over = side ? FIRST_WON : SECOND_WON;
        _fled = side;
        _acting = -1;
        return true;
    }

    World::Outcome Battle::outcome() const
    {
        World::Outcome o = {};
        o.won = static_cast<int8_t>( _over == FIRST_WON ? 0 : _over == SECOND_WON ? 1 : -1 );
        o.fled = static_cast<int8_t>( _fled );
        o.paid = _paid;
        for ( auto & side : o.left )
            std::fill( side, side + STACKS, -1 );
        for ( auto & side : o.points )
            std::fill( side, side + STACKS, static_cast<int16_t>( -1 ) );
        for ( auto & d : o.drunk )
            d = { NONE, 0 };
        std::copy( _drink, _drink + _drunk, o.drunk );
        for ( int i = 0; i < _n; ++i ) {
            const Fighter & f = _f[i];
            if ( f.slot >= STACKS )
                continue;
            o.left[f.side][f.slot] = f.many;
            o.hurt[f.side][f.slot] = static_cast<int16_t>( !f.alive() ? 0 : _fled == f.side && !_paid ? f.flesh - 1 : std::min<int32_t>( f.hurt, f.flesh - 1 ) );
            o.angel[f.side] = static_cast<uint8_t>( o.angel[f.side] | ( f.ill[GUARDED] ? 1 << f.slot : 0 ) );
            o.points[f.side][f.slot] = f.hero() ? std::max<int16_t>( f.points, 0 ) : static_cast<int16_t>( -1 );
        }
        return o;
    }

    /* ---- whose turn it is ---- */
    int Battle::speedOf( const Fighter & f ) const
    {
        const int s = ( f.speed + led( f, Fighter::TACTICS ) + ( f.ill[HASTED] ? 3 : 0 ) ) / ( f.ill[AGED] || f.ill[SLOWED] ? 2 : 1 ) + ( f.roll < -moraleOf( f ) ? 0 : 1000 ) + ( f.roll < moraleOf( f ) ? 1000 : 0 );
        return f.waits ? -s : s;
    }
    bool Battle::before( const Fighter & a, const Fighter & b ) const
    {
        const int by = speedOf( a ) - speedOf( b );
        if ( by )
            return by > 0;
        const int first = a.side ^ ( a.ill[CHARMED] != 0 ), second = b.side ^ ( b.ill[CHARMED] != 0 );
        return first != second && first != _last;
    }
    void Battle::done()
    {
        const int who = _acting;
        Fighter & f = _f[who];
        f.moved = true;
        passes( f );
        shuts();
        next();
    }
    void Battle::passes( Fighter & f )
    {
        for ( uint8_t & t : f.ill )
            if ( t && t < 255 )
                --t;
        renew( f );
    }
    void Battle::newTurn()
    {
        ++_turn;
        for ( int i = 0; i < _n; ++i ) {
            Fighter & f = _f[i];
            f.moved = f.waits = f.mended = f.sick = f.answered = false;
            if ( f.wand >= 0 && _turn > 1 )
                f.charge = static_cast<int16_t>( std::min( f.charge + f.gains, 30 ) );
            f.roll = static_cast<int8_t>( chance( 10 ) );
        }
    }
    void Battle::spirits()
    {
        int64_t now[2] = {};
        for ( int i = 0; i < _n; ++i )
            now[_f[i].side] += _f[i].origin < 0 ? _f[i].hits() : 0;
        int lost[2];
        for ( int s = 0; s < 2; ++s )
            lost[s] = now[s] >= _hits[s] ? 0 : static_cast<int>( ( now[s] - _hits[s] ) * 10 / _hits[s] );
        for ( int s = 0; s < 2; ++s ) {
            const int change = std::min( 0, lost[s] - lost[1 - s] ), by = change - _change[s];
            _change[s] = change;
            for ( int i = 0; i < _n && by; ++i )
                if ( _f[i].side == s && !_f[i].is( UNDEAD ) && !_f[i].is( MACHINE ) )
                    _f[i].morale = static_cast<int16_t>( _f[i].morale + by );
        }
    }
    bool Battle::prepared()
    {
        Fighter & f = _f[_acting];
        f.defends = false;
        if ( f.is( MENDS ) && !f.mended && f.hurt ) {
            f.mended = true;
            const int32_t n = std::min<int32_t>( f.hurt, 50 );
            f.hurt -= n;
            Act & a = tell( Act::MENDED, _acting );
            a.n = n;
            a.left = f.many;
            a.word = "regenerate_ability";
        }
        if ( f.ill[RENEWED] && !f.mended && f.hurt ) {
            f.mended = true;
            mend( _acting, f.power[RENEWED], false, "regeneration" );
        }
        if ( f.poison && !f.sick ) {
            f.sick = true;
            hurt( _acting, _acting, f.poison, false, false, "poison" );
            if ( !f.alive() )
                return false;
        }
        static const struct
        {
            Ill ill;
            const char * word;
        } STOPS_[] = { { BLIND, "blind" }, { STUNNED, "stun" }, { FROZEN, "frozen" }, { SCARED, "terror" }, { CONFUSED, "confusion" }, { SWARMED, "summon stinkbug" } };
        for ( const auto & s : STOPS_ )
            if ( f.ill[s.ill] ) {
                tell( Act::TELLS, _acting ).word = s.word;
                f.moved = true;
                passes( f );
                return false;
            }
        return true;
    }
    void Battle::next()
    {
        spirits();
        led();
        for ( ;; ) {
            bool lives[2] = {};
            for ( int i = 0; i < _n; ++i )
                if ( _f[i].alive() && _f[i].origin < 0 ) /* who was called goes when the others fell */
                    lives[_f[i].side] = true;
            if ( !lives[0] || !lives[1] || _turn > 400 ) {
                _over = lives[0] && !lives[1] ? FIRST_WON : lives[1] ? SECOND_WON : NOBODY_LEFT;
                _acting = -1;
                return;
            }
            int is = -1;
            for ( int i = 0; i < _n; ++i )
                if ( _f[i].alive() && !_f[i].moved && ( is < 0 || before( _f[i], _f[is] ) ) )
                    is = i;
            if ( is < 0 ) {
                newTurn();
                continue;
            }
            _acting = is;
            if ( !prepared() )
                continue;
            _last = commander( is );
            _far = 0;
            ways();
            return;
        }
    }

    /* ---- the computer: what the harm is worth, less what comes back, by the turns it takes ---- */
    double Battle::value( const int whom, const int32_t damage ) const
    {
        const Fighter & f = _f[whom];
        const int32_t is = std::min( damage, f.hits() );
        const bool light = f.hero() && _acting >= 0 && dull >> commander( _acting ) & 1;
        return static_cast<double>( is ) / f.health * f.worth * ( is == f.hits() ? 1.2 : 1 ) * ( light ? 0.5 : 1 );
    }
    void Battle::think()
    {
        const int who = _acting;
        if ( who < 0 )
            return;
        Fighter & f = _f[who];
        const int move = std::max( 1, moveOf( f ) );
        const auto mean = [&]( const int a, const int b, const bool shot ) { return harm( ( _f[a].least + _f[a].most ) * _f[a].many / 2, _f[a], _f[b], shot, 0 ); };
        if ( rages( who ) ) { /* whoever is the nearest */
            int best = AFAR, whom = -1, r = 0, c = 0;
            for ( int i = 0; i < _n; ++i )
                if ( int y, x, is; i != who && _f[i].alive() && angle( i, -1, y, x, is ) && costTo( y, x ) < best ) {
                    best = costTo( y, x );
                    whom = i;
                    r = y;
                    c = x;
                }
            if ( whom >= 0 && strike( whom, r, c ) )
                return;
        }
        double best = 0;
        int how = 0, whom = -1, row = 0, column = 0;
        const bool heeds = !( dull >> commander( who ) & 1 );
        const bool shoots = canShoot( who ), stays = keeps( who );
        bool shy = false; /* a hero whom the enemy would kill in two turns, and an army to do the fighting: it keeps out of it (a priest of level 1 went before 500 squires and fell) */
        if ( heeds && f.hero() ) {
            int64_t theirs = 0;
            bool army = false;
            for ( int i = 0; i < _n; ++i )
                if ( _f[i].alive() && i != who ) {
                    if ( commander( i ) != commander( who ) )
                        theirs += mean( i, who, _f[i].is( SHOOTS ) && _f[i].shots > 0 );
                    else
                        army = army || !_f[i].hero();
                }
            shy = army && theirs * 2 >= f.hits();
        }
        _within = stays;
        for ( int i = 0; i < _n; ++i ) {
            if ( !_f[i].alive() || i == who || commander( i ) == commander( who ) )
                continue;
            const Fighter & t = _f[i];
            if ( shoots ) {
                const bool all = f.is( AREA ) || f.is( GREAT_AREA );
                int hidden = 0;
                const bool sees = !all || aimed( who, middle( t.row, t.foot ), middle( t.column, t.foot ), -1, hidden );
                const int by = !sees ? 0 : all ? farther( f, away( f, t ), hidden ) : harms( who, i );
                if ( by ) {
                    double v = 0;
                    if ( all ) { /* friends, too */
                        for ( int j = 0; j < _n; ++j )
                            if ( _f[j].alive() ) {
                                Fighter at_ = t;
                                at_.foot = 0;
                                at_.row = static_cast<int16_t>( t.row + t.foot / 2 );
                                at_.column = static_cast<int16_t>( t.column + t.foot / 2 );
                                if ( away( at_, _f[j] ) < ( f.is( GREAT_AREA ) ? 8 : 5 ) )
                                    v += value( j, mean( who, j, true ) / by ) * ( commander( j ) == commander( who ) ? -1.2 : 1 );
                            }
                    }
                    else {
                        v = value( i, mean( who, i, true ) * std::min<int>( 1 + f.is( TWO_SHOTS ), f.shots ) / by );
                        if ( heeds && answers( i, who, true ) )
                            v -= value( who, mean( i, who, true ) / std::max( 1, harms( i, who ) ) ) * 0.7;
                    }
                    if ( v > best || !how ) {
                        best = v;
                        how = 1;
                        whom = i;
                    }
                }
            }
            int r = 0, c = 0, is;
            if ( angle( i, -1, r, c, is ) ) {
                Fighter there_ = f; /* a wall may be between them */
                there_.row = static_cast<int16_t>( r );
                there_.column = static_cast<int16_t>( c );
                double v = value( i, harm( ( f.least + f.most ) * f.many / 2, there_, t, false, 0 ) * ( 1 + f.is( TWO_BLOWS ) ) );
                if ( heeds && answers( i, who, false ) )
                    v -= value( who, mean( i, who, false ) ) * ( f.is( STRIKES_FIRST ) ? 0.4 : 0.7 );
                if ( t.is( SHOOTS ) && t.shots > 0 && !near( i ) ) /* it will not shoot any more */
                    v += value( who, mean( i, who, true ) ) * 0.5;
                if ( shy && v < 0 ) /* the answer costs more than the blow is worth */
                    continue;
                v = std::max( v, 0.001 );
                if ( shoots )
                    v *= 0.5;
                if ( v > best || !how ) {
                    best = v;
                    how = 2;
                    whom = i;
                    row = r;
                    column = c;
                }
            }
        }
        _within = false;
        if ( how == 1 && best < 0 )
            how = 0;
        if ( int r, c; how != 1 && !f.is( FLIES ) && !f.is( JUMPS ) && besets( r, c ) ) { /* what the wall is worth to the others */
            static const double WORTH[4] = { 0, 0.2, 0.33, 0.5 };
            double all = 0;
            for ( int i = 0; i < _n; ++i )
                if ( _f[i].alive() && commander( i ) != commander( who ) && guards( _f[i] ) )
                    all += value( i, _f[i].hits() );
            const double v = all * WORTH[_level] * std::min<int32_t>( ( f.least + f.most ) * f.many / 2, std::min<int32_t>( 50, _gate.left ) ) / _gate.left;
            if ( !how || v > best ) {
                best = v;
                how = 3;
                row = r;
                column = c;
            }
        }
        if ( magic( how ? best : 0 ) )
            return;
        if ( how == 1 && shoot( whom ) )
            return;
        if ( how == 2 && strike( whom, row, column ) )
            return;
        if ( how == 3 && breach( row, column ) )
            return;
        if ( stays && manTheWall() )
            return;
        if ( shy ) {
            if ( f.waits )
                defend();
            else
                wait();
            return;
        }
        /* nearer: to the enemy that is worth the most for the way */
        int aim = -1, turns = 1;
        best = 0;
        for ( int i = 0; i < _n; ++i ) {
            const Fighter & t = _f[i];
            if ( !t.alive() || i == who || commander( i ) == commander( who ) || ( stays && !guards( t ) ) )
                continue;
            int cost = AFAR, at_ = -1;
            for ( int r = t.row - f.foot - 3; r <= t.row + t.foot + 3; ++r )
                for ( int c = t.column - f.foot - 3; c <= t.column + t.foot + 3; ++c )
                    if ( const int k = costTo( r, c ); k < cost && !inTheWay( f.foot, r, c, _sum ) ) {
                        cost = k;
                        at_ = r * SIZE + c;
                    }
            if ( at_ < 0 )
                continue;
            const int n = ( cost + move - 1 ) / move;
            const double v = value( i, mean( who, i, false ) ) / std::max( 1, n );
            if ( aim < 0 || v > best ) {
                best = v;
                aim = at_;
                turns = n;
            }
        }
        /* who is slow goes on; who would only come into the enemy's reach may wait for it */
        while ( aim >= 0 && ( _node[aim].cost > move || inTheWay( f.foot, aim / SIZE, aim % SIZE, _sum ) ) && _node[aim].cost )
            aim = _node[aim].from;
        (void)turns;
        if ( aim < 0 && advance() )
            return;
        if ( aim >= 0 && _node[aim].cost && walk( aim / SIZE, aim % SIZE ) )
            return;
        if ( f.waits )
            defend();
        else
            wait();
    }

    const char * Battle::wrong() const
    {
        int64_t cells = 0, want = 0;
        for ( int i = 0; i < SIZE * SIZE; ++i ) {
            if ( _who[i] == 255 )
                continue;
            ++cells;
            if ( _who[i] >= _n || !_f[_who[i]].alive() )
                return "the dead stand";
            if ( bars( _cell[i], true ) )
                return "somebody stands where nobody can";
        }
        for ( int i = 0; i < _n; ++i ) {
            const Fighter & f = _f[i];
            if ( !f.alive() ) {
                if ( f.many < 0 )
                    return "fewer than nobody";
                continue;
            }
            if ( f.tower >= 0 && towerAt( f.foot, f.row, f.column ) != f.tower )
                return "it is not on its tower";
            const int size = f.width(), row = f.tower < 0 ? f.row : _tower[f.tower].row, column = f.tower < 0 ? f.column : _tower[f.tower].column;
            for ( int r = 0; r < size; ++r )
                for ( int c = 0; c < size; ++c )
                    if ( covers( size, r, c ) ) {
                        ++want;
                        if ( at( row + r, column + c ) != i )
                            return "two in one place";
                    }
            if ( f.hurt < 0 || f.hurt >= f.health )
                return "wounds";
            if ( f.shots < 0 )
                return "shots";
            if ( f.many > f.first || f.fallen() < 0 )
                return "more than at first";
            if ( f.points < 0 )
                return "spell points";
            if ( const int most = f.flesh * 9 / 4 + 50; f.health < f.flesh || f.health > most )
                return "health";
            if ( f.ill[BOUND] && ( f.bound < 0 || !_f[f.bound].alive() ) )
                return "held by nobody";
        }
        if ( cells != want )
            return "the field has others than there are";
        if ( ( _acting < 0 ) != ( _over != GOES_ON ) )
            return "nobody acts";
        if ( _acts == ACTS )
            return "too much happened at once";
        return nullptr;
    }
}
