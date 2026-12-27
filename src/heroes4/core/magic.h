/*
 * pico-heroes - see h4.h: the spells (magic.cpp). Their names, costs and numbers are read from the player's own archives (table.spells), here is
 * only which of them does what.
 *
 * The rules were learned from the reconstructed source of homm4-decomp and the game's own texts; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4
{
    /* what lies on somebody in a battle; from CURSED to the spells: see STATES in casting.cpp */
    enum Ill : uint8_t
    {
        AGED, CURSED, WEAK, POISONED, FROZEN, STUNNED, BLIND, BOUND, SCARED, CHARMED, /* some creatures do these with a blow */
        BLESSED, LUSTY, FLAMING, HASTED, SLAYING, CONFUSED, FIRST, UNLUCKY, SHACKLED, MIRRORED, QUICK, RAYED, SLOWED, SAD, DREADED, LEECHED, THIRSTY, ARMOURED, SHIELDED, DEFENDER, RETRIBUTES,
        PROTECTED, LIFE_SAFE, ORDER_SAFE, DEATH_SAFE, CHAOS_SAFE, NATURE_SAFE, PEACEFUL, GLAD, PRAYED, UNHOLY, GUARDED, HALLOWED, GIANT, STONY, SURE_FOOTED, LUCKY, SWARMED, CLOSED, DRAGON,
        BLURRED, PRECISE, COWARD, WINGED, DRAINED, FORGETS, BERSERK, PAINFUL, RENEWED, FLARING, HARDENED,
        ILLS
    };
    static_assert( ILLS <= 64 );

    /* the marks of the table's columns, in their order */
    enum Mark : uint8_t
    {
        ADVENTURE, BLESSING, COMBAT, CURSING, DAMAGE, SUMMONING, BODIES, ELEMENTALS, ENEMIES, FRIENDS, MECHANICAL, UNDEAD_TOO, ONE_TARGET, STAYS_ON, COLD_ONE, FEAR_ONE, FIRE_ONE, HEALING, IN_SIGHT, OF_MIND,
        RESISTED, RESISTED_BY_FOE, TEACHABLE, WANTED, TO_ALL
    };
    enum Does : uint8_t
    {
        NOTHING_YET, PUTS, HARMS, BURSTS, ENCIRCLES, CHAINS, SPARKS, DRAINS, KILLS, BANISHES, HEALS, INTERVENES, REVIVES, SUMMONS, COPIES, RAISES, SACRIFICES, ENDS, STEALS, SHOVES, TELEPORTS, SICKENS, FORBIDS /* the dead stay dead */, FILLS_UP, HALLOWS, TONIC
    };
    enum Tonic : uint8_t { HARDY, ICY, FIREPROOF, VENOMOUS, WARDED, SMOKED, GROUNDED, CHOKED }; /* bits of Fighter::tonic, till the battle ends */

    struct Spell
    {
        char word[32], name[32];
        uint32_t icon; /* the hash of its word as the table has it */
        uint32_t marks;
        int16_t base, more;
        uint8_t per, level, cost, school; /* TOWNS: of none */
        Does does;
        Ill ill;         /* PUTS: which; ENDS: see casting.cpp */
        uint8_t turns;   /* 255: till the end */
        uint8_t reach;   /* cells, of what bursts */
        int16_t summons; /* a creature, -1 */
        const char * missile; /* what flies to the target, nullptr */
        bool is( const Mark m ) const
        {
            return marks >> m & 1;
        }
        int power( const int level_, const int percent ) const /* of a hero; a creature has the level 0 */
        {
            return ( level_ * more + base * per ) * percent / ( per * 100 );
        }
        bool bursts() const
        {
            return does == BURSTS || ( does == TONIC && reach );
        }
        bool aims() const /* a target is to be chosen for it */
        {
            return is( ONE_TARGET ) || bursts() || does == SPARKS || does == RAISES || does == SACRIFICES;
        }
    };
    constexpr int SPELL_ROOM = 208; /* as World::SPELL_BYTES has room for */

    int spellOf( const World & w, const char * word ); /* -1 */
}
