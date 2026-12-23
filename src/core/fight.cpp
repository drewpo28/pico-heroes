/*
 * pico-heroes3 - see fight.h
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "fight.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace h3
{
#include "battle.inc"

    namespace
    {
        constexpr uint8_t FAR = 255;
        /* the ground a town's creatures are at home on */
        constexpr uint8_t HOME[9] = { 2, 2, 3, 7, 0, 6, 5, 4, 2 };

        int townOf( const int who ) /* 9: nobody's */
        {
            return who < 112 ? who / 14 : who <= 131 && who != 116 && who != 117 ? 8 : 9;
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
        }
        return true;
    }

    int Fight::speed( const int i ) const
    {
        const int home = townOf( f[i].who );
        const int n = worldCreature( f[i].who ).speed + ( home < 9 && HOME[home] == ground ) + effect( i, HASTE ) + effect( i, PRAYER );
        return under( i, SLOW ) ? std::max( 1, n * effect( i, SLOW ) / 100 ) : n;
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
        return std::max( -3, std::min( 3, n + angel - fear ) );
    }

    int Fight::left( const int s ) const
    {
        int n = 0;
        for ( int i = 0; i < count; ++i )
            n += f[i].side == s && f[i].many && !f[i].guest;
        return n;
    }

    static bool beside( const Fight & t, const int i, const int hex, const int j )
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
        if ( !( nature( i ).does & SHOOTS ) || !f[i].shots || ( under( i, FORGETFULNESS ) && f[i].grade[FORGETFULNESS - SHIELD] > 1 ) )
            return false;
        for ( int j = 0; j < count; ++j )
            if ( f[j].many && foe( i, j ) && beside( *this, i, f[i].at, j ) )
                return false;
        return true;
    }

    bool Fight::canStrike( const int from, const int target ) const
    {
        const int j = hexField( target ) ? at( target ) : -1;
        return now >= 0 && j >= 0 && foe( now, j ) && hexField( from ) && canGo( from ) && beside( *this, now, from, j );
    }

    bool Fight::farAway( const int i, const int j ) const
    {
        const int t = tail( j );
        return !( nature( i ).does & FAR_SHOT ) && hexFar( f[i].at, f[j].at ) > 10 && ( t < 0 || hexFar( f[i].at, t ) > 10 );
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

    void Fight::begin( const FightSide & l, const FightSide & r, const uint8_t what, const bool beach, const uint32_t from )
    {
        memset( this, 0, sizeof *this );
        side[0] = l;
        side[1] = r;
        ground = what;
        shore = beach;
        seed = from ? from : 1;
        now = winner = -1;
        last = 1;
        /* the original's places, by how many stacks there are */
        static const uint8_t rows[7][7] = { { 5 }, { 2, 8 }, { 2, 5, 8 }, { 0, 4, 6, 10 }, { 0, 2, 5, 8, 10 }, { 0, 2, 4, 6, 8, 10 }, { 0, 2, 4, 5, 6, 8, 10 } };
        for ( int s = 0; s < 2; ++s ) {
            int n = 0, k = 0;
            uint16_t towns = 0;
            for ( const Force & a : side[s].army )
                n += a.who < CREATURES && a.many;
            bool dead = false, alive = false;
            for ( int i = 0; i < ARMY; ++i ) {
                const Force & a = side[s].army[i];
                if ( a.who >= CREATURES || !a.many )
                    continue;
                const Creature & c = worldCreature( a.who );
                Fighter & t = f[count++];
                t.who = a.who;
                t.many = t.was = a.many;
                t.hp = static_cast<int16_t>( c.hp );
                t.side = static_cast<uint8_t>( s );
                t.slot = static_cast<uint8_t>( i );
                t.shots = static_cast<uint8_t>( std::min<int>( c.shots, 255 ) );
                const int wide = ( NATURES[a.who].does & WIDE ) != 0;
                t.at = static_cast<uint8_t>( rows[n - 1][k++] * HEX_COLS + ( s ? 15 - wide : 1 + wide ) );
                const int home = townOf( a.who );
                towns |= static_cast<uint16_t>( 1 << home );
                ( NATURES[a.who].does & UNDEAD ? dead : alive ) = true;
            }
            const int kinds = __builtin_popcount( towns );
            morale[s] = static_cast<int8_t>( kinds == 1 ? 1 : kinds > 2 ? 2 - kinds : 0 );
            if ( dead && alive )
                --morale[s];
        }
        /* a cliff now and then, then stones till enough of the field is taken */
        int want = 5 + roll( 8 );
        const uint16_t bit = static_cast<uint16_t>( shore ? 256 : ground < 8 ? 1 << ground : 512 );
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
        if ( !over() ) {
            newRound();
            advance();
        }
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
            f[i].answers = static_cast<uint8_t>( does & ANSWERS_ALL ? HERE_ALL : ( does & ANSWERS_TWICE ? 2 : 1 ) + effect( i, COUNTERSTRIKE ) );
        }
        add( TOLD_ROUND, -1, -1, 0, 0, round );
    }

    int Fight::next( const bool * acted, const bool * waited, const uint8_t before ) const
    {
        for ( int late = 0; late < 2; ++late ) {
            int best = -1;
            for ( int i = 0; i < count; ++i ) {
                if ( !f[i].many || acted[i] || waited[i] != ( late == 1 ) )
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
        while ( !over() ) {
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
            if ( under( i, BLIND ) ) {
                t.acted = true;
                continue;
            }
            if ( !t.waited ) {
                t.defends = false;
                const int full = worldCreature( t.who ).hp;
                if ( does & REGENERATES && t.hp < full ) {
                    const int by = std::min( 50, full - t.hp );
                    t.hp = static_cast<int16_t>( t.hp + by );
                    add( TOLD_HEAL, i, -1, 0, 0, by );
                }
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
    int Fight::percent( const int i, const int j, const bool shot, const int walked, const bool more ) const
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
        double up = 1, down = 1;
        if ( attack > defense )
            up += std::min( 0.05 * ( attack - defense ), 3.0 );
        else
            down -= std::min( 0.025 * ( defense - attack ), 0.7 );
        if ( a.does & JOUSTS && !shot && !( nature( j ).does & STANDS_CHARGE ) )
            up += 0.05 * walked;
        if ( more )
            up += 1;
        int hate = 0;
        if ( hates( f[i].who, f[j].who, hate ) )
            up += hate / 100.0;
        if ( shot ? farAway( i, j ) : ( a.does & SHOOTS ) && !( a.does & GOOD_HANDS ) )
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
        const int64_t p = percent( i, j, shot, walked, false );
        dicesOf( i, low, high );
        low = static_cast<int>( std::max<int64_t>( 1, p * low * f[i].many / 10000 ) );
        high = static_cast<int>( std::max<int64_t>( 1, p * high * f[i].many / 10000 ) );
    }

    /* gives how many died */
    int Fight::hurt( const int j, const int damage )
    {
        Fighter & t = f[j];
        const int full = worldCreature( t.who ).hp;
        const int64_t life = int64_t( t.many - 1 ) * full + t.hp - damage;
        const int before = t.many;
        if ( damage > 0 )
            t.turns[BLIND - SHIELD] = 0; /* its eyes are open */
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
        const Creature & c = worldCreature( f[i].who );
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
        bool more = false;
        int fortune = std::max<int>( a.luck + effect( i, FORTUNE ) - effect( i, MISFORTUNE ), 0 );
        for ( int k = 0; k < count && fortune; ++k ) /* the devils' enemies have less of it */
            if ( f[k].many && f[k].side != f[i].side && nature( k ).luck < 0 ) {
                --fortune;
                break;
            }
        if ( fortune > 0 && roll( 24 ) < fortune ) {
            more = true;
            add( TOLD_LUCK, i, -1, 0, 0 );
        }
        if ( a.does & DEATH_BLOW && roll( 100 ) < 20 ) {
            more = true;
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
                const int life = ( f[k].many - 1 ) * worldCreature( f[k].who ).hp + f[k].hp;
                const int damage = static_cast<int>( std::max<int64_t>( 1, std::min<int64_t>( sum, 9999999 ) ) );
                const int killed = hurt( k, damage );
                add( TOLD_HURT, i, k, f[i].at, f[k].at, damage, killed );
                if ( !( nature( k ).does & ( UNDEAD | LIFELESS ) ) )
                    drained += std::min( damage, life );
                if ( k == j )
                    met = std::min( damage, life );
            }
        if ( a.does & STARES && f[j].many && !( nature( j ).does & ( UNDEAD | LIFELESS ) ) ) {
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
        if ( a.does & DRAINS && drained ) {
            Fighter & t = f[i];
            const int64_t life = std::min( int64_t( t.many - 1 ) * c.hp + t.hp + drained, int64_t( t.was ) * c.hp );
            const int before = t.many, had = ( t.many - 1 ) * c.hp + t.hp;
            t.many = static_cast<uint16_t>( ( life + c.hp - 1 ) / c.hp );
            t.hp = static_cast<int16_t>( life - int64_t( t.many - 1 ) * c.hp );
            if ( life > had )
                add( TOLD_DRAIN, i, -1, 0, 0, static_cast<int>( life - had ), t.many - before );
        }
        if ( !shot && met && under( j, FIRE_SHIELD ) && f[i].many && !( nature( i ).ward & NO_FIRE ) )
            damage( j, i, std::max( 1, met * effect( j, FIRE_SHIELD ) / 100 * ( nature( i ).ward & OF_WATER ? 2 : 1 ) ) );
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
        if ( now < 0 )
            return false;
        const int i = now;
        Fighter & t = f[i];
        const uint32_t does = nature( i ).does;
        bool still = false;
        switch ( o.what ) {
        case DO_WAIT:
            if ( t.waited )
                return false;
            t.waited = still = true;
            add( TOLD_WAIT, i, -1, 0, 0 );
            break;
        case DO_DEFEND:
            t.defends = t.acted = still = true;
            add( TOLD_DEFEND, i, -1, 0, 0 );
            break;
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
            for ( int n = 0; n < ( does & TWICE ? 2 : 1 ) && f[j].many && t.many && t.shots; ++n ) {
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
            const bool blind = under( j, BLIND );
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
                if ( !n && f[j].many && t.many && f[j].answers && !( does & NO_ANSWER ) && ( !blind || half ) ) {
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
        if ( !still && t.many && !t.cheered && spirit > 0 && roll( 24 ) < spirit ) {
            t.cheered = true;
            add( TOLD_MORALE, i, -1, 0, 0 );
            reach();
            return true;
        }
        advance();
        return true;
    }

    void Fight::flee()
    {
        if ( winner >= 0 )
            return;
        fled = true;
        winner = 1;
        now = -1;
        add( TOLD_OVER, -1, -1, 0, 0, winner );
    }

    Order Fight::think() const
    {
        const Fighter & t = f[now];
        const uint32_t does = nature( now ).does;
        /* how much of the enemy a blow is worth */
        const auto worth = [&]( const int i, const int j, const bool shot, const int walked, const int many ) {
            const Creature & d = worldCreature( f[j].who );
            int low, high;
            dicesOf( i, low, high );
            const double hit = percent( i, j, shot, walked, false ) / 10000.0 * ( low + high ) / 2 * many;
            const double life = double( f[j].many - 1 ) * d.hp + f[j].hp;
            return std::min( hit, life ) / d.hp * d.value * ( hit >= life ? 1.2 : 1 );
        };
        Order best = { DO_DEFEND, t.at, NO_HEX };
        double most = -1e30;
        const bool mad = under( now, BERSERK ); /* whoever is the nearest */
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
            return best;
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
                    const Creature & d = worldCreature( f[j].who );
                    int low, high;
                    dicesOf( now, low, high );
                    const double hit = percent( now, j, false, far[h], false ) / 10000.0 * ( low + high ) / 2 * t.many;
                    const int alive = static_cast<int>( std::max( 0.0, f[j].many - hit / d.hp ) );
                    if ( alive )
                        v -= worth( j, now, false, 0, alive ) * 0.6;
                }
                v -= far[h] * 0.01; /* the nearest of equal ones */
                if ( mad )
                    v = -hexFar( t.at, f[j].at ) - far[h] * 0.01;
                if ( v > most ) {
                    most = v;
                    best = { DO_STRIKE, static_cast<uint8_t>( h ), f[j].at };
                }
            }
        }
        if ( best.what == DO_STRIKE )
            return best;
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
}
