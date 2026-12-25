/*
 * pico-heroes3 - whether the computer casts a spell in a battle, which one and where. The way of it is VCMI's BattleAI's
 * (GPL-2.0-or-later) in small: each spell is tried on a copy of the battle, that is fought on for a while, and what is left
 * of both sides is compared with the same battle without it.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstddef>
#include <cstring>

#include "fight.h"

namespace h3
{
    namespace
    {
        constexpr int IDEAS = 10;      /* that are fought on with, at most */
        constexpr int ACTS = 90;       /* of one of them */
        constexpr double WORTH = 5;    /* a spell point, in the creatures' value */
        struct Idea
        {
            Cast cast;
            double much; /* at a glance */
        };
        struct
        {
            bool on;
            bool seen;    /* thoroughly: the person looks on; else quickly */
            int id, hex;  /* the glance is here; id SPELLS: it is done */
            Idea idea[IDEAS + 1];
            int ideas, at; /* at: which one is tried, -1: none of them */
            bool begun;
            int acts, me;
            double now, before, best;
            Cast chosen;
        } wit;
        Fight trial H3_COLD;

        /* the same battle, but for what is told of it; its dice fall otherwise: nobody knows the future */
        void copy( const Fight & f )
        {
            memcpy( static_cast<void *>( &trial ), &f, offsetof( Fight, tell ) );
            trial.tells = 0;
            trial.seed = f.seed * 69069 + 12345;
        }
        double alive( const Fight & f, const int i )
        {
            const Fighter & k = f.f[i];
            if ( !k.many || f.machine( i ) || k.stays )
                return 0;
            const double life = k.many - 1 + double( k.hp ) / f.full( i ), risen = std::min<double>( k.risen, life );
            return worldCreature( k.who ).value * ( k.guest ? 0.3 * life : life - 0.5 * risen );
        }
        /* what one side has more than the other */
        double sum( const Fight & f, const int me )
        {
            double s = 0;
            for ( int i = 0; i < f.count; ++i )
                s += f.f[i].side == me ? alive( f, i ) : -alive( f, i );
            return s;
        }
        /* what a spell that lasts may be worth on this one, as a part of it */
        double likes( const Fight & f, const int id, const int j )
        {
            const uint32_t does = f.nature( j ).does;
            const bool shoots = does & SHOOTS && f.f[j].shots;
            if ( f.under( j, id ) )
                return 0;
            int archers = 0;
            for ( int i = 0; i < f.count; ++i )
                archers += f.f[i].many && f.team( i ) != f.team( j ) && f.nature( i ).does & SHOOTS && f.f[i].shots;
            switch ( id ) {
            case BLIND:
            case HYPNOTIZE:
                return 0.6;
            case BERSERK:
                return 0.5;
            case FORGETFULNESS:
                return shoots ? 0.5 : 0;
            case PRECISION:
                return shoots ? 0.3 : 0;
            case BLOODLUST:
            case FRENZY:
                return shoots ? 0 : 0.2;
            case AIR_SHIELD:
                return archers ? 0.2 : 0;
            case SLOW:
                return shoots ? 0.05 : 0.35;
            case HASTE:
                return shoots ? 0.05 : 0.3;
            case PRAYER:
                return 0.35;
            case BLESS:
            case CURSE:
                return 0.2 + 0.05 * std::min( 4.0, double( worldCreature( f.f[j].who ).high ) / std::max<int>( worldCreature( f.f[j].who ).low, 1 ) - 1 );
            case SHIELD:
            case STONE_SKIN:
            case WEAKNESS:
            case DISRUPTING_RAY:
            case COUNTERSTRIKE:
                return 0.15;
            case FROM_AIR:
            case FROM_FIRE:
            case FROM_WATER:
            case FROM_EARTH:
            case MAGIC_MIRROR:
            case ANTI_MAGIC:
                return f.side[!f.team( j )].book && f.side[!f.team( j )].mana > 10 ? 0.06 : 0;
            default:
                return 0.1;
            }
        }
        /* a spell cast there, at a glance: what it does at once, and what may come of it */
        double glance( const Fight & f, const Cast & c, const int kind )
        {
            const int me = wit.me;
            double more = 0;
            if ( kind == WANTS_NOTHING || c.id == BERSERK ) {
                uint8_t all[32];
                const int n = c.id == BERSERK ? f.area( c.id, f.grade( me, c.id ), c.hex, all ) : 0;
                for ( int j = 0; j < f.count && spellLasts( c.id ); ++j )
                    if ( f.f[j].many && ( c.id == BERSERK ? std::find( all, all + n, f.f[j].at ) != all + n : ( f.team( j ) == me ) == ( spellMood( c.id ) > 0 ) ) )
                        more += likes( f, c.id, j ) * alive( f, j ) * ( c.id == BERSERK && f.team( j ) == me ? -1 : 1 );
            }
            else if ( const int j = c.hex < HEXES ? f.at( c.hex ) : -1; j >= 0 && spellLasts( c.id ) )
                more = likes( f, c.id, j ) * alive( f, j );
            else if ( j >= 0 && ( c.id == CURE || c.id == DISPEL ) ) {
                for ( int k = 0; k < CHARMS; ++k )
                    more += f.f[j].turns[k] ? 0.2 * -spellMood( SHIELD + k ) * alive( f, j ) : 0;
                if ( f.team( j ) != me )
                    more = -more;
            }
            if ( c.id == EARTHQUAKE )
                more = 300;
            copy( f );
            if ( !trial.castSpell( c.id, c.hex, c.to ) )
                return -1;
            return more + sum( trial, me ) - wit.now;
        }
        bool left( const int id ) /* not thought of: see docs/plan.md */
        {
            return id == QUICKSAND || id == LAND_MINE || id == FORCE_FIELD || id == FIRE_WALL || id == TELEPORT || id == REMOVE_OBSTACLE || id == SACRIFICE;
        }
        void keep( const Cast & c, const double much )
        {
            if ( much <= 0 )
                return;
            /* the best place for each spell */
            for ( int i = 0; i < wit.ideas; ++i )
                if ( wit.idea[i].cast.id == c.id ) {
                    if ( wit.idea[i].much >= much )
                        return;
                    std::copy( wit.idea + i + 1, wit.idea + wit.ideas, wit.idea + i );
                    --wit.ideas;
                    break;
                }
            const int most = wit.seen ? IDEAS : 3;
            int i = wit.ideas;
            for ( ; i && wit.idea[i - 1].much < much; --i )
                wit.idea[i] = wit.idea[i - 1];
            wit.idea[i] = { c, much };
            wit.ideas = std::min( wit.ideas + 1, most );
        }
        /* is there somebody, or something, near this hex */
        bool matters( const Fight & f, const int id, const int hex )
        {
            if ( f.at( hex ) >= 0 || ( spellMood( id ) > 0 && f.lying( hex, wit.me ) >= 0 ) )
                return true;
            if ( !wit.seen || f.wants( id ) != WANTS_HEX )
                return false;
            for ( int d = 0; d < 6; ++d )
                if ( const int n = hexNear( hex, d ); n >= 0 && f.at( n ) >= 0 )
                    return true;
            return false;
        }
    }

    void ponderBegin( const Fight & f, const bool seen )
    {
        memset( &wit, 0, sizeof wit );
        wit.on = f.now >= 0;
        wit.seen = seen;
        wit.id = QUICKSAND;
        wit.at = -1;
        if ( !wit.on )
            return;
        wit.me = f.team( f.now );
        wit.now = sum( f, wit.me );
    }

    bool ponder( const Fight & f, const uint64_t until, Cast & to )
    {
        to = { 0, NO_HEX, NO_HEX };
        if ( !wit.on )
            return true;
        for ( ; wit.id < SPELLS; ++wit.id, wit.hex = 0 ) {
            const int id = wit.id;
            if ( left( id ) || f.cannot( id ) )
                continue;
            const Wants kind = f.wants( id );
            if ( kind == WANTS_NOTHING ) {
                const Cast c = { static_cast<uint8_t>( id ), NO_HEX, NO_HEX };
                keep( c, glance( f, c, kind ) );
                if ( nowUs() >= until ) {
                    ++wit.id;
                    return false;
                }
                continue;
            }
            for ( ; wit.hex < HEXES; ++wit.hex ) {
                if ( !hexField( wit.hex ) || !matters( f, id, wit.hex ) || !f.aims( id, wit.hex ) )
                    continue;
                const Cast c = { static_cast<uint8_t>( id ), static_cast<uint8_t>( wit.hex ), NO_HEX };
                keep( c, glance( f, c, kind ) );
                if ( nowUs() >= until ) {
                    ++wit.hex;
                    return false;
                }
            }
        }
        /* the battle goes on: without a spell, then with each of them */
        for ( ; wit.at < wit.ideas && wit.ideas; ++wit.at, wit.begun = false ) {
            const Cast c = wit.at < 0 ? Cast{ 0, NO_HEX, NO_HEX } : wit.idea[wit.at].cast;
            if ( !wit.begun ) {
                copy( f );
                if ( c.id && !trial.castSpell( c.id, c.hex, c.to ) )
                    continue;
                wit.begun = true;
                wit.acts = 0;
            }
            while ( trial.winner < 0 && trial.round <= f.round + wit.seen && wit.acts < ACTS ) {
                trial.tells = 0;
                if ( !trial.act( trial.think() ) )
                    break;
                ++wit.acts;
                if ( nowUs() >= until )
                    return false;
            }
            const double v = sum( trial, wit.me );
            if ( wit.at < 0 )
                wit.before = v;
            else if ( const double gain = v - wit.before - WORTH * f.price( wit.me, c.id ); gain > wit.best ) {
                wit.best = gain;
                wit.chosen = c;
            }
        }
        wit.on = false;
        if ( wit.chosen.id )
            to = wit.chosen;
        return true;
    }

    /* shall he leave: as VCMI's Nullkiller, when the battle is lost and not much is */
    bool hopeless( const Fight & f, const int me )
    {
        double have[2] = {};
        for ( int i = 0; i < f.count; ++i )
            have[f.f[i].side] += alive( f, i );
        for ( int s = 0; s < 2; ++s )
            have[s] *= ( 1 + 0.05 * f.side[s].attack ) * ( 1 + 0.05 * f.side[s].defense );
        return f.side[me].hero && f.canFlee( me ) && have[me] < 10000 && have[me] < 0.3 * have[!me];
    }

    bool fightOut( Fight & f, Haste & h, const uint64_t until, const int stays )
    {
        while ( f.winner < 0 && h.blows < 3000 ) {
            f.tells = 0;
            const int now = f.now, by = f.aiming() || now < 0 ? -1 : f.team( now );
            if ( by >= 0 && !f.arranging && h.thought[by] != f.round && f.side[by].hero && f.led( now ) ) { /* once a round */
                if ( !h.ponders && by != stays && hopeless( f, by ) ) {
                    f.flee( by );
                    break;
                }
                if ( !h.ponders )
                    ponderBegin( f, false );
                Cast c = {};
                h.ponders = f.side[by].book && !f.cast[by] && !ponder( f, until, c );
                if ( h.ponders )
                    return false;
                h.thought[by] = f.round;
                if ( c.id )
                    f.castSpell( c.id, c.hex, c.to );
                ++h.blows;
                continue;
            }
            f.act( f.think() );
            if ( !( ++h.blows & 7 ) && nowUs() >= until )
                return f.winner >= 0;
        }
        return true;
    }

    int eagleEye( const Fight & f, const int me, const Hero & h, uint8_t * to )
    {
        static const uint8_t chance[4] = { 0, 40, 50, 60 };
        const int skill = f.side[me].can[EAGLE_EYE], most = f.side[me].more( EAGLE_EYE, chance[skill] );
        uint32_t dice = f.seed | 1;
        int n = 0;
        for ( int id = QUICKSAND; id < SPELLS && skill && h.book; ++id ) {
            dice = dice * 69069 + 12345;
            if ( f.side[!me].used[id / 8] >> id % 8 & 1 && worldSpell( id ).level <= skill + 1 && !( h.spells[id / 8] >> id % 8 & 1 ) && static_cast<int>( ( dice >> 8 ) % 100 ) < most )
                to[n++] = static_cast<uint8_t>( id );
        }
        return n;
    }
}
