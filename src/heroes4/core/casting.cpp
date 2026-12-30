/*
 * pico-heroes - see battle.h: the magic of a battle: who may cast what on whom, what comes of it and what lies on somebody afterwards.
 *
 * Not yet: quicksand, and the gate to a town out of a battle. There are no walls to look over either, so a caster sees all.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace h4
{
    namespace
    {
        template <typename... T> constexpr uint64_t of( const T... c )
        {
            return ( ( uint64_t{ 1 } << c ) | ... );
        }
        constexpr uint64_t GOOD = of( BLESSED, LUSTY, FLAMING, HASTED, SLAYING, FIRST, MIRRORED, QUICK, DREADED, THIRSTY, ARMOURED, SHIELDED, DEFENDER, RETRIBUTES, PROTECTED, LIFE_SAFE, ORDER_SAFE, DEATH_SAFE, CHAOS_SAFE,
                                      NATURE_SAFE, GLAD, PRAYED, GUARDED, HALLOWED, GIANT, STONY, SURE_FOOTED, LUCKY, CLOSED, DRAGON, BLURRED, PRECISE, WINGED, PAINFUL, RENEWED, HARDENED );
        constexpr uint64_t BAD = of( AGED, CURSED, WEAK, POISONED, BLIND, SCARED, CHARMED, CONFUSED, UNLUCKY, SHACKLED, RAYED, SLOWED, SAD, LEECHED, PEACEFUL, UNHOLY, SWARMED, COWARD, DRAINED, FORGETS, BERSERK );
        const Ill AGAINST[][2] = { { BLESSED, CURSED }, { HASTED, SLOWED }, { LUCKY, UNLUCKY }, { GLAD, SAD }, { BERSERK, PEACEFUL } };
        /* how much more or less somebody is worth with it, by 100, for the computer */
        const struct
        {
            Ill ill;
            uint8_t is;
        } WORTHS[] = { { BLESSED, 15 }, { CURSED, 15 }, { WEAK, 20 }, { LUSTY, 18 }, { FLAMING, 6 }, { HASTED, 14 }, { SLAYING, 8 }, { CONFUSED, 26 }, { FIRST, 14 }, { UNLUCKY, 14 }, { QUICK, 45 }, { RAYED, 18 }, { SLOWED, 24 },
                       { SAD, 24 }, { DREADED, 18 }, { THIRSTY, 24 }, { ARMOURED, 18 }, { DEFENDER, 10 }, { PEACEFUL, 26 }, { GLAD, 22 }, { PRAYED, 24 }, { UNHOLY, 24 }, { GIANT, 26 }, { STONY, 18 }, { LUCKY, 12 }, { SWARMED, 26 },
                       { DRAGON, 80 }, { BLURRED, 10 }, { PRECISE, 22 }, { COWARD, 20 }, { WINGED, 8 }, { FORGETS, 30 }, { BERSERK, 40 }, { PAINFUL, 25 }, { HARDENED, 18 }, { BLIND, 45 }, { CHARMED, 90 }, { SCARED, 40 },
                       { MIRRORED, 6 }, { DRAINED, 8 }, { SHACKLED, 12 }, { LEECHED, 10 }, { AGED, 30 } };
        float middle( const int at, const int foot )
        {
            return static_cast<float>( at ) + static_cast<float>( foot ) * 0.5f;
        }
        int32_t part( const int64_t n, const int percent ) /* rounded up */
        {
            return static_cast<int32_t>( ( n * percent + 99 ) / 100 );
        }
    }

    /* ---- what lies on somebody ---- */
    int Battle::kindOf( const Ill ill )
    {
        return GOOD >> ill & 1 ? 1 : ( BAD | of( FROZEN, STUNNED, BOUND ) ) >> ill & 1 ? -1 : 0;
    }
    void Battle::renew( Fighter & f )
    {
        const auto gives = [&f]( const Ill ill, const uint64_t can ) { f.can |= f.ill[ill] ? can : 0; };
        f.can = f.own;
        gives( WINGED, of( FLIES ) );
        gives( FIRST, of( STRIKES_FIRST ) );
        gives( THIRSTY, of( DRINKS ) );
        gives( LIFE_SAFE, of( LIFE_WARD ) );
        gives( ORDER_SAFE, of( ORDER_WARD ) );
        gives( DEATH_SAFE, of( DEATH_WARD ) );
        gives( CHAOS_SAFE, of( CHAOS_WARD ) );
        gives( NATURE_SAFE, of( NATURE_WARD ) );
        gives( CLOSED, of( NO_MAGIC ) );
        gives( BERSERK, of( RAGES ) );
        gives( PRECISE, of( FAR_SHOT, OVER_ALL ) );
        const auto drank = [&f]( const Tonic t, const uint64_t can ) { f.can |= f.tonic >> t & 1 ? can : 0; };
        drank( ICY, of( FREEZES ) );
        drank( FIREPROOF, of( NO_FIRE ) );
        drank( VENOMOUS, of( POISONS ) );
        if ( f.tonic >> GROUNDED & 1 )
            f.can &= ~of( FLIES );
        const int is = f.flesh * ( 100 + ( f.ill[GIANT] ? 25 : 0 ) + ( f.ill[DRAGON] ? 100 : 0 ) + ( f.ill[PRAYED] && f.alignment == 0 ? 25 : 0 ) + ( f.tonic >> HARDY & 1 ? 25 : 0 ) ) / 100;
        f.health = static_cast<int16_t>( std::min( is, 30000 ) );
        f.hurt = std::min<int32_t>( f.hurt, f.health - 1 );
        if ( !f.ill[POISONED] )
            f.poison = 0;
    }
    void Battle::take( Fighter & f, const Ill ill )
    {
        if ( ill == BOUND ? f.bound >= 0 : f.ill[ill] != 0 ) {
            f.ill[ill] = 0;
            f.power[ill] = 0;
            renew( f );
        }
    }
    void Battle::ends( Fighter & f, const bool good, const bool bad )
    {
        for ( int i = 0; i < ILLS; ++i )
            if ( ( good && GOOD >> i & 1 ) || ( bad && BAD >> i & 1 ) )
                f.ill[i] = 0, f.power[i] = 0;
        renew( f );
    }
    void Battle::put( const int by, const int whom, const Ill ill, const int turns, const int32_t power )
    {
        Fighter & f = _f[whom];
        for ( const auto & a : AGAINST )
            for ( int k = 0; k < 2; ++k )
                if ( a[k] == ill && f.ill[a[1 - k]] ) { /* one ends the other and leaves nothing */
                    take( f, a[1 - k] );
                    if ( ill != BERSERK && ill != PEACEFUL )
                        return;
                }
        if ( ill == CHARMED && f.ill[CHARMED] )
            return take( f, CHARMED );
        if ( ill == CLOSED )
            ends( f, true, true );
        if ( ill == BLESSED )
            f.ill[CURSED] = 0;
        f.ill[ill] = static_cast<uint8_t>( turns < 255 && whom == _acting ? turns + 1 : turns );
        f.power[ill] = static_cast<int16_t>( std::clamp<int32_t>( power, 0, 30000 ) );
        if ( ill == LEECHED )
            f.leech = static_cast<int8_t>( by );
        renew( f );
    }
    /* a sanctuary is left by who does more than to go or to wait, and rage ends with the first blow */
    void Battle::acts_( Fighter & f )
    {
        if ( f.ill[HALLOWED] )
            take( f, HALLOWED );
    }
    bool Battle::barred( const int who, const int whom ) const
    {
        const Fighter &f = _f[who], &t = _f[whom];
        return f.ill[PEACEFUL] || t.ill[HALLOWED] || ( f.ill[COWARD] && t.hits() > f.hits() );
    }

    /* ---- who may ---- */
    int Battle::costOf( const int who, const int spell ) const
    {
        const Fighter & f = _f[who];
        const Pays with = pays( who, spell );
        if ( with != OWN_POINTS )
            return 0;
        const int most = _world->spell( spell ).cost, basic = f.hero() ? _world->asks( f.what & ~HERO, spell ) : std::max( 1, most - most * f.thrift / 100 );
        int is = basic + ( f.ill[DRAINED] ? basic : 0 ) + ( f.ill[LEECHED] ? basic : 0 );
        for ( int i = 0; i < _n; ++i )
            if ( _f[i].alive() && _f[i].ill[FLARING] ) {
                is -= 2;
                break;
            }
        return std::max( is, 1 );
    }
    bool Battle::pays( const int who, const int spell, const Pays with ) const
    {
        const Fighter & f = _f[who];
        const uint8_t bit = static_cast<uint8_t>( 1 << ( spell & 7 ) );
        return with == A_WAND ? f.wand == spell : ( with == A_BOTTLE ? f.flask : f.learnt )[spell >> 3] & bit;
    }
    int Battle::bottles( const int who, const int spell ) const
    {
        const Fighter & f = _f[who];
        int left = f.hero() ? _world->bottles( f.what & ~HERO, spell ) : 0;
        for ( int i = 0; i < static_cast<int>( _drunk ); ++i )
            left -= _drink[i].hero == ( f.what & ~HERO ) && _drink[i].spell == spell;
        return left;
    }
    Battle::Pays Battle::pays( const int who, const int spell ) const
    {
        const Fighter & f = _f[who];
        const auto has = [spell]( const uint8_t ( &b )[26] ) { return b[spell >> 3] >> ( spell & 7 ) & 1; };
        if ( uses >= 0 && pays( who, spell, static_cast<Pays>( uses ) ) && ( uses != A_WAND || f.charge >= _world->spell( spell ).cost ) )
            return static_cast<Pays>( uses );
        const int cost = _world->spell( spell ).cost;
        if ( f.wand == spell && f.charge >= cost )
            return A_WAND;
        return has( f.flask ) && ( !has( f.learnt ) || f.points < cost ) ? A_BOTTLE : OWN_POINTS;
    }
    int32_t Battle::powerOf( const int who, const int spell ) const
    {
        const Fighter & f = _f[who];
        return f.hero() ? _world->powerOf( f.what & ~HERO, spell ) : powerOf( *_world, { f.what, static_cast<uint16_t>( f.many ) }, spell );
    }
    int32_t Battle::powerOf( const World & w, const Stack & of, const int spell )
    {
        const Spell & s = w.spell( spell );
        if ( of.what == NONE )
            return 0;
        int64_t is = s.base;
        if ( s.is( DAMAGE ) || s.is( SUMMONING ) || s.does == REVIVES )
            is = is * w.creature( of.what ).mind * of.many / 100;
        if ( s.is( SUMMONING ) && s.summons >= 0 )
            is = std::max<int64_t>( 1, is / std::max<int>( w.creature( s.summons ).experience, 1 ) );
        return static_cast<int32_t>( std::min<int64_t>( is, 1000000 ) );
    }
    int Battle::friendly( const int a, const int b ) const
    {
        if ( a == b )
            return 1;
        const int side = commander( a );
        if ( _f[a].ill[BERSERK] || _f[b].ill[BERSERK] )
            return _f[b].side == side ? 0 : -1;
        const bool leads = commander( b ) == side, owns = _f[b].side == side;
        return leads && owns ? 1 : !leads && !owns ? -1 : 0;
    }
    /* what of a spell comes through, by 100 */
    int Battle::guard( const Spell & s, const Fighter & f ) const
    {
        static const Can WARDS[5] = { LIFE_WARD, ORDER_WARD, DEATH_WARD, CHAOS_WARD, NATURE_WARD };
        for ( int i = 0; i < _n; ++i )
            if ( _f[i].bares && _f[i].alive() )
                return 100;
        const int is = f.is( NO_MAGIC ) ? 0 : f.tonic >> WARDED & 1 ? 50 - f.ward / 2 : f.is( MOST_MAGIC ) ? 25 : f.is( HALF_MAGIC ) ? 50 : 100 - f.ward;
        return s.school < 5 && f.is( WARDS[s.school] ) && !( _acting >= 0 && _f[_acting].pierces ) ? ( is + 1 ) / 2 : is;
    }
    int32_t Battle::raised( const int spell, const int whom ) const
    {
        const Fighter & t = _f[whom];
        const Spell & s = _world->spell( spell );
        const int32_t power = powerOf( _acting, spell );
        if ( s.summons < 0 )
            return std::min<int32_t>( ( power + t.flesh - 1 ) / t.flesh, t.fallen() );
        const int health = std::max<int>( _world->creature( s.summons ).health, 1 );
        return std::min( { power, t.fallen(), ( t.fallen() * t.flesh + health - 1 ) / health } );
    }
    bool Battle::suits( const int spell, const int whom ) const
    {
        if ( _acting < 0 || whom < 0 || whom >= _n )
            return false;
        const Spell & s = _world->spell( spell );
        const Fighter &f = _f[_acting], &t = _f[whom];
        const int is = friendly( _acting, whom );
        /* the fallen */
        if ( s.does == RAISES ) {
            if ( _sacred || !t.fallen() || t.is( MACHINE ) || t.is( ELEMENTAL ) || t.is( REBORN ) || ( t.hero() && t.alive() ) || ( t.hero() && s.summons < 0 ) || ( t.is( UNDEAD ) && s.summons >= 0 ) )
                return false;
            return t.origin < 0 && raised( spell, whom ) > 0;
        }
        const auto rises = [&]() { return t.origin < 0 && ( t.fallen() > 0 || t.hurt ) && ( t.alive() || ( t.fallen() > 0 && fits( t.foot, t.row, t.column, -1 ) ) ); };
        if ( s.does == REVIVES )
            return is > 0 && !t.is( MACHINE ) && !t.is( UNDEAD ) && !t.is( ELEMENTAL ) && rises();
        if ( s.does == INTERVENES )
            return is > 0 && ( t.alive() ? t.hurt > 0 : t.hero() && rises() );
        if ( !t.alive() )
            return false;
        const bool self = whom == _acting && ( s.is( BLESSING ) || s.does == SHOVES || s.does == TELEPORTS || s.does == COPIES );
        if ( t.is( NO_MAGIC ) || ( t.ill[HALLOWED] && !self ) )
            return false;
        if ( ( t.is( ELEMENTAL ) && !s.is( ELEMENTALS ) ) || ( t.is( MACHINE ) && !s.is( MECHANICAL ) ) || ( t.is( UNDEAD ) && !s.is( UNDEAD_TOO ) ) )
            return false;
        const bool foes = s.is( ENEMIES ) && !( s.is( BLESSING ) && !s.is( CURSING ) && !s.is( TO_ALL ) );
        if ( ( is > 0 && !s.is( FRIENDS ) ) || ( is < 0 && !foes ) || ( !is && !( foes && s.is( FRIENDS ) ) && s.does != ENDS && s.ill != CHARMED ) )
            return false;
        if ( ( s.is( COLD_ONE ) && t.is( NO_COLD ) ) || ( s.is( FIRE_ONE ) && t.is( NO_FIRE ) ) || ( s.is( FEAR_ONE ) && t.is( DEATH_WARD ) ) )
            return false;
        if ( ( s.is( OF_MIND ) && t.safe & SAFE_MIND && !f.reads ) || ( s.is( FEAR_ONE ) && t.safe & SAFE_FEAR ) || ( s.ill == BLIND && t.safe & SAFE_BLIND ) || ( s.ill == FORGETS && t.safe & SAFE_FORGET ) ||
             ( ( s.does == ENDS || s.does == STEALS ) && t.safe & SAFE_ENDS && s.ill != CURSED ) )
            return false;
        switch ( s.does ) {
        case TONIC:
            if ( !s.aims() && !s.is( TO_ALL ) && whom != _acting )
                return false;
            if ( ( s.turns == CHOKED && !t.living() ) || ( s.turns == GROUNDED && !t.is( FLIES ) ) || ( s.turns == SMOKED && !t.is( SHOOTS ) ) )
                return false;
            return !( t.tonic >> s.turns & 1 );
        case FILLS_UP:
            return whom == _acting;
        case HALLOWS:
            return is > 0 || ( !t.hero() && ( t.alignment == 2 || t.is( UNDEAD ) ) );
        case PUTS:
            if ( !s.is( ONE_TARGET ) && !s.is( TO_ALL ) )
                return whom == _acting; /* a shield for oneself */
            if ( ( s.ill == PRAYED || s.ill == UNHOLY ) && t.alignment != 0 )
                return false;
            if ( ( s.ill == BLESSED && !t.ill[CURSED] ) || s.ill == CURSED )
                if ( t.least == t.most )
                    return false;
            if ( ( s.ill == PRECISE || s.ill == FORGETS ) && ( !t.is( SHOOTS ) || !t.shots ) )
                return false;
            if ( ( s.ill == GLAD || s.ill == SAD ) && ( t.is( UNDEAD ) || t.is( MACHINE ) ) )
                return false;
            if ( ( s.ill == SHACKLED || s.ill == DRAINED || s.ill == LEECHED ) && ( !t.casts() || !t.points ) )
                return false;
            if ( s.ill == WINGED && t.is( FLIES ) )
                return false;
            if ( ( s.ill == BLIND && t.is( SEES_NOT ) ) || ( s.ill == PROTECTED && t.saviour >= 0 ) )
                return false;
            if ( s.ill == FLARING )
                for ( int i = 0; i < _n; ++i )
                    if ( _f[i].alive() && _f[i].ill[FLARING] )
                        return false;
            return s.ill == CHARMED ? !t.hero() || t.ill[CHARMED] : !t.ill[s.ill] || ( t.ill[s.ill] < 255 && s.turns == 255 );
        case HARMS:
            if ( !strcmp( s.word, "holy word" ) || !strcmp( s.word, "divine retribution" ) )
                return !t.hero() && ( t.alignment == 2 || t.is( UNDEAD ) );
            return strcmp( s.word, "armageddon" ) || whom != _acting;
        case DRAINS:
            return whom != _acting && ( t.alignment == 0 || t.alignment == 4 ) && t.living();
        case KILLS:
            return !t.hero() && whom != _acting;
        case BANISHES:
            return t.origin >= 0;
        case HEALS:
            return t.hurt > 0 || ( t.ill[POISONED] && strcmp( s.word, "bind wound" ) );
        case COPIES:
            return !t.hero();
        case SACRIFICES:
            return whom != _acting && t.origin < 0;
        case SICKENS:
            return t.living() && ( s.is( ONE_TARGET ) || t.alignment != 2 ) && t.poison < powerOf( _acting, spell );
        case ENDS:
        case STEALS: {
            uint64_t some = 0;
            for ( int i = 0; i < ILLS; ++i )
                some |= t.ill[i] ? uint64_t{ 1 } << i : 0;
            const uint64_t want = s.does == STEALS || s.ill == BLESSED ? GOOD : s.ill == CURSED ? BAD : GOOD | BAD;
            return ( some & want ) != 0;
        }
        case CHAINS:
        case BURSTS:
        case ENCIRCLES:
        case SHOVES:
        case TELEPORTS:
            return true;
        case SPARKS:
            return whom != _acting;
        default:
            break;
        }
        (void)f;
        return false;
    }
    bool Battle::seconds( const int spell, const int first, const int whom ) const
    {
        const Spell & s = _world->spell( spell );
        if ( _acting < 0 || whom < 0 || whom >= _n || whom == first )
            return false;
        const Fighter & t = _f[whom];
        if ( s.does == SACRIFICES )
            return friendly( _acting, whom ) > 0 && t.origin < 0 && !t.is( MACHINE ) && !t.is( ELEMENTAL ) && ( t.fallen() > 0 || t.hurt ) && ( t.alive() || fits( t.foot, t.row, t.column, first ) );
        return t.alive() && friendly( _acting, whom ) > 0 && !t.ill[PROTECTED] && !t.is( NO_MAGIC );
    }
    bool Battle::places( const int spell, const int whom, const int row, const int column ) const
    {
        const Fighter & t = _f[whom];
        if ( ( row == t.row && column == t.column ) || !fits( t.foot, row, column, whom ) )
            return false;
        const Spell & s = _world->spell( spell );
        const int r = row - t.row, c = column - t.column;
        return s.does == TELEPORTS || r * r + c * c <= s.reach * s.reach;
    }
    bool Battle::in( const int spell, const int row, const int column, const int whom ) const
    {
        const Spell & s = _world->spell( spell );
        if ( !suits( spell, whom ) )
            return false;
        const Fighter & t = _f[whom];
        if ( s.bursts() && row >= _inside && guards( t ) )
            return false;
        const float y = middle( t.row, t.foot ) - static_cast<float>( row ) - 0.5f, x = middle( t.column, t.foot ) - static_cast<float>( column ) - 0.5f, half = static_cast<float>( t.foot ) * 0.5f;
        if ( s.does == SPARKS ) {
            const Fighter & f = _f[_acting];
            const float dy = middle( t.row, t.foot ) - middle( f.row, f.foot ), dx = middle( t.column, t.foot ) - middle( f.column, f.foot );
            const float ay = static_cast<float>( row ) + 0.5f - middle( f.row, f.foot ), ax = static_cast<float>( column ) + 0.5f - middle( f.column, f.foot );
            return away( f, t ) < s.reach && dy * ay + dx * ax > 0;
        }
        if ( s.does == ENCIRCLES ) {
            const int is = at( row, column );
            return is >= 0 && is != whom && away( _f[is], t ) < s.reach;
        }
        return sqrtf( y * y + x * x ) - half < s.reach;
    }

    bool Battle::canCast( const int spell ) const
    {
        if ( _acting < 0 || spell < 0 || spell >= _world->spells() )
            return false;
        const Fighter & f = _f[_acting];
        const Spell & s = _world->spell( spell );
        if ( !( f.book[spell >> 3] >> ( spell & 7 ) & 1 ) || !s.is( COMBAT ) || s.does == NOTHING_YET || f.points < costOf( _acting, spell ) || f.ill[PEACEFUL] || ( pays( _acting, spell ) == OWN_POINTS && !( f.learnt[spell >> 3] >> ( spell & 7 ) & 1 ) ) || rages( _acting ) )
            return false;
        if ( s.does == SUMMONS )
            return s.summons >= 0 && _n < FIGHTERS && _footOf;
        if ( s.does == FORBIDS )
            return !_sacred;
        if ( ( s.does == RAISES || s.does == COPIES ) && ( _n == FIGHTERS || !_footOf ) )
            return false;
        for ( int i = 0; i < _n; ++i )
            if ( suits( spell, i ) ) {
                if ( s.does != SACRIFICES && !( s.does == PUTS && s.ill == PROTECTED ) )
                    return true;
                for ( int k = 0; k < _n; ++k )
                    if ( seconds( spell, i, k ) )
                        return true;
            }
        return false;
    }

    /* ---- what it does ---- */
    int32_t Battle::singe( const int by, const int whom, const Spell & s, const int32_t power, const bool with )
    {
        const Fighter & t = _f[whom];
        int32_t is = part( power, guard( s, t ) );
        if ( t.ill[UNHOLY] && t.alignment == 0 )
            is = part( is, 125 );
        if ( is <= 0 || !t.alive() )
            return 0;
        const int32_t had = t.many, did = hurt( by, whom, is, false, with );
        if ( !strcmp( s.word, "disintegrate" ) && _f[whom].many < had )
            _f[whom].gone += had - _f[whom].many;
        if ( did && t.ill[PAINFUL] && by != whom && _f[by].alive() )
            hurt( whom, by, ( did + 1 ) / 2, false, false, "pain_mirror" );
        return did;
    }
    void Battle::mend( const int whom, const int32_t hits, const bool raise, const char * const word )
    {
        Fighter & t = _f[whom];
        const bool dead = !t.alive();
        if ( dead && !fits( t.foot, t.row, t.column, -1 ) )
            return;
        const int32_t had = t.hits(), most = raise ? ( t.many + t.fallen() ) * t.health : t.many * t.health, to = std::min( most, had + hits );
        if ( to <= had )
            return;
        t.many = ( to + t.health - 1 ) / t.health;
        t.hurt = t.many * t.health - to;
        if ( dead ) {
            mark( whom, true );
            memset( t.ill, 0, sizeof t.ill );
            renew( t );
            t.moved = true;
        }
        Act & a = tell( dead ? Act::RISES : Act::MENDED, whom );
        a.n = to - had;
        a.left = t.many;
        a.row = t.row;
        a.column = t.column;
        a.word = word;
    }
    int Battle::calls( const int by, const uint16_t what, const int32_t many, const int spell )
    {
        const int side = commander( by );
        if ( many < 1 )
            return -1;
        for ( int i = 0; i < _n; ++i ) /* they join those of the same spell */
            if ( Fighter & f = _f[i]; f.alive() && f.origin == spell && f.what == what && f.side == side ) {
                f.many += many;
                f.first += many;
                Act & a = tell( Act::MENDED, i );
                a.n = many * f.health;
                a.left = f.many;
                return i;
            }
        const int foot = _n < FIGHTERS && _footOf ? _footOf( _asked, what ) : 0;
        if ( !foot )
            return -1;
        /* beside the caster, rather where it looks to */
        const Fighter & c = _f[by];
        Fighter & f = _f[_n];
        f = {};
        f.foot = static_cast<uint8_t>( foot );
        float best = 1e9f;
        for ( int row = c.row - foot - 16; row <= c.row + c.foot + 16; ++row )
            for ( int column = c.column - foot - 16; column <= c.column + c.foot + 16; ++column ) {
                if ( !fits( foot, row, column, -1 ) )
                    continue;
                f.row = static_cast<int16_t>( row );
                f.column = static_cast<int16_t>( column );
                const int turn = abs( ( facingTo( c, f ) - c.facing + 12 ) % 8 - 4 );
                const float bad = std::max( away( c, f ), 1.0f ) + static_cast<float>( turn ) * 2.5f;
                if ( bad < best ) {
                    best = bad;
                    f.first = row * SIZE + column;
                }
            }
        if ( best >= 1e9f )
            return -1;
        const int32_t at_ = f.first;
        become( *_world, f, { what, 1 } );
        f.many = f.first = many;
        f.foot = static_cast<uint8_t>( foot );
        f.row = static_cast<int16_t>( at_ / SIZE );
        f.column = static_cast<int16_t>( at_ % SIZE );
        f.side = static_cast<uint8_t>( side );
        f.slot = 255;
        f.facing = c.facing;
        f.origin = static_cast<int16_t>( spell );
        f.moved = true;
        f.roll = static_cast<int8_t>( chance( 10 ) );
        mark( _n, true );
        Act & a = tell( Act::COMES, _n );
        a.facing = f.facing;
        a.row = f.row;
        a.column = f.column;
        a.left = many;
        return _n++;
    }
    /* on one of its targets; true: something came of it */
    bool Battle::works( const int by, const int spell, const int whom, const int32_t power, const Aim & a, const bool with )
    {
        const Spell & s = _world->spell( spell );
        Fighter & t = _f[whom];
        const auto glows = [&]() {
            Act & g = tell( Act::GLOWS, whom, by );
            g.spell = static_cast<int16_t>( spell );
            g.with = with;
        };
        if ( ( s.is( RESISTED ) || ( s.is( RESISTED_BY_FOE ) && friendly( by, whom ) < 0 ) ) && !s.is( DAMAGE ) && chance( 100 ) >= guard( s, t ) ) {
            Act & r = tell( Act::TELLS, whom, by );
            r.word = "magic_resistance";
            r.with = with;
            return false;
        }
        glows();
        switch ( s.does ) {
        case PUTS:
            if ( s.ill == PROTECTED ) {
                put( by, a.other, PROTECTED, 255, 0 );
                _f[a.other].saviour = static_cast<int8_t>( whom );
                break;
            }
            if ( s.ill == SHIELDED && t.ill[SHIELDED] && power < t.power[SHIELDED] )
                break;
            put( by, whom, s.ill, s.turns, power );
            break;
        case TONIC:
            t.tonic = static_cast<uint8_t>( t.tonic | 1u << s.turns );
            renew( t );
            break;
        case FILLS_UP:
            t.points = static_cast<int16_t>( std::min<int32_t>( t.points + power, 30000 ) );
            break;
        case HALLOWS:
            if ( friendly( by, whom ) > 0 ) {
                put( by, whom, BLESSED, 255, power );
                put( by, whom, DEATH_SAFE, 255, power );
            }
            else {
                const int word_ = spellOf( *_world, "holy word" );
                singe( by, whom, s, word_ < 0 ? power : _world->spell( word_ ).power( _f[by].level, 100 ), true );
            }
            break;
        case HARMS:
        case BURSTS:
        case ENCIRCLES:
        case SPARKS:
        case CHAINS:
            if ( s.ill != ILLS )
                put( by, whom, s.ill, s.turns, power );
            else
                singe( by, whom, s, power, true );
            break;
        case KILLS: {
            const int32_t n = std::min( std::max<int32_t>( 1, part( power, guard( s, t ) ) ), t.many );
            hurt( by, whom, n == t.many ? t.hits() : n * t.health, false, true );
            break;
        }
        case BANISHES: {
            const int32_t n = std::min<int32_t>( std::max<int32_t>( 1, power / t.health ), t.many );
            hurt( by, whom, n == t.many ? t.hits() : n * t.health, false, true );
            break;
        }
        case HEALS:
        case INTERVENES:
            if ( strcmp( s.word, "bind wound" ) )
                take( t, POISONED );
            mend( whom, power, s.does == INTERVENES && t.hero(), nullptr );
            break;
        case REVIVES:
            mend( whom, power, true, nullptr );
            break;
        case SICKENS:
            t.ill[POISONED] = 255;
            t.poison = std::max( t.poison, part( power, guard( s, t ) ) );
            break;
        case ENDS:
            ends( t, s.ill != CURSED, s.ill != BLESSED );
            break;
        case STEALS: {
            int some[ILLS], n = 0, own[FIGHTERS], many = 0;
            for ( int i = 0; i < ILLS; ++i )
                if ( t.ill[i] && GOOD >> i & 1 && i != PROTECTED )
                    some[n++] = i;
            for ( int i = 0; i < _n; ++i )
                if ( _f[i].alive() && friendly( by, i ) > 0 && !_f[i].is( NO_MAGIC ) )
                    own[many++] = i;
            const int only = s.is( TO_ALL ) || !n ? -1 : some[chance( n )];
            for ( int i = 0; i < n; ++i )
                if ( only < 0 || only == some[i] ) {
                    const Ill ill = static_cast<Ill>( some[i] );
                    const int turns = t.ill[ill], power_ = t.power[ill];
                    take( t, ill );
                    if ( many && ill != CLOSED )
                        put( by, own[chance( many )], ill, turns, power_ );
                }
            break;
        }
        case SHOVES:
        case TELEPORTS: {
            mark( whom, false );
            t.tower = -1;
            t.row = static_cast<int16_t>( a.row );
            t.column = static_cast<int16_t>( a.column );
            mark( whom, true );
            for ( Fighter & f : _f )
                if ( f.ill[BOUND] && ( f.bound == whom || &f == &t ) ) {
                    f.ill[BOUND] = 0;
                    f.bound = -1;
                }
            Act & m = tell( Act::MOVES, whom, by );
            m.row = t.row;
            m.column = t.column;
            break;
        }
        default:
            break;
        }
        return true;
    }

    bool Battle::cast( const int spell, const Aim & aim )
    {
        if ( !canCast( spell ) )
            return false;
        const int who = _acting;
        const Spell & s = _world->spell( spell );
        Aim a = aim;
        if ( a.whom >= 0 && ( a.row < 0 || !twice( s ) ) ) {
            a.row = _f[a.whom].row + _f[a.whom].foot / 2;
            a.column = _f[a.whom].column + _f[a.whom].foot / 2;
        }
        const bool area = s.bursts() || s.does == SPARKS;
        if ( s.aims() ) {
            if ( area ? a.row < 0 || !there( a.row, a.column ) : a.whom < 0 || !suits( spell, a.whom ) )
                return false;
            if ( ( s.does == SHOVES || s.does == TELEPORTS ) && !places( spell, a.whom, aim.row, aim.column ) )
                return false;
            if ( ( s.does == SACRIFICES || ( s.does == PUTS && s.ill == PROTECTED ) ) && !seconds( spell, a.whom, a.other ) )
                return false;
        }
        int hit[FIGHTERS], n = 0;
        if ( area || s.does == ENCIRCLES ) {
            for ( int i = 0; i < _n; ++i )
                if ( in( spell, a.row, a.column, i ) )
                    hit[n++] = i;
            if ( s.does == SPARKS && !n )
                return false;
        }
        else if ( s.aims() )
            hit[n++] = a.whom;
        else
            for ( int i = 0; i < _n; ++i )
                if ( suits( spell, i ) )
                    hit[n++] = i;
        const int32_t power = powerOf( who, spell );
        const int cost = costOf( who, spell );
        const Pays with = pays( who, spell );
        Fighter & f = _f[who];
        acts_( f );
        if ( a.row >= 0 && a.whom != who ) { /* it looks there */
            Fighter t = f;
            t.foot = 1;
            t.row = static_cast<int16_t>( a.row );
            t.column = static_cast<int16_t>( a.column );
            f.facing = static_cast<uint8_t>( facingTo( f, t ) );
        }
        const int casts_ = _acts;
        {
            Act & c = tell( Act::CASTS, who, a.whom < 0 ? 255 : a.whom );
            c.spell = static_cast<int16_t>( spell );
            c.row = static_cast<int16_t>( a.row );
            c.column = static_cast<int16_t>( a.column );
        }
        const auto told = [&]( const int is ) {
            Act & g = tell( Act::GLOWS, is, who );
            g.spell = static_cast<int16_t>( spell );
        };
        switch ( s.does ) {
        case SUMMONS:
            if ( const int is = calls( who, static_cast<uint16_t>( s.summons ), power, spell ); is < 0 ) {
                _acts = casts_;
                return false;
            }
            else
                told( is );
            break;
        case FORBIDS:
            _sacred = true;
            told( who );
            break;
        case RAISES: {
            Fighter & t = _f[a.whom];
            const int32_t bodies = raised( spell, a.whom ), health = s.summons < 0 ? t.flesh : _world->creature( s.summons ).health;
            told( a.whom );
            const int is = calls( who, s.summons < 0 ? t.what : static_cast<uint16_t>( s.summons ), bodies, spell );
            if ( is < 0 ) {
                _acts = casts_;
                return false;
            }
            if ( s.summons < 0 ) { /* the last one has the wounds */
                const int32_t wounds = std::max<int32_t>( 0, bodies * health - power );
                _f[is].hurt = std::min<int32_t>( _f[is].hurt + wounds, _f[is].health - 1 );
            }
            _f[is].own |= of( UNDEAD );
            _f[is].morale = 0;
            renew( _f[is] );
            t.gone += bodies;
            if ( !t.alive() && !t.fallen() )
                tell( Act::GOES, a.whom );
            break;
        }
        case COPIES: {
            const Fighter & t = _f[a.whom];
            const int32_t n_ = ( power + t.flesh - 1 ) / t.flesh;
            told( a.whom );
            const int is = calls( who, t.what, n_, spell );
            if ( is < 0 ) {
                _acts = casts_;
                return false;
            }
            Fighter & c = _f[is];
            c.hurt = std::min<int32_t>( c.hurt + std::max<int32_t>( 0, n_ * t.flesh - power ), c.health - 1 );
            c.points = 0;
            c.own |= of( MACHINE );
            c.morale = 0;
            renew( c );
            break;
        }
        case SACRIFICES: {
            const int32_t hits = _f[a.whom].hits() * 2;
            told( a.whom );
            _f[a.whom].ill[GUARDED] = _f[a.whom].ill[SHIELDED] = _f[a.whom].ill[PROTECTED] = 0;
            _f[a.whom].rose = true;
            const int32_t many = _f[a.whom].many;
            hurt( who, a.whom, _f[a.whom].hits(), false, true );
            _f[a.whom].gone += many;
            told( a.other );
            mend( a.other, hits, true, nullptr );
            break;
        }
        case CHAINS: {
            uint32_t had = 1u << a.whom;
            int32_t is = power;
            for ( int from = a.whom, k = 0; k < 5 && from >= 0; ++k ) {
                Act & g = tell( Act::GLOWS, from, who );
                g.spell = static_cast<int16_t>( spell );
                singe( who, from, s, is, true );
                is /= 2;
                int next_ = -1;
                for ( int i = 0; i < _n; ++i )
                    if ( !( had >> i & 1 ) && i != who && suits( spell, i ) && ( next_ < 0 || away( _f[from], _f[i] ) < away( _f[from], _f[next_] ) ) )
                        next_ = i;
                had |= next_ < 0 ? 0 : 1u << next_;
                from = is ? next_ : -1;
            }
            break;
        }
        case DRAINS: {
            int32_t sum = 0;
            for ( int i = 0; i < n; ++i ) {
                Act & g = tell( Act::GLOWS, hit[i], who );
                g.spell = static_cast<int16_t>( spell );
                g.with = i > 0;
                sum += singe( who, hit[i], s, power, true );
            }
            sum /= 2;
            const int32_t heals = std::min( sum, f.hurt );
            if ( heals )
                mend( who, heals, false, nullptr );
            if ( sum > heals ) {
                f.ill[SHIELDED] = 255;
                f.power[SHIELDED] = static_cast<int16_t>( std::min<int32_t>( f.power[SHIELDED] + sum - heals, 30000 ) );
            }
            break;
        }
        default: {
            const bool foes = s.is( CURSING ) || s.is( DAMAGE );
            for ( int i = 0; i < n; ++i ) {
                const bool back = foes && _f[hit[i]].ill[MIRRORED] && friendly( who, hit[i] ) < 0;
                works( who, spell, hit[i], power, a, i > 0 );
                if ( back && f.alive() && !f.is( NO_MAGIC ) && s.does != BANISHES ) {
                    {
                        Act & m = tell( Act::TELLS, hit[i], who );
                        m.word = "mirror_spell";
                        m.spell = static_cast<int16_t>( spell );
                    }
                    if ( s.does == PUTS || s.does == HARMS || s.does == BURSTS || s.does == SICKENS || s.does == ENCIRCLES || s.does == SPARKS )
                        if ( !f.hero() || s.ill != CHARMED )
                            works( who, spell, who, std::max<int32_t>( power / 2, 1 ), a, false );
                }
            }
        }
        }
        f.points = static_cast<int16_t>( f.points - cost );
        uses = -1;
        if ( with == A_WAND )
            f.charge = static_cast<int16_t>( f.charge - s.cost );
        else if ( with == A_BOTTLE && _drunk < sizeof _drink / sizeof *_drink ) {
            _drink[_drunk++] = { static_cast<uint16_t>( f.what & ~HERO ), static_cast<uint8_t>( spell ) };
            const int left = bottles( who, spell );
            const uint8_t bit = static_cast<uint8_t>( 1 << ( spell & 7 ) );
            if ( left <= 0 || _drunk == sizeof _drink / sizeof *_drink )
                f.flask[spell >> 3] = static_cast<uint8_t>( f.flask[spell >> 3] & ~bit );
            if ( left <= 0 && !( f.learnt[spell >> 3] & bit ) && f.wand != spell )
                f.book[spell >> 3] = static_cast<uint8_t>( f.book[spell >> 3] & ~bit );
        }
        if ( f.ill[LEECHED] && f.leech >= 0 && _f[f.leech].alive() )
            _f[f.leech].points = static_cast<int16_t>( std::min( _f[f.leech].points + cost / 2, 30000 ) );
        if ( f.ill[SHACKLED] && f.alive() )
            hurt( who, who, cost * 10, false, false, "spell_shackle" );
        done();
        return true;
    }

    /* ---- the computer ---- */
    double Battle::worthOf( const int spell, const int whom, const int32_t power ) const
    {
        const Spell & s = _world->spell( spell );
        const Fighter & t = _f[whom];
        const int is = friendly( _acting, whom ) > 0 || ( commander( whom ) == commander( _acting ) && s.ill != CHARMED ) ? 1 : -1;
        const double all = static_cast<double>( t.hits() ) / t.health * t.worth;
        const int through = guard( s, t );
        switch ( s.does ) {
        case HARMS:
        case BURSTS:
        case ENCIRCLES:
        case SPARKS:
        case CHAINS:
        case DRAINS:
            if ( s.ill == ILLS )
                return -is * value( whom, part( power, through ) ) * ( is > 0 ? 1.3 : 1 );
            break;
        case KILLS:
            return -is * value( whom, std::min<int32_t>( power, t.many ) * t.health ) * through / 100;
        case BANISHES:
            return -is * value( whom, std::max<int32_t>( 1, power / t.health ) * t.health );
        case HEALS:
        case INTERVENES:
        case REVIVES: {
            const int32_t most = t.hurt + ( s.does == REVIVES || ( s.does == INTERVENES && t.hero() ) ? t.fallen() * t.health : 0 );
            return static_cast<double>( std::min( power, most ) ) / t.health * t.worth * ( s.does == HEALS && !t.hero() ? 0.5 : 0.8 );
        }
        case SICKENS:
            return -is * value( whom, std::min( power * 3, t.hits() ) ) * 0.8 * through / 100;
        case ENDS:
        case STEALS: {
            double v = 0;
            for ( const auto & w : WORTHS )
                if ( t.ill[w.ill] && !( s.ill == BLESSED && BAD >> w.ill & 1 ) && !( s.ill == CURSED && GOOD >> w.ill & 1 ) && !( s.does == STEALS && BAD >> w.ill & 1 ) )
                    v += all * w.is / 100 * ( BAD >> w.ill & 1 ? is : -is );
            return v * 0.8;
        }
        case TONIC: {
            const bool bad = s.turns == SMOKED || s.turns == GROUNDED || s.turns == CHOKED;
            return ( bad ? -is : is ) * all * ( s.turns == WARDED || s.turns == FIREPROOF ? 0.04 : 0.12 );
        }
        case FILLS_UP:
            return t.points < 10 && _world->mostPoints( t.what & ~HERO ) > 20 ? all * 0.15 : 0;
        case HALLOWS:
            return is > 0 ? all * 0.08 : value( whom, power );
        case PUTS:
            break;
        default:
            return 0;
        }
        double v = 0;
        for ( const auto & w : WORTHS )
            if ( w.ill == s.ill )
                v = w.is;
        const uint64_t bit = uint64_t{ 1 } << s.ill;
        if ( s.ill == GUARDED )
            return is * std::min<double>( power, t.many ) * t.worth * 0.6;
        if ( s.ill == SHIELDED || s.ill == RENEWED )
            return is * static_cast<double>( std::min<int32_t>( power, t.health ) ) / t.health * t.worth * 0.5;
        if ( s.ill == SLAYING ) {
            bool some = false;
            for ( int i = 0; i < _n; ++i )
                some = some || ( _f[i].alive() && commander( i ) != commander( whom ) && _f[i].level == 4 && !_f[i].hero() );
            v = some ? 25 : 0;
        }
        if ( ( s.ill == BLESSED || s.ill == CURSED ) && t.most )
            v = 60.0 * ( t.most - t.least ) / ( t.most + t.least + 1 );
        if ( s.ill == LUSTY && t.is( SHOOTS ) )
            v *= 0.3;
        if ( s.ill == CHARMED && t.ill[CHARMED] )
            return all * 0.8 * ( t.side == _f[_acting].side ? 1 : -1 );
        /* who has had its turn loses the next one, who has not both */
        if ( s.turns < 3 && !t.moved )
            v *= 1.2;
        return all * v / 100 * ( BAD & bit ? -is : is ) * ( BAD & bit ? through : 100 ) / 100;
    }
    bool Battle::magic( const double than )
    {
        const int who = _acting;
        const Fighter & f = _f[who];
        if ( ( !f.points && !f.hero() ) || !f.casts() || f.ill[PEACEFUL] )
            return false;
        double best = std::max( than, static_cast<double>( f.worth ) * 0.02 );
        int is = -1;
        Aim aim;
        int64_t left[2] = {};
        for ( int i = 0; i < _n; ++i )
            left[commander( i )] += _f[i].alive() ? static_cast<int64_t>( _f[i].many ) * _f[i].worth : 0;
        const bool lasts = left[1 - commander( who )] * 4 > left[commander( who )]; /* else it is over soon: only what hurts now */
        for ( int k = 0; k < _world->spells(); ++k ) {
            if ( !( f.book[k >> 3] >> ( k & 7 ) & 1 ) || !canCast( k ) )
                continue;
            const Spell & s = _world->spell( k );
            const int32_t power = powerOf( who, k );
            const auto offers = [&]( const double v, const Aim & a ) {
                if ( v > best ) {
                    best = v;
                    is = k;
                    aim = a;
                }
            };
            if ( !lasts && !s.is( DAMAGE ) && s.does != KILLS )
                continue;
            if ( s.does == SUMMONS ) {
                offers( static_cast<double>( power ) * _world->creature( s.summons ).experience * 0.8, {} );
                continue;
            }
            if ( twice( s ) || s.does == FORBIDS )
                continue;
            if ( !s.aims() ) {
                double v = 0;
                for ( int i = 0; i < _n; ++i )
                    if ( suits( k, i ) )
                        v += worthOf( k, i, power );
                offers( v, {} );
                continue;
            }
            for ( int i = 0; i < _n; ++i ) {
                Aim a;
                a.whom = i;
                double v = 0;
                if ( s.bursts() || s.does == ENCIRCLES || s.does == SPARKS ) {
                    if ( !_f[i].alive() || commander( i ) == commander( who ) || ( s.does == ENCIRCLES && !suits( k, i ) ) )
                        continue;
                    for ( int j = 0; j < _n; ++j )
                        if ( in( k, _f[i].row + _f[i].foot / 2, _f[i].column + _f[i].foot / 2, j ) )
                            v += worthOf( k, j, power );
                }
                else if ( !suits( k, i ) )
                    continue;
                else if ( s.does == RAISES )
                    v = raised( k, i ) * ( s.summons < 0 ? static_cast<double>( _f[i].worth ) : _world->creature( s.summons ).experience ) * 0.8;
                else if ( s.does == COPIES )
                    v = commander( i ) == commander( who ) || _f[i].worth ? static_cast<double>( power ) / _f[i].flesh * _f[i].worth * 0.6 : 0;
                else
                    v = worthOf( k, i, power );
                offers( v, a );
            }
        }
        return is >= 0 && cast( is, aim );
    }
}
