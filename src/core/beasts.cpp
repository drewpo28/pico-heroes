/*
 * pico-heroes3 - what creatures do in a battle beside their blows: how they poison, bind and turn to stone those whom they
 * strike, the spells of their own, fear, and the phoenix that rises again. The numbers and the rules are VCMI's
 * (GPL-2.0-or-later, config/creatures and lib/battle), where the original's texts do not say them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>

#include "fight.h"

namespace h3
{
    namespace
    {
        enum Beast : uint8_t
        {
            ARCHANGEL = 13,
            MASTER_GENIE = 37,
            DEMON = 48,
            PIT_LORD = 51,
            WRAITH = 61,
            OGRE_MAGE = 91,
            ICE = 123,
            MAGMA = 125,
            STORM = 127,
            ENERGY = 129,
            PHOENIX = 131,
            AZURE = 132,
            FAERIE_DRAGON = 134,
            RUST_DRAGON = 135,
            ENCHANTER = 136
        };
        constexpr int LASTS_FOR = 3; /* rounds */

        struct After
        {
            uint8_t who, id, chance, grade;
            bool close; /* not by its shots */
        };
        constexpr After AFTER[] = { { 22, BIND, 100, 0, false },          { 23, BIND, 100, 0, false },
                                    { 24, BLIND, 20, 3, false },          { 25, BLIND, 20, 3, false },
                                    { 59, DISEASE, 20, 0, false },        { 66, CURSE, 20, 0, false },
                                    { 67, CURSE, 20, 0, false },          { 69, AGE, 20, 0, false },
                                    { 76, STONE_GAZE, 20, 0, true },      { 77, STONE_GAZE, 20, 0, true },
                                    { 81, PARALYZE, 20, 0, false },       { 93, THUNDERBOLT, 20, 0, false },
                                    { 104, DISPEL_HELPFUL, 100, 0, false }, { 105, DISPEL_HELPFUL, 100, 0, false },
                                    { 105, WEAKNESS, 100, 0, false },     { 106, STONE_GAZE, 20, 0, false },
                                    { 107, STONE_GAZE, 20, 0, false },    { 109, POISON, 30, 0, false },
                                    { 135, ACID_BREATH, 100, 0, false },  { 141, CURSE, 50, 0, false } };

        struct Weight
        {
            uint8_t id, chance;
        };
        constexpr Weight FAERIE[] = { { MAGIC_ARROW, 22 }, { ICE_BOLT, 22 }, { LIGHTNING, 22 }, { CHAIN, 5 }, { FROST_RING, 10 }, { FIREBALL, 21 }, { INFERNO, 5 }, { METEORS, 5 } };
    }

    uint8_t beastCasts( const int who )
    {
        switch ( who ) {
        case ARCHANGEL:
        case PIT_LORD:
        case PHOENIX:
            return 1;
        case MASTER_GENIE:
        case OGRE_MAGE:
        case ICE:
        case MAGMA:
        case STORM:
        case ENERGY:
            return 3;
        case FAERIE_DRAGON:
        case ENCHANTER:
            return 5;
        default:
            return 0;
        }
    }

    /* ---- after a blow ---- */

    bool Fight::suits( const int id, const int g, const int j ) const
    {
        if ( id < SPELLS )
            return takes( id, g, j );
        if ( machine( j ) )
            return false;
        if ( id == BIND || id == ACID_BREATH )
            return true;
        if ( id == DISPEL_HELPFUL ) {
            for ( int k = 0; k < CHARMS; ++k )
                if ( f[j].turns[k] && spellMood( SHIELD + k ) > 0 )
                    return true;
            return false;
        }
        if ( ( id == POISON || id == DISEASE || id == AGE ) && nature( j ).does & ( UNDEAD | LIFELESS ) )
            return false;
        const bool bare = side[0].bare || side[1].bare;
        const int above = std::max<int>( { bare ? 0 : nature( j ).above, side[f[j].side].ward, under( j, ANTI_MAGIC ) ? effect( j, ANTI_MAGIC ) - 1 : 0 } );
        return worldSpell( id ).level > above || !above;
    }

    void Fight::afflict( const int i, const int j, const int id, const int g )
    {
        if ( !suits( id, g, j ) )
            return;
        Fighter & t = f[j];
        add( TOLD_KNACK, i, j, f[i].at, t.at, id );
        if ( id == ACID_BREATH ) { /* the scales are gone for good, whatever it is made of */
            t.rays = static_cast<int16_t>( t.rays + 3 );
            add( TOLD_CHARM, -1, j, 0, 0, id );
            return;
        }
        if ( id != BIND && id != DISPEL_HELPFUL && resists( j ) )
            return;
        if ( id < SPELLS ) {
            charm( j, id, LASTS_FOR, g );
            return;
        }
        if ( id == THUNDERBOLT ) {
            damage( i, j, 10 * f[i].many );
            return;
        }
        if ( id == DISPEL_HELPFUL )
            wither( j, 1 );
        else {
            t.ill[id - STONE_GAZE] = id == BIND ? 255 : LASTS_FOR;
            if ( id == BIND )
                t.holder = static_cast<uint8_t>( i );
            if ( id == POISON )
                t.venom = std::max<uint8_t>( t.venom, 10 );
            t.hp = static_cast<int16_t>( std::min<int>( t.hp, full( j ) ) );
        }
        add( TOLD_CHARM, -1, j, 0, 0, id );
    }

    void Fight::afterwards( const int i, const int j, const bool shot )
    {
        for ( const After & a : AFTER )
            if ( a.who == f[i].who && !( a.close && shot ) && f[i].many && f[j].many && roll( 100 ) < a.chance )
                afflict( i, j, a.id, a.grade );
        if ( f[i].who == RUST_DRAGON && f[i].many && f[j].many && !machine( j ) && roll( 100 ) < 30 )
            damage( i, j, 25 * f[i].many );
    }

    bool Fight::held( const int i ) const
    {
        return ill( i, BIND ) && f[f[i].holder].many && beside( *this, i, f[i].at, f[i].holder );
    }

    void Fight::reborn( const int j )
    {
        Fighter & t = f[j];
        if ( t.who != PHOENIX || !t.casts || t.stays )
            return;
        int n = t.was / 5;
        for ( int k = t.was % 5; k; --k )
            n += roll( 100 ) < 20;
        if ( !n )
            return;
        --t.casts;
        t.venom = 0;
        t.ill[AGE - STONE_GAZE] = 0;
        raise( j, int64_t( n ) * full( j ), false );
        t.answers = 0;
    }

    /* ---- its turn begins ---- */

    bool Fight::wakes( const int i )
    {
        Fighter & t = f[i];
        if ( ill( i, BIND ) && !held( i ) )
            t.ill[BIND - STONE_GAZE] = 0;
        if ( machine( i ) )
            return true;
        if ( ill( i, POISON ) && t.venom < 30 ) {
            t.venom = static_cast<uint8_t>( t.venom + 10 );
            t.hp = static_cast<int16_t>( std::min<int>( t.hp, full( i ) ) );
            add( TOLD_KNACK, i, i, t.at, t.at, POISON );
            add( TOLD_CHARM, -1, i, 0, 0, POISON );
        }
        if ( FightSide & s = side[!t.side]; t.who == WRAITH && s.hero && s.mana > 0 ) {
            const int much = std::min( s.mana, 2 );
            s.mana -= much;
            add( TOLD_LEECH, i, -1, 0, 0, much, 0 );
        }
        if ( t.who != AZURE && !( nature( i ).does & ( UNDEAD | LIFELESS ) ) )
            for ( int k = 0; k < count; ++k )
                if ( f[k].many && f[k].who == AZURE && f[k].side != t.side ) {
                    if ( roll( 100 ) >= 10 )
                        break;
                    add( TOLD_FEAR, i, -1, 0, 0 );
                    return false;
                }
        if ( t.who == ENCHANTER && t.casts && round >= t.rests && !side[0].noMagic && !side[1].noMagic ) {
            static const uint8_t list[] = { HASTE, SLOW, STONE_SKIN, BLESS, WEAKNESS, AIR_SHIELD };
            uint8_t can[sizeof list];
            int n = 0;
            const auto meant = [&]( const int id, const int j ) {
                return f[j].many && ( team( j ) == team( i ) ) == ( spellMood( id ) > 0 ) && takes( id, 3, j );
            };
            for ( const uint8_t id : list ) {
                bool any = false;
                for ( int j = 0; j < count; ++j )
                    any |= meant( id, j ) && !under( j, id );
                if ( any )
                    can[n++] = id;
            }
            if ( n ) {
                const int id = can[roll( n )];
                --t.casts;
                t.rests = static_cast<uint8_t>( std::min( round + 3, 255 ) );
                add( TOLD_KNACK, i, -1, t.at, NO_HEX, id );
                for ( int j = 0; j < count; ++j )
                    if ( meant( id, j ) && ( spellMood( id ) > 0 || !resists( j ) ) )
                        charm( j, id, LASTS_FOR, 3 );
            }
        }
        return true;
    }

    /* ---- the spells that it is told to cast ---- */

    int Fight::trickSpell( const int i ) const
    {
        switch ( f[i].who ) {
        case ARCHANGEL:
            return RESURRECTION;
        case PIT_LORD:
            return ANIMATE_DEAD;
        case OGRE_MAGE:
            return BLOODLUST;
        case ICE:
            return FROM_WATER;
        case MAGMA:
            return FROM_EARTH;
        case STORM:
            return FROM_AIR;
        case ENERGY:
            return FROM_FIRE;
        default:
            return 0;
        }
    }

    bool Fight::tricks( const int i ) const
    {
        return f[i].casts && ( trickSpell( i ) || f[i].who == MASTER_GENIE || f[i].who == FAERIE_DRAGON ) && !side[0].noMagic && !side[1].noMagic;
    }

    int Fight::demons( const int d ) const
    {
        if ( f[d].many || nature( d ).does & ( UNDEAD | LIFELESS ) )
            return 0;
        const int life = worldCreature( DEMON ).hp;
        return static_cast<int>( std::min( { int64_t( f[d].was ), int64_t( f[d].was ) * full( d ) / life, int64_t( 50 ) * f[now].many / life } ) );
    }

    int Fight::goodFor( const int j, uint8_t * to ) const
    {
        static const uint8_t all[] = { SHIELD, AIR_SHIELD, FIRE_SHIELD, FROM_AIR, FROM_FIRE, FROM_WATER, FROM_EARTH, ANTI_MAGIC, MAGIC_MIRROR, CURE,
                                       BLESS, BLOODLUST, PRECISION, STONE_SKIN, PRAYER, MIRTH, FORTUNE, HASTE, SLAYER, COUNTERSTRIKE };
        bool walkers = false, archers = false, kings = false;
        for ( int k = 0; k < count; ++k )
            if ( f[k].many && team( k ) != team( j ) ) {
                ( canShoot( k ) ? archers : walkers ) = true;
                kings |= nature( k ).king && nature( k ).king <= 3;
            }
        int n = 0;
        for ( const uint8_t id : all ) {
            if ( ( id != CURE && under( j, id ) ) || !takes( id, 2, j ) )
                continue;
            if ( id == SHIELD || id == FIRE_SHIELD ? !walkers : id == AIR_SHIELD ? !archers : id == SLAYER ? !kings : id == CURE ? f[j].hp >= full( j ) : id == BLOODLUST ? canShoot( j )
                 : ( id >= FROM_AIR && id <= ANTI_MAGIC ) || id == MAGIC_MIRROR ? !side[!team( j )].hero : false )
                continue;
            to[n++] = id;
        }
        return n;
    }

    bool Fight::canTrick( const int hex ) const
    {
        if ( now < 0 || arranging || !hexField( hex ) || !tricks( now ) )
            return false;
        const int j = at( hex ), who = f[now].who;
        uint8_t all[20];
        if ( who == ARCHANGEL ) {
            const int d = lying( hex, mine() );
            return d >= 0 && takes( RESURRECTION, 3, d ) && ( f[d].many ? full( d ) - f[d].hp : 0 ) + 100 * f[now].many >= full( d );
        }
        if ( who == PIT_LORD ) {
            const int d = j >= 0 ? -1 : lying( hex, mine() );
            return d >= 0 && count < FIGHTERS && demons( d ) > 0;
        }
        if ( j < 0 )
            return false;
        if ( who == FAERIE_DRAGON ) {
            for ( const Weight & w : FAERIE )
                if ( team( j ) != mine() && takes( w.id, 2, j ) )
                    return true;
            return false;
        }
        if ( team( j ) != mine() )
            return false;
        return who == MASTER_GENIE ? goodFor( j, all ) > 0 : takes( trickSpell( now ), 2, j );
    }

    int Fight::spellBy( const int i, const int id, const int j ) const
    {
        const Spell & s = worldSpell( id );
        return against( id, 5.0 * f[i].many * s.power + s.effect[2], j );
    }

    bool Fight::trick( const int hex )
    {
        const int i = now, who = f[i].who, me = mine();
        int id = trickSpell( i );
        --f[i].casts;
        if ( who == PIT_LORD ) {
            const int d = lying( hex, me ), n = demons( d );
            add( TOLD_CAST, i, -1, NO_HEX, hex, id, me );
            f[d].gone = true;
            add( TOLD_GO, d, -1, 0, 0 );
            if ( const int k = newcomer( DEMON, n, me, f[d].at ); k >= 0 )
                f[k].keeps = true;
            return true;
        }
        const int j = at( hex );
        if ( who == MASTER_GENIE ) {
            uint8_t all[20];
            const int n = goodFor( j, all );
            id = all[roll( n )];
        }
        else if ( who == FAERIE_DRAGON ) {
            int sum = 0;
            for ( const Weight & w : FAERIE )
                sum += takes( w.id, 2, j ) ? w.chance : 0;
            int pick = roll( sum );
            for ( const Weight & w : FAERIE )
                if ( takes( w.id, 2, j ) && ( pick -= w.chance ) < 0 ) {
                    id = w.id;
                    break;
                }
        }
        const Spell & s = worldSpell( id );
        add( TOLD_CAST, i, -1, NO_HEX, hex, id, me );
        cause( { me, who == ARCHANGEL ? 3 : 2, who == MASTER_GENIE ? 5 : who == OGRE_MAGE ? 3 : 6, who == ARCHANGEL ? 100 * f[i].many : s.effect[2],
                 5.0 * f[i].many * s.power + s.effect[2], false },
               id, hex, NO_HEX, false );
        return true;
    }

    /* ---- the computer ---- */

    double Fight::dreams( Order & to ) const
    {
        double most = 0;
        if ( !tricks( now ) )
            return 0;
        const int who = f[now].who;
        for ( int j = 0; j < count; ++j ) {
            if ( j == now || !canTrick( f[j].at ) )
                continue;
            const double value = worldCreature( f[j].who ).value, full = this->full( j );
            double v = 0;
            if ( who == ARCHANGEL && lying( f[j].at, mine() ) == j )
                v = std::min( 100.0 * f[now].many, ( f[j].was - f[j].many ) * full ) / full * value;
            else if ( who == PIT_LORD && lying( f[j].at, mine() ) == j )
                v = demons( j ) * worldCreature( DEMON ).value;
            else if ( !f[j].many )
                continue;
            else if ( who == FAERIE_DRAGON ) {
                double sum = 0;
                for ( const Weight & w : FAERIE )
                    sum += takes( w.id, 2, j ) ? w.chance * std::min<double>( spellBy( now, w.id, j ), ( f[j].many - 1 ) * full + f[j].hp ) : 0;
                v = sum / 112 / full * value;
            }
            else {
                const FightSide & s = side[!mine()];
                const double part = who == MASTER_GENIE ? 0.12 : who == OGRE_MAGE ? canShoot( j ) ? 0 : 0.1 : s.hero && s.book && s.mana > 10 ? 0.05 : 0;
                v = under( j, trickSpell( now ) ? trickSpell( now ) : static_cast<int>( PRAYER ) ) ? 0 : part * value * f[j].many;
            }
            if ( v > most ) {
                most = v;
                to = { DO_TRICK, f[now].at, f[j].at };
            }
        }
        return most;
    }
}
