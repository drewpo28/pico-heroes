/*
 * pico-heroes - see fight.h
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "fight.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace h3
{
#include "battle.inc"
#include "siege.inc"

    namespace
    {
        constexpr uint8_t FAR = 255;
        /* the ground a town's creatures are at home on */
        constexpr uint8_t HOME[9] = { 2, 2, 3, 7, 0, 6, 5, 4, 2 };

        int townOf( const int who ) /* 9: nobody's */
        {
            return who < 112 ? who / 14 : who <= 131 && who != 116 && who != 117 ? 8 : 9;
        }
        int temper( const int who ) /* 1 good, -1 evil */
        {
            const int t = townOf( who );
            return t < 3 ? 1 : t < 6 ? -1 : 0;
        }
        bool hates( const int a, const int b, int & percent )
        {
            static const uint8_t pairs[][4] = { { 12, 13, 54, 55 }, { 54, 55, 12, 13 }, { 36, 37, 52, 53 }, { 52, 53, 36, 37 }, { 41, 41, 83, 83 }, { 83, 83, 41, 41 },
                                                { 112, 127, 113, 125 }, { 113, 125, 112, 127 }, { 114, 129, 115, 123 }, { 115, 123, 114, 129 } };
            for ( const auto & p : pairs )
                if ( ( a == p[0] || a == p[1] ) && ( b == p[2] || b == p[3] ) ) {
                    percent = a >= 112 ? 100 : 50;
                    return true;
                }
            return false;
        }
    }

    int creatureHome( const int who )
    {
        const int t = townOf( who );
        return t < 9 ? HOME[t] : 255;
    }

    /* ---- what a hero is a master of ---- */
    static bool goodWith( const HeroFacts & h, const int who )
    {
        const bool dragon = ( who >= 26 && who <= 27 ) || ( who >= 68 && who <= 69 ) || ( who >= 82 && who <= 83 ) || ( who >= 132 && who <= 135 );
        return h.craft == CRAFT_BEAST || h.craft == CRAFT_FIXED ? who == h.of[0] || who == h.of[1] : h.craft == CRAFT_DRAGONS ? dragon : h.craft == CRAFT_SPEED && who < CREATURES;
    }
    int specialGift( const HeroFacts & h, const int level, const int who, const int what )
    {
        if ( !goodWith( h, who ) )
            return 0;
        if ( what == 2 )
            return h.quick;
        if ( h.craft != CRAFT_BEAST )
            return what ? h.defense : h.attack;
        const Creature & c = worldCreature( who );
        return ( ( what ? c.defense : c.attack ) * 5 * ( level / ( who >= CREATURES ? 5 : std::max<int>( NATURES[who].level, 1 ) ) ) + 99 ) / 100;
    }
    bool Fight::gifted( const int i ) const
    {
        return goodWith( side[f[i].side].facts(), f[i].who );
    }
    int Fight::trained( const int i, const int what ) const
    {
        return specialGift( side[f[i].side].facts(), side[f[i].side].level, f[i].who, what );
    }

    int hexNear( const int hex, const int dir )
    {
        const int y = hex / HEX_COLS, x = hex % HEX_COLS, odd = y & 1;
        static const int8_t dy[6] = { -1, -1, 0, 1, 1, 0 };
        const int dx[6] = { -odd, 1 - odd, 1, 1 - odd, -odd, -1 };
        const int nx = x + dx[dir], ny = y + dy[dir];
        return nx < 0 || nx >= HEX_COLS || ny < 0 || ny >= HEX_ROWS ? -1 : ny * HEX_COLS + nx;
    }

    int hexFar( const int a, const int b )
    {
        const int ya = a / HEX_COLS, yb = b / HEX_COLS;
        const int dx = b % HEX_COLS + yb / 2 - a % HEX_COLS - ya / 2, dy = yb - ya;
        return ( dx >= 0 ) == ( dy >= 0 ) ? std::max( std::abs( dx ), std::abs( dy ) ) : std::abs( dx ) + std::abs( dy );
    }

    double armyStrength( const Force * army )
    {
        double sum = 0;
        for ( int i = 0; i < ARMY; ++i )
            if ( army[i].who < CREATURES )
                sum += double( worldCreature( army[i].who ).value ) * army[i].many;
        return sum;
    }

    int armyKinds( const Force * army, const bool company, bool & mixed )
    {
        uint32_t towns = 0;
        bool dead = false, alive = false;
        for ( int i = 0; i < ARMY; ++i )
            if ( army[i].who < CREATURES && army[i].many ) {
                const int t = townOf( army[i].who );
                towns |= 1u << ( company && ( t < 3 || t > 5 ) ? 0 : t ); /* the evil ones: Inferno, Necropolis, Dungeon */
                ( NATURES[army[i].who].does & UNDEAD ? dead : alive ) = true;
            }
        mixed = dead && alive;
        return __builtin_popcount( towns );
    }
    int armyMorale( const Force * army, const bool company )
    {
        bool mixed;
        const int kinds = armyKinds( army, company, mixed );
        return ( kinds == 1 ? 1 : kinds > 2 ? 2 - kinds : 0 ) - mixed;
    }

    void fightSplit( const int who, const int many, const double ratio, Force * to )
    {
        const int want = ratio < 0.5 ? 7 : ratio < 0.67 ? 6 : ratio < 1 ? 5 : ratio < 1.5 ? 4 : ratio < 2 ? 3 : 2;
        const int n = std::max( 1, std::min( want, many ) );
        for ( int i = 0; i < ARMY; ++i ) {
            to[i] = { NOBODY, 0 };
            if ( i < n )
                to[i] = { static_cast<uint16_t>( who ), static_cast<uint16_t>( many / n + ( i < many % n ) ) };
        }
    }

    uint32_t Fight::dice()
    {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return seed;
    }
    int Fight::roll( const int n )
    {
        return static_cast<int>( ( dice() >> 4 ) % static_cast<uint32_t>( n ) );
    }

    void Fight::add( const Told what, const int who, const int whom, const int from, const int to, const int sum, const int killed )
    {
        if ( tells == sizeof tell / sizeof tell[0] )
            return;
        const int about = whom >= 0 ? whom : who;
        tell[tells++] = { what, static_cast<uint8_t>( who ), static_cast<uint8_t>( whom ), static_cast<uint8_t>( from ), static_cast<uint8_t>( to ),
                          about >= 0 && about < count ? f[about].many : uint16_t( 0 ), sum, killed };
        if ( ( ( what == TOLD_HURT && sum ) || what == TOLD_STARE ) && whom >= 0 && !f[whom].many )
            reborn( whom );
    }

    int Fight::tail( const int i, const int hex ) const
    {
        return !( nature( i ).does & WIDE ) ? -1 : f[i].side ? hex + 1 : hex - 1;
    }

    int Fight::at( const int hex ) const
    {
        for ( int i = 0; i < count; ++i )
            if ( f[i].many && ( f[i].at == hex || tail( i ) == hex ) )
                return i;
        return -1;
    }

    bool Fight::stands( const int i, const int hex ) const
    {
        const int all[2] = { hex, tail( i, hex ) };
        for ( const int h : all ) {
            if ( h == -1 && all[1] == -1 )
                continue;
            if ( !hexField( h ) || blocked[h] )
                return false;
            const int is = at( h );
            if ( is >= 0 && is != i )
                return false;
            if ( siege.fort && ( h == GATE_OUT || h == GATE_IN ) && gateHolds( f[i].side ) )
                return false;
        }
        return true;
    }

    int Fight::speed( const int i ) const
    {
        const int home = townOf( f[i].who );
        if ( machine( i ) )
            return 0;
        const int n = worldCreature( f[i].who ).speed + side[f[i].side].quick + trained( i, 2 ) + ( home < 9 && HOME[home] == ground ) + effect( i, HASTE ) + effect( i, PRAYER );
        return under( i, SLOW ) ? std::max( 1, n * effect( i, SLOW ) / 100 ) : n;
    }

    int Fight::full( const int i ) const
    {
        const int hp = worldCreature( f[i].who ).hp;
        const FightSide & s = side[f[i].side];
        if ( machine( i ) )
            return hp;
        const int all = hp + s.life + ( nature( i ).does & ( UNDEAD | LIFELESS ) ? 0 : hp * s.lifePart / 100 );
        return std::max( 1, all * ( 100 - f[i].venom - ( ill( i, AGE ) ? 50 : 0 ) ) / 100 );
    }

    /* an angel cheers its army, a dead dragon frightens the other one; the rest only themselves */
    int Fight::spirits( const int i ) const
    {
        if ( nature( i ).does & ( UNDEAD | LIFELESS ) )
            return 0;
        int n = morale[f[i].side] + effect( i, MIRTH ) - effect( i, SORROW ), angel = 0, fear = 0;
        for ( int k = 0; k < count; ++k ) {
            if ( !f[k].many )
                continue;
            if ( f[k].side != f[i].side && nature( k ).morale < 0 )
                fear = 1;
            if ( f[k].side == f[i].side && ( f[k].who == 12 || f[k].who == 13 ) )
                angel = 1;
        }
        if ( f[i].who != 12 && f[i].who != 13 && nature( i ).morale > 0 )
            n += nature( i ).morale;
        n += field == FIELD_HOLY ? temper( f[i].who ) : field == FIELD_EVIL ? -temper( f[i].who ) : 0;
        return std::max( -3, std::min( side[0].noMorale || side[1].noMorale ? 0 : 3, n + angel - fear ) );
    }

    int Fight::chance( const int i ) const
    {
        int n = std::max<int>( nature( i ).luck + ( field == FIELD_CLOVER && temper( f[i].who ) == 0 ? 2 : 0 ) + side[f[i].side].can[LUCK] + side[f[i].side].fortune + effect( i, FORTUNE ) - effect( i, MISFORTUNE ), 0 );
        n = side[0].noLuck || side[1].noLuck ? 0 : std::min( n, 3 );
        for ( int k = 0; k < count && n; ++k ) /* the devils' enemies have less of it */
            if ( f[k].many && f[k].side != f[i].side && nature( k ).luck < 0 )
                return n - 1;
        return n;
    }

    int Fight::left( const int s ) const
    {
        int n = 0;
        for ( int i = 0; i < count; ++i )
            n += f[i].side == s && f[i].many && ( !f[i].guest || f[i].keeps );
        return n;
    }

    void Fight::remains( const int s, Force * to ) const
    {
        for ( int i = 0; i < ARMY; ++i )
            to[i] = { NOBODY, 0 };
        for ( int i = 0; i < count; ++i )
            if ( f[i].side == s && f[i].many > f[i].risen && !f[i].guest )
                to[f[i].slot] = { f[i].who, static_cast<uint16_t>( f[i].many - f[i].risen ) };
        for ( int i = 0; i < count; ++i ) /* demons go where there is room for them */
            if ( f[i].side == s && f[i].many && f[i].keeps ) {
                Force * room = nullptr;
                for ( int k = ARMY; k--; )
                    if ( to[k].who == f[i].who || ( to[k].who == NOBODY && !( room && room->who == f[i].who ) ) )
                        room = &to[k];
                if ( room )
                    *room = { f[i].who, static_cast<uint16_t>( std::min( ( room->who == NOBODY ? 0 : room->many ) + f[i].many, 65535 ) ) };
            }
    }

    bool beside( const Fight & t, const int i, const int hex, const int j )
    {
        const int a[2] = { hex, t.tail( i, hex ) }, b[2] = { t.f[j].at, t.tail( j ) };
        for ( const int x : a )
            for ( const int y : b )
                if ( x >= 0 && y >= 0 && hexFar( x, y ) == 1 )
                    return true;
        return false;
    }

    bool Fight::canShoot( const int i ) const
    {
        if ( arranging || !( nature( i ).does & SHOOTS ) || !( f[i].shots || fed( i ) ) || f[i].who == CATAPULT || ( under( i, FORGETFULNESS ) && f[i].grade[FORGETFULNESS - SHIELD] > 1 ) )
            return false;
        for ( int j = 0; j < count && !machine( i ); ++j ) /* nobody is in a machine's way */
            if ( f[j].many && foe( i, j ) && beside( *this, i, f[i].at, j ) )
                return false;
        return true;
    }

    /* ---- the war machines ---- */
    bool Fight::fed( const int i ) const
    {
        if ( side[f[i].side].endless && !machine( i ) )
            return true;
        for ( int k = 0; k < count; ++k )
            if ( f[k].many && f[k].who == CART && f[k].side == f[i].side )
                return true;
        return false;
    }
    bool Fight::led( const int i ) const
    {
        const uint8_t * const can = side[f[i].side].can;
        return !machine( i ) || ( f[i].who == BALLISTA && can[ARTILLERY] ) || ( f[i].who == TENT && can[FIRST_AID] );
    }
    /* rounds after which a tent has nothing left: two of them would keep the last two creatures alive for ever */
    constexpr int TIRED = 100;
    bool Fight::canHeal( const int j ) const
    {
        return now >= 0 && !arranging && f[now].who == TENT && round <= TIRED && f[j].many && !machine( j ) && team( j ) == team( now ) && f[j].hp < full( j );
    }

    /* ---- before the battle ---- */
    bool Fight::zone( const int hex ) const
    {
        const int col = hex % HEX_COLS, s = f[now].side;
        return far[hex] != FAR && ( s ? HEX_COLS - 1 - col : col ) <= arranging && !( s && siege.fort && outside( hex ) );
    }
    void Fight::open()
    {
        newRound();
        opening();
        if ( !over() )
            advance();
    }

    bool Fight::canStrike( const int from, const int target ) const
    {
        const int j = hexField( target ) ? at( target ) : -1;
        return now >= 0 && j >= 0 && !arranging && !machine( now ) && foe( now, j ) && hexField( from ) && canGo( from ) && beside( *this, now, from, j );
    }

    bool Fight::farAway( const int i, const int j ) const
    {
        const int t = tail( j );
        return !( nature( i ).does & FAR_SHOT ) && !( side[f[i].side].farShots && !machine( i ) ) && hexFar( f[i].at, f[j].at ) > 10 && ( t < 0 || hexFar( f[i].at, t ) > 10 );
    }

    /* ---- sieges ---- */
    constexpr uint8_t WALL_LINE[HEX_ROWS] = { 12, 29, 45, 62, 78, 96, 112, 130, 147, 165, 182 };

    bool Fight::outside( const int hex ) const
    {
        return hex < WALL_LINE[hex / HEX_COLS];
    }
    bool Fight::gateOpen() const
    {
        return at( GATE_OUT ) >= 0 || at( GATE_IN ) >= 0;
    }
    /* it opens for the defenders only, and not when something stands where the bridge comes down */
    bool Fight::gateHolds( const int s ) const
    {
        return wall[THE_GATE] && !gateOpen() && ( !s || at( GATE_BRIDGE ) >= 0 || blocked[GATE_BRIDGE] );
    }
    bool Fight::wet( const int i, const int hex ) const
    {
        static const uint8_t moat[] = { 11, 28, 44, 61, 77, 111, 129, 146, 164, 181 }, more[] = { 10, 27, 43, 60, 76, 110, 128, 145, 163, 180 };
        const SiegeFacts & s = SIEGES[siege.type];
        if ( siege.fort < 2 || s.mines )
            return false;
        if ( hex == GATE_BRIDGE )
            return s.broad && !f[i].side && wall[THE_GATE] && !gateOpen();
        for ( int k = 0; k < 10; ++k )
            if ( hex == moat[k] || ( s.broad && hex == more[k] ) )
                return true;
        return false;
    }

    /* the shortest way from one to the other is looked at, as VCMI does */
    bool Fight::walled( const int i, const int j ) const
    {
        if ( !siege.fort || nature( i ).does & OVER_WALLS || ( side[f[i].side].wallShots && !machine( i ) ) || !outside( f[i].at ) || outside( f[j].at ) )
            return false;
        const int to = f[j].at;
        for ( int h = f[i].at, steps = 0; h != to && steps < HEXES; ++steps ) {
            int best = -1;
            for ( int d = 0; d < 6; ++d ) {
                const int n = hexNear( h, d );
                if ( n >= 0 && ( best < 0 || hexFar( n, to ) < hexFar( best, to ) || ( hexFar( n, to ) == hexFar( best, to ) && n % HEX_COLS > best % HEX_COLS ) ) )
                    best = n;
            }
            h = best;
            if ( h == to )
                break;
            if ( h == 45 || h == 62 || h == 112 || h == 147 || h == 165 )
                return true;
            for ( int p = 0; p < PARTS; ++p )
                if ( PART_HEX[p] == h && wall[p] )
                    return true;
        }
        return false;
    }

    bool Fight::canBreak( const int i ) const
    {
        if ( !siege.fort || f[i].side || team( i ) || !( nature( i ).does & BREAKS ) || !canShoot( i ) )
            return false;
        for ( const uint8_t w : wall )
            if ( w )
                return true;
        return false;
    }

    void Fight::breakWall( const Told how, const int who, const int part, const int much )
    {
        wall[part] = static_cast<uint8_t>( std::max( 0, wall[part] - much ) );
        if ( !wall[part] && part <= WALL_LOWER )
            blocked[PART_HEX[part]] = false;
        add( how, who, -1, part, PART_HEX[part], much, wall[part] );
    }

    bool Fight::throwAt( const int who, const int part )
    {
        /* by the hero's ballistics; without it nobody aims the catapult. The cyclopes throw as an advanced one */
        static const uint8_t chances[2][PARTS] = { { 60, 60, 60, 60, 30, 15, 15, 7 }, { 75, 75, 75, 75, 40, 20, 20, 10 } };
        const int skill = f[who].who == CATAPULT ? side[0].can[BALLISTICS] : 2;
        const uint8_t * const chance = chances[skill == 3];
        int pick = part;
        if ( part < 0 || !wall[part] || roll( 100 ) >= chance[part] ) {
            uint8_t all[PARTS];
            int n = 0;
            for ( int p = 0; p < PARTS; ++p ) { /* the walls, then the gate, then the towers */
                if ( n && ( p == THE_GATE || p == TOWER_UPPER ) )
                    break;
                if ( wall[p] )
                    all[n++] = static_cast<uint8_t>( p );
            }
            if ( !n )
                return false;
            pick = all[roll( n )];
        }
        const int luck = roll( 100 );
        breakWall( TOLD_WALL, who, pick, skill == 3 ? 2 : skill ? ( luck < 50 ? 1 : 2 ) : luck < 10 ? 0 : luck < 70 ? 1 : 2 );
        return true;
    }

    void Fight::machines()
    {
        if ( !siege.fort )
            return;
        for ( const int p : { static_cast<int>( TOWER_KEEP ), static_cast<int>( TOWER_UPPER ), static_cast<int>( TOWER_LOWER ) } ) {
            int j = -1;
            if ( !wall[p] )
                continue;
            const auto before = [&]( const int a, const int b ) { /* those within the walls, then the shooters, then the worthiest */
                if ( outside( f[a].at ) != outside( f[b].at ) )
                    return !outside( f[a].at );
                const bool x = canShoot( a ) && !machine( a ), y = canShoot( b ) && !machine( b );
                if ( x != y )
                    return x;
                return worldCreature( f[a].who ).value * f[a].many > worldCreature( f[b].who ).value * f[b].many;
            };
            for ( int i = 0; i < count; ++i )
                if ( f[i].many && !team( i ) && ( j < 0 || before( i, j ) ) )
                    j = i;
            if ( j < 0 )
                return;
            const int low = p == TOWER_KEEP ? 10 + 2 * siege.built : 6 + siege.built;
            int sum = ( low + roll( low + 1 ) ) * 3 / 2; /* its attack is 10, and no defense helps */
            if ( under( j, AIR_SHIELD ) )
                sum = std::max( 1, sum * effect( j, AIR_SHIELD ) / 100 );
            add( TOLD_TOWER, -1, j, p, f[j].at );
            const int killed = hurt( j, sum );
            add( TOLD_HURT, BY_TOWER, j, f[j].at, f[j].at, sum, killed );
            if ( over() )
                return;
        }
        int engine = -1;
        for ( int i = 0; i < count; ++i )
            if ( f[i].who == CATAPULT && f[i].many )
                engine = i;
        if ( engine < 0 )
            return;
        if ( const int skill = side[0].can[BALLISTICS] ) {
            for ( const uint8_t w : wall )
                if ( w )
                    stonesLeft = skill > 1 ? 2 : 1;
        }
        else
            throwAt( engine, -1 );
    }

    /* it is in the moat */
    void Fight::soak( const int i )
    {
        add( TOLD_TRAP, i, -1, 0, f[i].at, 0 );
        const int sum = SIEGES[siege.type].hurts, killed = hurt( i, sum );
        add( TOLD_HURT, BY_MOAT, i, f[i].at, f[i].at, sum, killed );
    }

    /* the hexes the one whose turn it is could come to, as far as the field goes */
    void Fight::reach()
    {
        memset( far, FAR, sizeof far );
        memset( by, NO_HEX, sizeof by );
        if ( now < 0 )
            return;
        const int from = f[now].at;
        far[from] = 0;
        if ( held( now ) )
            return;
        if ( nature( now ).does & FLIES ) {
            for ( int h = 0; h < HEXES; ++h )
                if ( h != from && hexField( h ) && stands( now, h ) ) {
                    far[h] = static_cast<uint8_t>( hexFar( from, h ) );
                    by[h] = static_cast<uint8_t>( from );
                }
            return;
        }
        uint8_t queue[HEXES];
        int head = 0, end = 0;
        queue[end++] = static_cast<uint8_t>( from );
        while ( head < end ) {
            const int h = queue[head++];
            if ( siege.fort > 1 && h != from ) { /* who comes into the moat stops there */
                const int t = tail( now, h ), was = tail( now );
                if ( ( h != was && wet( now, h ) ) || ( t >= 0 && t != from && t != was && wet( now, t ) ) )
                    continue;
            }
            for ( int d = 0; d < 6; ++d ) {
                const int to = hexNear( h, d );
                if ( to < 0 || far[to] != FAR || !stands( now, to ) )
                    continue;
                far[to] = static_cast<uint8_t>( far[h] + 1 );
                by[to] = static_cast<uint8_t>( h );
                queue[end++] = static_cast<uint8_t>( to );
            }
        }
    }

    FightSide fightSide( const Hero & h )
    {
        FightSide s = {};
        s.hero = true;
        s.tight = h.tight;
        s.attack = h.value( 0 );
        s.defense = h.value( 1 );
        s.power = h.value( 2 );
        s.id = h.id;
        s.level = h.level;
        s.book = h.book;
        s.mana = h.mana;
        s.machines = h.machines;
        for ( const Able & k : h.able )
            if ( k.level )
                s.can[k.what] = k.level;
        if ( h.plain )
            s.can[TACTICS] = 0;
        for ( int id = 0; id < SPELLS; ++id ) {
            if ( worldKnows( h, id ) )
                s.spells[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
            if ( h.gives( IMMUNE, id ) )
                s.immune[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
            s.expert[id / 8] |= static_cast<uint8_t>( ( h.gives( SPELL, id ) != 0 ) << id % 8 );
        }
        const auto small = [&]( const Gift g, const int of = -1 ) { return static_cast<uint8_t>( std::min( h.gives( g, of ), 255 ) ); };
        s.cheer = static_cast<int8_t>( h.gives( MORALE ) + h.cheer );
        s.fortune = static_cast<int8_t>( h.gives( GOOD_LUCK ) + h.fortune );
        s.quick = static_cast<int8_t>( h.gives( SPEED ) );
        s.shooting = small( SHOOTING );
        s.resisting = small( RESISTING );
        s.raising = small( RAISING );
        for ( int k = 0; k < 4; ++k )
            s.harm[k] = small( HARM, 1 << k );
        s.lasting = small( LASTING );
        s.life = small( LIFE );
        s.lifePart = small( LIFE_PART );
        s.heals = small( HEALING );
        s.dragons = small( DRAGONS );
        s.ceiling = small( CEILING );
        s.ward = small( WARD );
        s.noMorale = h.gives( NO_MORALE );
        s.noLuck = h.gives( NO_LUCK );
        s.noMagic = h.gives( NO_MAGIC );
        s.noRetreat = h.gives( NO_RETREAT );
        s.bare = h.gives( BARE );
        s.company = h.gives( GOOD_COMPANY );
        s.farShots = h.gives( FAR_SHOTS );
        s.wallShots = h.gives( WALL_SHOTS );
        s.endless = h.gives( ENDLESS_SHOTS );
        s.betterDead = h.gives( BETTER_DEAD );
        int n = 0;
        for ( int id = QUICKSAND; id < SPELLS && n < 4; ++id )
            if ( const int power = h.gives( OPENING, id ) )
                s.opens[n++] = { static_cast<uint8_t>( id ), static_cast<uint8_t>( power ) };
        return s;
    }

    void Fight::begin( const FightSide & l, const FightSide & r, const uint8_t what, const uint8_t where, const uint32_t from, const Siege & town, const bool around )
    {
        memset( this, 0, sizeof *this );
        side[0] = l;
        side[1] = r;
        ground = what;
        field = where || what < 8 ? where : uint8_t( FIELD_SHIP );
        for ( FightSide & k : side ) {
            for ( const auto & school : { std::pair( FIELD_ROCKS, EARTH_MAGIC ), std::pair( FIELD_LUCID, WATER_MAGIC ), std::pair( FIELD_FIERY, FIRE_MAGIC ), std::pair( FIELD_CLOUDS, AIR_MAGIC ) } )
                if ( field == FIELD_MAGIC || field == school.first )
                    k.can[school.second] = 3;
            if ( field == FIELD_CURSED ) {
                k.noMorale = k.noLuck = true;
                k.ceiling = 1;
            }
        }
        seed = from ? from : 1;
        now = winner = -1;
        last = 1;
        /* the original's places, by how many stacks there are */
        static const uint8_t rows[7][7] = { { 5 }, { 2, 8 }, { 2, 5, 8 }, { 0, 4, 6, 10 }, { 0, 2, 5, 8, 10 }, { 0, 2, 4, 6, 8, 10 }, { 0, 2, 4, 5, 6, 8, 10 } };
        static const uint8_t beside[5][5] = { { 5 }, { 4, 6 }, { 4, 5, 6 }, { 2, 4, 6, 8 }, { 2, 4, 5, 6, 8 } }; /* tight; more stacks are the same */
        for ( int s = 0; s < 2; ++s ) {
            int n = 0, k = 0;
            for ( const Force & a : side[s].army )
                n += a.who < CREATURES && a.many;
            for ( int i = 0; i < ARMY; ++i ) {
                const Force & a = side[s].army[i];
                if ( a.who >= CREATURES || !a.many )
                    continue;
                const Creature & c = worldCreature( a.who );
                Fighter & t = f[count++];
                t.who = a.who;
                t.many = t.was = a.many;
                t.side = static_cast<uint8_t>( s );
                t.hp = static_cast<int16_t>( full( count - 1 ) );
                t.slot = static_cast<uint8_t>( i );
                t.shots = static_cast<uint8_t>( std::min<int>( c.shots, 255 ) );
                t.casts = beastCasts( a.who );
                const int wide = ( NATURES[a.who].does & WIDE ) != 0;
                if ( around ) { /* the game's places for the banks of creatures; after VCMI */
                    static const uint8_t cells[2][ARMY] = { { 57, 61, 90, 93, 96, 125, 129 }, { 15, 185, 171, 1, 100, 87, 8 } };
                    const int h = cells[s][k++];
                    t.at = static_cast<uint8_t>( s && h % HEX_COLS == 15 ? h - wide : h );
                }
                else
                    t.at = static_cast<uint8_t>( ( side[s].tight && n <= 5 ? beside[n - 1][k++] : rows[n - 1][k++] ) * HEX_COLS + ( s ? 15 - wide : 1 + wide ) );
            }
            const int machines = side[s].machines << 1 | ( town.fort && !s ? 1 : 0 );
            for ( int k = 0; k < MACHINES; ++k ) {
                if ( !( machines >> k & 1 ) || ( s && town.fort && CATAPULT + k == BALLISTA ) )
                    continue;
                const Creature & c = worldCreature( CATAPULT + k );
                Fighter & t = f[count++];
                t.who = static_cast<uint16_t>( CATAPULT + k );
                t.many = t.was = 1;
                t.hp = static_cast<int16_t>( c.hp );
                t.side = static_cast<uint8_t>( s );
                t.slot = NO_HEX;
                t.shots = static_cast<uint8_t>( c.shots );
                t.at = MACHINE_HEX[s][k];
                t.guest = true;
            }
            morale[s] = static_cast<int8_t>( armyMorale( side[s].army, side[s].company ) + side[s].can[LEADERSHIP] + side[s].cheer );
        }
        siege = town;
        /* who knows more of tactics places his stacks first */
        const auto start = [&] {
            const int a = around ? 0 : side[0].can[TACTICS], b = around ? 0 : side[1].can[TACTICS];
            if ( over() )
                return;
            if ( a == b )
                return open();
            arranging = static_cast<uint8_t>( 1 + 2 * std::abs( a - b ) );
            for ( now = 0; f[now].side != ( a < b ); )
                ++now;
            reach();
        };
        if ( siege.fort ) {
            for ( int p = 0; p < PARTS; ++p )
                wall[p] = wallFull( p );
            for ( const int h : { 12, 45, 62, 112, 147, 165, 29, 78, 130, 182 } )
                blocked[h] = true;
            if ( siege.fort > 1 && SIEGES[siege.type].mines )
                for ( const uint8_t h : { 11, 28, 44, 61, 77, 111, 129, 146, 164, 181 } )
                    spot[spots++] = { LAND_MINE, h, 1, { h }, 255, TOWN_MINE, 1 };
            start();
            return;
        }
        if ( field == FIELD_SHIPS ) /* the water between them */
            for ( const uint8_t h : { 6, 7, 8, 9, 24, 25, 26, 58, 59, 60, 75, 76, 77, 92, 93, 94, 109, 110, 111, 126, 127, 128, 159, 160, 161, 162, 163, 176, 177, 178, 179, 180 } )
                blocked[h] = true;
        if ( around || field == FIELD_SHIPS ) {
            start();
            return;
        }
        /* a cliff now and then, then stones till enough of the field is taken */
        int want = 5 + roll( 8 );
        const uint32_t bit = 1u << ( field ? 7 + field : ground );
        const auto kindOf = [&]( const bool whole ) {
            int n = 0, pick;
            for ( int i = 0; i < OBSTACLE_KINDS; ++i )
                n += OBSTACLES[i].where & bit && OBSTACLES[i].whole == whole;
            if ( !n )
                return -1;
            pick = roll( n );
            for ( int i = 0; i < OBSTACLE_KINDS; ++i )
                if ( OBSTACLES[i].where & bit && OBSTACLES[i].whole == whole && !pick-- )
                    return i;
            return -1;
        };
        const auto place = [&]( const int kind, const int pos ) {
            const Obstacle & o = OBSTACLES[kind];
            uint8_t hex[32];
            for ( int i = 0; i < o.tiles; ++i ) {
                int h = OBSTACLE_TILES[o.first + i];
                if ( !o.whole ) {
                    h += pos;
                    if ( pos / HEX_COLS & 1 && !( h / HEX_COLS & 1 ) )
                        --h;
                }
                if ( h < 0 || h >= HEXES || blocked[h] || ( !o.whole && ( h % HEX_COLS <= 2 || h % HEX_COLS >= 14 ) ) )
                    return false;
                hex[i] = static_cast<uint8_t>( h );
            }
            for ( int i = 0; i < o.tiles; ++i )
                blocked[hex[i]] = true;
            stone[stones++] = { static_cast<uint8_t>( kind ), static_cast<uint8_t>( pos ), false };
            want -= o.whole ? o.tiles / 2 : o.tiles;
            return true;
        };
        if ( roll( 100 ) < 40 ) {
            const int k = kindOf( true );
            if ( k >= 0 )
                place( k, 0 );
        }
        for ( int tries = 0; want > 0 && tries < 200 && stones < 12; ++tries ) {
            const int k = kindOf( false ), pos = 18 + roll( 151 );
            if ( k < 0 )
                break;
            const Obstacle & o = OBSTACLES[k];
            if ( o.h < pos / HEX_COLS && pos % HEX_COLS && pos % HEX_COLS + o.w <= 15 )
                place( k, pos );
        }
        for ( int i = 0; i < count; ++i ) /* a cliff does not reach them, but were it so */
            for ( const int h : { static_cast<int>( f[i].at ), tail( i ) } )
                if ( h >= 0 )
                    blocked[h] = false;
        start();
    }

    void Fight::newRound()
    {
        ++round;
        cast[0] = cast[1] = false;
        if ( round > 1 )
            fade();
        for ( int i = 0; i < count; ++i ) {
            const uint32_t does = nature( i ).does;
            f[i].waited = f[i].acted = f[i].cheered = false;
            f[i].answers = static_cast<uint8_t>( does & ANSWERS_ALL ? HERE_ALL : ( does & ANSWERS_TWICE ? 2 : machine( i ) ? 0 : 1 ) + effect( i, COUNTERSTRIKE ) );
        }
        add( TOLD_ROUND, -1, -1, 0, 0, round );
        machines();
    }

    int Fight::next( const bool * acted, const bool * waited, const uint8_t before ) const
    {
        for ( int late = 0; late < 2; ++late ) {
            int best = -1;
            for ( int i = 0; i < count; ++i ) {
                if ( !f[i].many || acted[i] || waited[i] != ( late == 1 ) || f[i].who == CATAPULT || f[i].who == CART )
                    continue;
                if ( best >= 0 ) {
                    const int a = speed( i ), b = speed( best );
                    /* of equals the side goes that did not go last */
                    const bool sooner = a != b ? ( late ? a < b : a > b ) : f[i].side != f[best].side && f[best].side == before;
                    if ( !sooner )
                        continue;
                }
                best = i;
            }
            if ( best >= 0 )
                return best;
        }
        return -1;
    }

    int Fight::order( uint8_t * to, const int most ) const
    {
        bool acted[FIGHTERS], waited[FIGHTERS];
        for ( int i = 0; i < count; ++i ) {
            acted[i] = f[i].acted;
            waited[i] = f[i].waited;
        }
        uint8_t before = last;
        int n = 0;
        if ( now >= 0 && n < most ) {
            to[n++] = static_cast<uint8_t>( now );
            acted[now] = true;
            before = f[now].side;
        }
        for ( int rounds = 0; n < most && rounds < 8; ) {
            const int i = next( acted, waited, before );
            if ( i < 0 ) {
                memset( acted, 0, sizeof acted );
                memset( waited, 0, sizeof waited );
                ++rounds;
                continue;
            }
            to[n++] = static_cast<uint8_t>( i );
            acted[i] = true;
            before = f[i].side;
        }
        return n;
    }

    bool Fight::over()
    {
        const int a = left( 0 ), b = left( 1 );
        if ( a && b )
            return false;
        if ( winner < 0 ) {
            winner = a ? 0 : 1;
            now = -1;
            add( TOLD_OVER, -1, -1, 0, 0, winner );
        }
        return true;
    }

    /* to the next one that can do something */
    void Fight::advance()
    {
        now = -1;
        while ( !over() && !aiming() ) {
            bool acted[FIGHTERS], waited[FIGHTERS];
            for ( int i = 0; i < count; ++i ) {
                acted[i] = f[i].acted;
                waited[i] = f[i].waited;
            }
            const int i = next( acted, waited, last );
            if ( i < 0 ) {
                newRound();
                continue;
            }
            Fighter & t = f[i];
            last = t.side;
            const uint32_t does = nature( i ).does;
            if ( still( i ) ) {
                t.acted = true;
                continue;
            }
            if ( !t.waited ) {
                t.defends = false;
                const int heals = std::max<int>( does & REGENERATES ? 50 : 0, does & ( UNDEAD | LIFELESS ) || machine( i ) ? 0 : side[t.side].heals ), whole = full( i );
                if ( heals && t.hp < whole ) {
                    const int by = std::min( heals, whole - t.hp );
                    t.hp = static_cast<int16_t>( t.hp + by );
                    add( TOLD_HEAL, i, -1, 0, 0, by );
                }
            }
            if ( machine( i ) ) { /* a tent without the wounded, a ballista without shots */
                now = i;
                bool any = false;
                for ( int j = 0; j < count; ++j )
                    any |= t.who == TENT ? canHeal( j ) : canShoot( i );
                now = -1;
                if ( !any ) {
                    t.acted = true;
                    continue;
                }
            }
            if ( !t.waited && !wakes( i ) ) {
                t.acted = true;
                continue;
            }
            const int spirit = spirits( i );
            if ( spirit < 0 && !t.waited && roll( 24 ) < -2 * spirit ) {
                t.acted = true;
                add( TOLD_FREEZE, i, -1, 0, 0 );
                continue;
            }
            now = i;
            break;
        }
        reach();
    }

    /* what the blow of i does to j, in hundredths of its dice */
    int Fight::percent( const int i, const int j, const bool shot, const int walked, const int more ) const
    {
        const Nature & a = nature( i );
        const auto home = [&]( const int k ) {
            const int t = townOf( f[k].who );
            return t < 9 && HOME[t] == ground ? 1 : 0;
        };
        const int attack = strength( i, j, shot ) + home( i );
        int defense = guard( j ) + home( j );
        if ( under( j, FRENZY ) )
            defense = 0;
        if ( f[j].defends )
            defense += std::max( 1, defense / 5 );
        defense -= defense * a.cut / 100;
        static const uint8_t archery[4] = { 0, 10, 25, 50 };
        const FightSide & mine = side[f[i].side];
        double up = 1 + ( shot ? mine.more( ARCHERY, archery[mine.can[ARCHERY]] ) + ( mine.can[ARCHERY] ? mine.shooting : 0 ) : mine.more( OFFENSE, 10 * mine.can[OFFENSE] ) ) / 100.0;
        double down = 1 - std::min( side[f[j].side].more( ARMORER, 5 * side[f[j].side].can[ARMORER] ), 95 ) / 100.0;
        if ( under( i, BLESS ) && f[i].artful >> ( BLESS - SHIELD ) & 1 )
            up += 0.03 * mine.level / std::max<int>( a.level, 1 );
        if ( attack > defense )
            up += std::min( 0.05 * ( attack - defense ), 3.0 );
        else
            down *= 1 - std::min( 0.025 * ( defense - attack ), 0.7 );
        if ( a.does & JOUSTS && !shot && !( nature( j ).does & STANDS_CHARGE ) )
            up += 0.05 * walked;
        up += more;
        int hate = 0;
        if ( hates( f[i].who, f[j].who, hate ) )
            up += hate / 100.0;
        if ( shot ? farAway( i, j ) : ( a.does & SHOOTS ) && !( a.does & GOOD_HANDS ) )
            down /= 2;
        if ( shot && walled( i, j ) )
            down /= 2;
        if ( ill( j, STONE_GAZE ) )
            down /= 2;
        if ( const int wall = shot ? AIR_SHIELD : SHIELD; under( j, wall ) )
            down *= effect( j, wall ) / 100.0;
        if ( shot && under( i, FORGETFULNESS ) )
            down /= 2;
        if ( under( i, BLIND ) ) /* it answers a blow */
            down *= effect( i, BLIND ) / 100.0;
        return static_cast<int>( up * down * 10000 + 0.5 );
    }

    void Fight::guess( const int i, const int j, const bool shot, const int walked, int & low, int & high ) const
    {
        const int64_t p = percent( i, j, shot, walked, 0 );
        dicesOf( i, low, high );
        low = static_cast<int>( std::max<int64_t>( 1, p * low * f[i].many / 10000 ) );
        high = static_cast<int>( std::max<int64_t>( 1, p * high * f[i].many / 10000 ) );
    }

    /* gives how many died */
    int Fight::hurt( const int j, const int damage )
    {
        Fighter & t = f[j];
        const int full = this->full( j );
        const int64_t life = int64_t( t.many - 1 ) * full + t.hp - damage;
        const int before = t.many;
        if ( damage > 0 )
            t.turns[BLIND - SHIELD] = t.ill[STONE_GAZE - STONE_GAZE] = t.ill[PARALYZE - STONE_GAZE] = 0; /* its eyes are open */
        if ( life <= 0 || t.stays )
            t.many = 0, t.hp = 0;
        else {
            t.many = static_cast<uint16_t>( ( life + full - 1 ) / full );
            t.hp = static_cast<int16_t>( life - int64_t( t.many - 1 ) * full );
        }
        t.risen = std::min( t.risen, t.many );
        return before - t.many;
    }

    void Fight::strike( const int i, const int j, const bool shot, const int hex, const int walked )
    {
        const Nature & a = nature( i );
        /* who is hurt beside the one it is meant for */
        uint32_t all = 1u << j;
        if ( shot && a.does & CLOUD ) {
            for ( int d = 0; d < 6; ++d ) {
                const int h = hexNear( hex, d ), k = h < 0 ? -1 : at( h );
                if ( k >= 0 && k != i )
                    all |= 1u << k;
            }
            if ( a.does & UNDEAD ) /* a cloud of death */
                for ( int k = 0; k < count; ++k )
                    if ( k != j && nature( k ).does & UNDEAD )
                        all &= ~( 1u << k );
        }
        if ( !shot && a.does & ( ALL_AROUND | THREE_HEADS | BREATH ) ) {
            const int mine[2] = { f[i].at, tail( i ) };
            for ( const int m : mine )
                for ( int d = 0; d < 6 && m >= 0; ++d ) {
                    const int h = hexNear( m, d ), k = h < 0 ? -1 : at( h );
                    if ( a.does & ALL_AROUND ) {
                        if ( k >= 0 && foe( i, k ) )
                            all |= 1u << k;
                        continue;
                    }
                    if ( h != hex )
                        continue;
                    const int more[2] = { a.does & BREATH ? hexNear( h, d ) : hexNear( m, ( d + 1 ) % 6 ), a.does & BREATH ? -1 : hexNear( m, ( d + 5 ) % 6 ) };
                    for ( const int o : more ) {
                        const int q = o < 0 ? -1 : at( o );
                        if ( q >= 0 && q != i && ( a.does & BREATH || foe( i, q ) ) )
                            all |= 1u << q;
                    }
                }
        }
        int more = 0;
        const int fortune = chance( i );
        if ( fortune > 0 && roll( 24 ) < fortune ) {
            ++more;
            add( TOLD_LUCK, i, -1, 0, 0 );
        }
        static const uint8_t artillery[4] = { 0, 50, 75, 100 };
        const int deadly = f[i].who == BALLISTA ? artillery[side[f[i].side].can[ARTILLERY]] : a.does & DEATH_BLOW ? 20 : 0;
        if ( deadly && roll( 100 ) < deadly ) {
            ++more;
            add( TOLD_DEATH_BLOW, i, -1, 0, 0 );
        }
        add( shot ? TOLD_SHOOT : TOLD_STRIKE, i, j, f[i].at, hex );
        int drained = 0, met = 0, low, high;
        dicesOf( i, low, high );
        for ( int pass = 0; pass < 2; ++pass ) /* the one it is meant for first */
            for ( int k = 0; k < count; ++k ) {
                if ( !( all >> k & 1 ) || ( k == j ) == ( pass == 1 ) || !f[k].many )
                    continue;
                const int n = std::min<int>( f[i].many, 10 );
                int64_t sum = 0;
                for ( int r = 0; r < n; ++r )
                    sum += low + roll( high - low + 1 );
                sum = sum * f[i].many / n * percent( i, k, shot, walked, more ) / 10000;
                const int life = ( f[k].many - 1 ) * full( k ) + f[k].hp;
                const int damage = static_cast<int>( std::max<int64_t>( 1, std::min<int64_t>( sum, 9999999 ) ) );
                const int killed = hurt( k, damage );
                add( TOLD_HURT, i, k, f[i].at, f[k].at, damage, killed );
                if ( !( nature( k ).does & ( UNDEAD | LIFELESS ) ) )
                    drained += std::min( damage, life );
                if ( k == j )
                    met = std::min( damage, life );
            }
        const int shield = std::max( effect( j, FIRE_SHIELD ), f[j].who == 53 ? 20 : 0 ); /* the efreet sultans have one of their own */
        if ( !shot && met && shield && f[i].many && !( nature( i ).ward & NO_FIRE ) )
            damage( j, i, std::max( 1, met * shield / 100 * ( nature( i ).ward & OF_WATER ? 2 : 1 ) ) );
        if ( a.does & DRAINS && drained && f[i].many ) {
            Fighter & t = f[i];
            const int whole = full( i );
            const int64_t life = std::min( int64_t( t.many - 1 ) * whole + t.hp + drained, int64_t( t.was ) * whole );
            const int before = t.many, had = ( t.many - 1 ) * whole + t.hp;
            t.many = static_cast<uint16_t>( ( life + whole - 1 ) / whole );
            t.hp = static_cast<int16_t>( life - int64_t( t.many - 1 ) * whole );
            if ( life > had )
                add( TOLD_DRAIN, i, -1, 0, 0, static_cast<int>( life - had ), t.many - before );
        }
        afterwards( i, j, shot );
        if ( a.does & STARES && f[i].many && f[j].many && !( nature( j ).does & ( UNDEAD | LIFELESS ) ) ) {
            int dead = 0;
            for ( int r = 0; r < f[i].many && r < 2000; ++r )
                dead += roll( 10 ) == 0;
            dead = std::min( { dead, ( f[i].many + 9 ) / 10, static_cast<int>( f[j].many ) } );
            if ( dead ) {
                f[j].many = static_cast<uint16_t>( f[j].many - dead );
                f[j].risen = std::min( f[j].risen, f[j].many );
                if ( !f[j].many )
                    f[j].hp = 0;
                add( TOLD_STARE, i, j, f[i].at, f[j].at, 0, dead );
            }
        }
    }

    void Fight::go( const int i, const int to )
    {
        if ( to == f[i].at )
            return;
        if ( nature( i ).does & FLIES ) {
            const int from = f[i].at;
            f[i].at = static_cast<uint8_t>( to );
            add( TOLD_FLY, i, -1, from, to );
            trap( i, from );
            return;
        }
        uint8_t way[HEXES];
        int n = 0;
        for ( int h = to; h != f[i].at && n < HEXES; h = by[h] )
            way[n++] = static_cast<uint8_t>( h );
        while ( n-- ) {
            const int from = f[i].at;
            f[i].at = way[n];
            add( TOLD_WALK, i, -1, from, way[n] );
            if ( trap( i, from ) )
                return;
        }
    }

    bool Fight::act( const Order & o )
    {
        if ( arranging && now >= 0 ) {
            const int j = o.what == DO_PICK && o.target < HEXES ? at( o.target ) : -1;
            if ( o.what == DO_START ) {
                arranging = 0;
                now = -1;
                open();
                return true;
            }
            if ( j >= 0 && f[j].side == f[now].side && !machine( j ) )
                now = j;
            else if ( o.what == DO_MOVE && hexField( o.to ) && o.to != f[now].at && canGo( o.to ) )
                go( now, o.to );
            else
                return false;
            reach();
            return true;
        }
        if ( aiming() ) {
            int part = -1;
            for ( int p = 0; p < PARTS && o.what == DO_BREAK; ++p )
                if ( PART_HEX[p] == o.target && wall[p] )
                    part = p;
            if ( part < 0 )
                return false;
            --stonesLeft;
            for ( int i = 0; i < count; ++i )
                if ( f[i].who == CATAPULT )
                    throwAt( i, part );
            bool more = false;
            for ( const uint8_t w : wall )
                more |= w != 0;
            if ( !more )
                stonesLeft = 0;
            if ( !stonesLeft )
                advance();
            return true;
        }
        if ( now < 0 )
            return false;
        const int i = now;
        Fighter & t = f[i];
        const uint32_t does = nature( i ).does;
        bool still = false;
        switch ( o.what ) {
        case DO_WAIT:
            if ( t.waited || machine( i ) )
                return false;
            t.waited = still = true;
            add( TOLD_WAIT, i, -1, 0, 0 );
            if ( wet( i, t.at ) || ( tail( i ) >= 0 && wet( i, tail( i ) ) ) )
                soak( i );
            break;
        case DO_DEFEND:
            t.defends = t.acted = still = true;
            add( TOLD_DEFEND, i, -1, 0, 0 );
            if ( wet( i, t.at ) || ( tail( i ) >= 0 && wet( i, tail( i ) ) ) )
                soak( i );
            break;
        case DO_BREAK: {
            int part = -1;
            for ( int p = 0; p < PARTS; ++p )
                if ( PART_HEX[p] == o.target && wall[p] )
                    part = p;
            if ( part < 0 || !canBreak( i ) )
                return false;
            t.acted = true;
            for ( int n = 0; n < ( does & BREAKS_MORE ? 2 : 1 ); ++n )
                throwAt( i, part );
            break;
        }
        case DO_HEAL: {
            static const uint8_t most[4] = { 25, 50, 75, 100 };
            const int j = hexField( o.target ) ? at( o.target ) : -1, skill = side[t.side].can[FIRST_AID];
            if ( j < 0 || !canHeal( j ) )
                return false;
            t.acted = true;
            const int life = std::min( skill ? side[t.side].more( FIRST_AID, most[skill] ) : 1 + roll( most[0] ), full( j ) - f[j].hp );
            f[j].hp = static_cast<int16_t>( f[j].hp + life );
            add( TOLD_TENT, i, j, t.at, f[j].at, life );
            break;
        }
        case DO_TRICK:
            if ( !canTrick( o.target ) )
                return false;
            t.acted = true;
            trick( o.target );
            break;
        case DO_PICK:
        case DO_START:
            return false;
        case DO_MOVE:
            if ( !hexField( o.to ) || o.to == t.at || !canGo( o.to ) )
                return false;
            t.acted = true;
            go( i, o.to );
            break;
        case DO_SHOOT: {
            const int j = hexField( o.target ) ? at( o.target ) : -1;
            if ( j < 0 || !foe( i, j ) || !canShoot( i ) )
                return false;
            t.acted = true;
            for ( int n = 0; n < ( does & TWICE || ( t.who == BALLISTA && side[t.side].can[ARTILLERY] ) ? 2 : 1 ) && f[j].many && t.many && ( t.shots || fed( i ) ); ++n ) {
                if ( !fed( i ) )
                    --t.shots;
                strike( i, j, true, o.target, 0 );
            }
            t.turns[FRENZY - SHIELD] = t.turns[BERSERK - SHIELD] = 0;
            break;
        }
        case DO_STRIKE: {
            if ( !canStrike( o.to, o.target ) )
                return false;
            const int j = at( o.target ), from = t.at, walked = far[o.to];
            t.acted = true;
            const bool blind = under( j, BLIND ), stone = this->still( j ) && !blind;
            const int half = effect( j, BLIND );
            go( i, o.to );
            if ( !t.many || t.at != o.to ) /* something of magic was in the way */
                break;
            /* the hexes that touch: the one that was pointed at, if it does */
            int hex = o.target, mine = t.at;
            const int a[2] = { t.at, tail( i ) }, b[3] = { o.target, f[j].at, tail( j ) };
            for ( int y = 2; y >= 0; --y )
                for ( int x = 1; x >= 0; --x )
                    if ( a[x] >= 0 && b[y] >= 0 && hexFar( a[x], b[y] ) == 1 )
                        hex = b[y], mine = a[x];
            for ( int n = 0; n < ( does & TWICE ? 2 : 1 ) && f[j].many && t.many; ++n ) {
                strike( i, j, false, hex, walked );
                if ( !n && f[j].many && t.many && f[j].answers && !( does & NO_ANSWER ) && ( !blind || half ) && !stone && !this->still( j ) ) {
                    if ( f[j].answers != HERE_ALL )
                        --f[j].answers;
                    f[j].turns[BLIND - SHIELD] = blind; /* for this one yet */
                    strike( j, i, false, mine, 0 );
                    f[j].turns[BLIND - SHIELD] = 0;
                }
            }
            t.turns[FRENZY - SHIELD] = t.turns[BERSERK - SHIELD] = 0;
            if ( does & RETURNS && t.many && from != t.at && !over() ) {
                const int back = t.at;
                t.at = static_cast<uint8_t>( from );
                add( TOLD_FLY, i, -1, back, from );
            }
            break;
        }
        }
        if ( over() )
            return true;
        const int spirit = spirits( i );
        if ( !still && t.many && !this->still( i ) && !t.cheered && spirit > 0 && roll( 24 ) < spirit ) {
            t.cheered = true;
            add( TOLD_MORALE, i, -1, 0, 0 );
            reach();
            return true;
        }
        advance();
        return true;
    }

    void Fight::slay( const int whose )
    {
        if ( winner >= 0 )
            return;
        arranging = stonesLeft = 0;
        for ( int i = 0; i < count; ++i )
            if ( f[i].side == whose && f[i].many ) {
                const int gone = f[i].many;
                f[i].many = f[i].risen = 0;
                f[i].hp = 0;
                add( TOLD_HURT, -1, i, f[i].at, f[i].at, 0, gone );
            }
        over();
    }

    void Fight::flee( const int who, const bool forGold )
    {
        if ( winner >= 0 || !canFlee( who ) )
            return;
        fled = true;
        sold = forGold;
        winner = !who;
        now = -1;
        add( TOLD_OVER, -1, -1, 0, 0, winner );
    }

    Order Fight::think() const
    {
        if ( aiming() ) /* a way in first: the walls, those damaged already before the others */
            for ( const int full : { 1, 2, 3 } )
                for ( int p = 0; p < PARTS; ++p )
                    if ( wall[p] && wall[p] <= full && ( p <= WALL_LOWER || !( wall[0] | wall[1] | wall[2] | wall[3] ) ) )
                        return { DO_BREAK, 0, PART_HEX[p] };
        const Fighter & t = f[now];
        const uint32_t does = nature( now ).does;
        if ( arranging )
            return { DO_START, 0, 0 };
        if ( t.who == TENT ) { /* the worst wounds */
            int worst = -1;
            const auto hurts = [&]( const int j ) { return full( j ) - f[j].hp; };
            for ( int j = 0; j < count; ++j )
                if ( canHeal( j ) && ( worst < 0 || hurts( j ) > hurts( worst ) ) )
                    worst = j;
            return { worst < 0 ? DO_DEFEND : DO_HEAL, t.at, worst < 0 ? static_cast<uint8_t>( NO_HEX ) : f[worst].at };
        }
        /* how much of the enemy a blow is worth */
        const auto worth = [&]( const int i, const int j, const bool shot, const int walked, const int many ) {
            const Creature & d = worldCreature( f[j].who );
            int low, high;
            dicesOf( i, low, high );
            const double hit = percent( i, j, shot, walked, 0 ) / 10000.0 * ( low + high ) / 2 * many;
            const double life = double( f[j].many - 1 ) * full( j ) + f[j].hp;
            return std::min( hit, life ) / full( j ) * d.value * ( hit >= life ? 1.2 : 1 );
        };
        Order best = { DO_DEFEND, t.at, NO_HEX };
        double most = -1e30;
        const bool mad = under( now, BERSERK ); /* whoever is the nearest */
        Order dream = best;
        const double wish = mad ? 0 : dreams( dream );
        if ( canShoot( now ) ) {
            for ( int j = 0; j < count; ++j ) {
                if ( !f[j].many || !foe( now, j ) )
                    continue;
                double v = worth( now, j, true, 0, t.many );
                if ( nature( j ).does & SHOOTS && f[j].shots )
                    v *= 1.25;
                if ( mad )
                    v = -hexFar( t.at, f[j].at );
                if ( v > most ) {
                    most = v;
                    best = { DO_SHOOT, t.at, f[j].at };
                }
            }
            return wish > 0 && wish > most ? dream : best;
        }
        for ( int j = 0; j < count; ++j ) {
            if ( !f[j].many || !foe( now, j ) )
                continue;
            for ( int h = 0; h < HEXES; ++h ) {
                if ( !hexField( h ) || !canGo( h ) || !beside( *this, now, h, j ) )
                    continue;
                double v = worth( now, j, false, far[h], t.many );
                if ( nature( j ).does & SHOOTS && f[j].shots )
                    v *= 1.25;
                if ( !( does & NO_ANSWER ) && f[j].answers ) {
                    int low, high;
                    dicesOf( now, low, high );
                    const double hit = percent( now, j, false, far[h], 0 ) / 10000.0 * ( low + high ) / 2 * t.many;
                    const int alive = static_cast<int>( std::max( 0.0, f[j].many - hit / full( j ) ) );
                    if ( alive )
                        v -= worth( j, now, false, 0, alive ) * 0.6;
                }
                v -= far[h] * 0.01; /* the nearest of equal ones */
                if ( h != t.at && ( wet( now, h ) || ( tail( now, h ) >= 0 && wet( now, tail( now, h ) ) ) ) )
                    v -= std::min<double>( t.many, double( SIEGES[siege.type].hurts ) / worldCreature( t.who ).hp ) * worldCreature( t.who ).value;
                if ( mad )
                    v = -hexFar( t.at, f[j].at ) - far[h] * 0.01;
                if ( v > most ) {
                    most = v;
                    best = { DO_STRIKE, static_cast<uint8_t>( h ), f[j].at };
                }
            }
        }
        if ( best.what == DO_STRIKE || wish > 0 )
            return wish > 0 && wish > most ? dream : best;
        if ( siege.fort && !mad )
            return march( best );
        /* nobody is near enough: towards the nearest one */
        int to = -1, way = 1000;
        const bool flies = ( does & FLIES ) != 0;
        for ( int h = 0; h < HEXES; ++h ) {
            if ( far[h] == FAR || !hexField( h ) || ( flies && !canGo( h ) ) )
                continue;
            for ( int j = 0; j < count; ++j ) {
                if ( !f[j].many || !foe( now, j ) )
                    continue;
                const int d = flies ? hexFar( h, f[j].at ) * 2 : beside( *this, now, h, j ) ? far[h] : hexFar( h, f[j].at ) * 20 + far[h];
                if ( d < way ) {
                    way = d;
                    to = h;
                }
            }
        }
        while ( to >= 0 && !flies && !canGo( to ) )
            to = by[to];
        if ( to >= 0 && to != t.at )
            return { DO_MOVE, static_cast<uint8_t>( to ), NO_HEX };
        return best;
    }

    /* in a siege, when there is nobody to strike: the defenders wait within, but not for ever: an ammo cart may feed the shooters
     * before the walls, and a tent heal those whom they hit; the others look for the whole way, through the moat too;
     * without one they come near the walls, but not into the water */
    Order Fight::march( const Order & otherwise ) const
    {
        constexpr int PATIENCE = 15; /* rounds */
        const Fighter & t = f[now];
        const bool flies = ( nature( now ).does & FLIES ) != 0;
        if ( t.side && !outside( t.at ) && round <= PATIENCE )
            return otherwise;
        const auto water = [&]( const int h ) {
            const int b = tail( now, h );
            return wet( now, h ) || ( b >= 0 && wet( now, b ) );
        };
        const auto near = [&]( const int h ) {
            for ( int j = 0; j < count; ++j )
                if ( f[j].many && foe( now, j ) && beside( *this, now, h, j ) )
                    return true;
            return false;
        };
        int to = -1;
        uint8_t from[HEXES];
        if ( !flies ) {
            uint8_t queue[HEXES];
            int head = 0, end = 0;
            memset( from, NO_HEX, sizeof from );
            from[t.at] = t.at;
            queue[end++] = t.at;
            while ( head < end && to < 0 ) {
                const int h = queue[head++];
                if ( near( h ) )
                    to = h;
                for ( int d = 0; d < 6; ++d ) {
                    const int n = hexNear( h, d );
                    if ( n < 0 || from[n] != NO_HEX || !stands( now, n ) )
                        continue;
                    from[n] = static_cast<uint8_t>( h );
                    queue[end++] = static_cast<uint8_t>( n );
                }
            }
            /* the last hex of the way that it can come to today */
            while ( to >= 0 && to != t.at && !canGo( to ) )
                to = from[to];
        }
        if ( to < 0 ) {
            int way = 100000;
            for ( int h = 0; h < HEXES; ++h )
                if ( hexField( h ) && far[h] != FAR && canGo( h ) && !water( h ) )
                    for ( int j = 0; j < count; ++j )
                        if ( f[j].many && foe( now, j ) )
                            if ( const int d = hexFar( h, f[j].at ) * 20 + far[h]; d < way ) {
                                way = d;
                                to = h;
                            }
        }
        if ( to < 0 || to == t.at )
            return otherwise;
        return { DO_MOVE, static_cast<uint8_t>( to ), NO_HEX };
    }
}
