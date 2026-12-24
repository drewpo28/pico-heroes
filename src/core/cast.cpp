/*
 * pico-heroes3 - the hero's spells in a battle: whom they can be cast on and what they do. Their costs, powers and
 * effects are the game's own table's (sptraits.txt); the rules follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstring>

#include "fight.h"

namespace h3
{
    namespace
    {
        enum Way : uint8_t
        {
            WITHOUT,
            SCATTER, /* on free hexes here and there */
            WALL,
            HIT,
            LEAPS, /* from one to the next */
            BURST, /* a hex and those around */
            EVERY,
            LASTS, /* on a stack for some rounds */
            UNDO,
            HEAL,
            RAISE,
            TRADE,
            MOVE,
            CLEAR,
            TWIN,
            SUMMON
        };
        enum Trait : uint8_t /* bits */
        {
            GOOD = 1,
            BAD = 2,
            MASS = 4,   /* an expert casts it on all of them */
            MINDS = 8,  /* not on those without a mind */
            LIVING = 16, /* not on the undead */
            ARCHERS = 32
        };
        struct Magic
        {
            Way way;
            uint8_t traits;
        };
        /* from QUICKSAND on */
        constexpr Magic MAGIC[SPELLS - QUICKSAND] = {
            { SCATTER, 0 }, { SCATTER, 0 }, { WALL, 0 }, { WALL, 0 }, { WITHOUT, 0 },                                                   /* .. earthquake */
            { HIT, BAD }, { HIT, BAD }, { HIT, BAD }, { HIT, BAD }, { LEAPS, BAD },                                                     /* .. chain lightning */
            { BURST, BAD }, { BURST, BAD }, { BURST, BAD }, { BURST, BAD }, { EVERY, BAD }, { EVERY, BAD }, { EVERY, BAD },             /* .. armageddon */
            { LASTS, GOOD | MASS }, { LASTS, GOOD | MASS }, { LASTS, GOOD },                                                            /* the shields */
            { LASTS, GOOD | MASS }, { LASTS, GOOD | MASS }, { LASTS, GOOD | MASS }, { LASTS, GOOD | MASS },                             /* protections */
            { LASTS, GOOD }, { UNDO, GOOD | MASS }, { LASTS, GOOD }, { HEAL, GOOD | MASS },                                             /* .. cure */
            { RAISE, GOOD }, { RAISE, GOOD }, { TRADE, GOOD },                                                                          /* .. sacrifice */
            { LASTS, GOOD | MASS | LIVING }, { LASTS, BAD | MASS | LIVING }, { LASTS, GOOD | MASS }, { LASTS, GOOD | MASS | ARCHERS },  /* .. precision */
            { LASTS, BAD | MASS }, { LASTS, GOOD | MASS }, { LASTS, BAD }, { LASTS, GOOD | MASS },                                      /* .. prayer */
            { LASTS, GOOD | MASS | MINDS }, { LASTS, BAD | MASS | MINDS }, { LASTS, GOOD | MASS }, { LASTS, BAD | MASS },               /* .. misfortune */
            { LASTS, GOOD | MASS }, { LASTS, BAD | MASS }, { LASTS, GOOD }, { LASTS, GOOD | MINDS }, { HIT, BAD },                      /* .. the titans' bolt */
            { LASTS, GOOD | MASS }, { LASTS, BAD | MINDS }, { LASTS, BAD | MINDS }, { LASTS, BAD | MASS | MINDS | ARCHERS }, { LASTS, BAD | MINDS }, /* .. blind */
            { MOVE, GOOD }, { CLEAR, 0 }, { TWIN, GOOD }, { SUMMON, 0 }, { SUMMON, 0 }, { SUMMON, 0 }, { SUMMON, 0 } };
        const Magic & magic( const int id )
        {
            return MAGIC[id - QUICKSAND];
        }
        bool one( const int id, std::initializer_list<int> of )
        {
            return std::find( of.begin(), of.end(), id ) != of.end();
        }
        bool has( const uint8_t * bits, const int i )
        {
            return bits[i / 8] >> i % 8 & 1;
        }
    }

    bool spellLasts( const int id )
    {
        return magic( id ).way == LASTS;
    }
    int spellMood( const int id )
    {
        const uint8_t n = magic( id ).traits;
        return n & GOOD ? 1 : n & BAD ? -1 : 0;
    }

    /* ---- what the spells on them change in a blow ---- */

    void Fight::dicesOf( const int i, int & low, int & high ) const
    {
        const Creature & c = worldCreature( f[i].who );
        low = c.low;
        high = c.high;
        if ( machine( i ) ) { /* the ballista is as strong as its hero */
            low *= side[f[i].side].attack + 1;
            high *= side[f[i].side].attack + 1;
        }
        if ( side[f[i].side].facts().craft == CRAFT_FIXED && gifted( i ) ) {
            low += side[f[i].side].facts().harm;
            high += side[f[i].side].facts().harm;
        }
        if ( under( i, BLESS ) )
            low = high = high + effect( i, BLESS );
        else if ( under( i, CURSE ) )
            low = high = std::max( 1, low - effect( i, CURSE ) );
    }

    int Fight::guard( const int i ) const
    {
        return std::max( 0, worldCreature( f[i].who ).defense + trained( i, 1 ) - ( ill( i, DISEASE ) ? 2 : 0 ) + side[f[i].side].defense + ( dragon( i ) ? side[f[i].side].dragons : 0 ) + effect( i, STONE_SKIN ) + effect( i, PRAYER ) - f[i].rays - ( siege.fort > 1 && ( wet( i, f[i].at ) || ( tail( i ) >= 0 && wet( i, tail( i ) ) ) ) ? 3 : 0 ) );
    }

    int Fight::strength( const int i, const int j, const bool shot ) const
    {
        int n = worldCreature( f[i].who ).attack + trained( i, 0 ) - ( ill( i, DISEASE ) ? 2 : 0 ) + side[f[i].side].attack + ( dragon( i ) ? side[f[i].side].dragons : 0 ) + effect( i, PRAYER ) - effect( i, WEAKNESS ) + effect( i, shot ? PRECISION : BLOODLUST );
        if ( under( i, FRENZY ) )
            n += guard( i ) * effect( i, FRENZY ) / 100;
        if ( under( i, SLAYER ) && nature( j ).king && nature( j ).king - 1 <= f[i].grade[SLAYER - SHIELD] )
            n += effect( i, SLAYER );
        return std::max( 0, n );
    }

    /* ---- the hero ---- */

    int Fight::art( const int i, const int id ) const
    {
        const int level = nature( i ).level;
        return id == SLAYER ? std::max( 5 - level, 0 ) : id == FORTUNE ? 3 - worldSpell( id ).effect[f[i].grade[id - SHIELD]] : id == BLESS ? 0 : level < 3 ? 3 : level < 5 ? 2 : level < 7 ? 1 : 0;
    }
    int Fight::mastery( const int s, const int id, const int j ) const
    {
        return !side[s].master( id ) ? 0 : id == FIRE_WALL ? 100 : id == MAGIC_ARROW ? 50 : 3 * side[s].level / std::max<int>( nature( j ).level, 1 );
    }

    int Fight::grade( const int s, const int id ) const
    {
        static const uint8_t school[4] = { EARTH_MAGIC, WATER_MAGIC, FIRE_MAGIC, AIR_MAGIC };
        int n = has( side[s].expert, id ) ? 3 : 0;
        for ( int k = 0; k < 4; ++k )
            if ( worldSpell( id ).schools >> k & 1 )
                n = std::max<int>( n, side[s].can[school[k]] );
        return std::min( n, 3 );
    }

    int Fight::price( const int s, const int id ) const
    {
        int cheap = 0, dear = 0;
        for ( int i = 0; i < count; ++i )
            if ( f[i].many ) {
                cheap |= f[i].side == s && nature( i ).ward & CHEAPER;
                dear |= f[i].side != s && nature( i ).ward & DEARER;
            }
        return std::max( 1, worldSpell( id ).cost[grade( s, id )] - 2 * cheap + 2 * dear );
    }

    const char * Fight::cannot( const int id ) const
    {
        if ( now < 0 || id < QUICKSAND || id >= SPELLS )
            return "It cannot be cast now";
        if ( arranging )
            return "The battle has not begun yet";
        const FightSide & s = side[mine()];
        if ( !s.hero || !s.book || !has( s.spells, id ) )
            return "The hero does not know this spell";
        if ( side[0].noMagic || side[1].noMagic )
            return "An artifact lets nobody cast spells here";
        for ( const FightSide & k : side )
            if ( k.ceiling && worldSpell( id ).level > k.ceiling )
                return field == FIELD_CURSED ? "On cursed ground nobody can cast such strong spells" : "An artifact lets nobody cast such strong spells here";
        if ( cast[mine()] )
            return "The hero has cast a spell in this round already";
        if ( s.mana < price( mine(), id ) )
            return "There are not enough spell points";
        if ( id == EARTHQUAKE ) {
            for ( const uint8_t w : wall )
                if ( w )
                    return mine() ? "These are the hero's own walls" : nullptr;
            return "There are no walls here to be broken";
        }
        if ( magic( id ).way == SUMMON && summons && summons != id )
            return "Elementals of another kind are here already";
        if ( ( magic( id ).way == SUMMON || id == CLONE ) && count == FIGHTERS )
            return "There is no place for more of them";
        if ( wants( id ) != WANTS_NOTHING || id == EARTHQUAKE || magic( id ).way == SCATTER || magic( id ).way == SUMMON )
            return nullptr;
        for ( int i = 0; i < count; ++i )
            if ( f[i].many && takes( id, grade( mine(), id ), i )
                 && ( magic( id ).way == EVERY || ( id == DISPEL ) || ( team( i ) == mine() ) == ( ( magic( id ).traits & GOOD ) != 0 ) ) )
                return nullptr;
        return "There is nobody here whom it would touch";
    }

    Wants Fight::wants( const int id ) const
    {
        const Magic & m = magic( id );
        if ( m.traits & MASS && grade( mine(), id ) == 3 )
            return WANTS_NOTHING;
        switch ( m.way ) {
        case WALL:
        case BURST:
            return WANTS_HEX;
        case CLEAR:
            return WANTS_STONE;
        case TRADE:
        case MOVE:
            return WANTS_TWO;
        case WITHOUT:
        case SCATTER:
        case EVERY:
        case SUMMON:
            return WANTS_NOTHING;
        default:
            return id == BERSERK ? WANTS_HEX : WANTS_STACK;
        }
    }

    bool Fight::takes( const int id, const int g, const int j ) const
    {
        const Nature & n = nature( j );
        const Spell & s = worldSpell( id );
        const Magic & m = magic( id );
        if ( id == DISPEL )
            return true;
        if ( machine( j ) && ( one( id, { IMPLOSION, DEATH_RIPPLE, RESURRECTION, ANIMATE_DEAD, SACRIFICE, BLOODLUST, HASTE, SLOW, COUNTERSTRIKE, TELEPORT, CLONE } ) ) )
            return false;
        const FightSide & own = side[f[j].side];
        const bool bare = side[0].bare || side[1].bare;
        const uint16_t ward = bare ? 0 : n.ward;
        if ( has( own.immune, id ) )
            return false;
        const int above = std::max<int>( { bare ? 0 : n.above, own.ward, under( j, ANTI_MAGIC ) ? effect( j, ANTI_MAGIC ) - 1 : 0 } );
        if ( s.level <= above )
            return false;
        if ( ( s.schools == FIRE && ward & NO_FIRE ) || ( id == BLIND && ward & NO_BLIND ) )
            return false;
        if ( ( ward & OF_WATER && one( id, { ICE_BOLT, FROST_RING } ) ) || ( ward & OF_AIR && id == METEORS )
             || ( ward & OF_EARTH && one( id, { LIGHTNING, CHAIN, ARMAGEDDON, TITANS_BOLT } ) ) )
            return false;
        const bool dead = ( n.does & UNDEAD ) != 0, thing = ( n.does & LIFELESS ) != 0;
        if ( m.traits & MINDS && ( dead || thing || ward & NO_MIND ) )
            return false;
        if ( ( m.traits & LIVING && dead ) || ( m.traits & ARCHERS && !( n.does & SHOOTS ) ) )
            return false;
        if ( ( id == DEATH_RIPPLE && dead ) || ( one( id, { DESTROY_UNDEAD, ANIMATE_DEAD } ) && !dead ) || ( one( id, { RESURRECTION, SACRIFICE } ) && ( dead || thing ) ) )
            return false;
        if ( m.way == RAISE || m.way == TRADE || m.way == TWIN )
            return !f[j].guest && ( id != CLONE || g == 3 || n.level <= s.effect[g] );
        return true;
    }

    /* the dead lie where they fell till somebody stands there */
    int Fight::lying( const int hex, const int s ) const
    {
        const int i = at( hex );
        if ( i >= 0 )
            return f[i].side == s && !f[i].guest && f[i].many < f[i].was ? i : -1;
        for ( int k = count - 1; k >= 0; --k )
            if ( !f[k].many && f[k].side == s && !f[k].guest && !f[k].gone && ( f[k].at == hex || tail( k ) == hex ) && stands( k, f[k].at ) )
                return k;
        return -1;
    }

    int Fight::spotAt( const int hex ) const
    {
        for ( int i = 0; i < spots; ++i )
            for ( int k = 0; k < spot[i].hexes; ++k )
                if ( spot[i].hex[k] == hex )
                    return i;
        return -1;
    }

    int Fight::stoneAt( const int hex, uint8_t * to, int & n ) const
    {
        for ( int i = 0; i < stones; ++i ) {
            const Obstacle & o = OBSTACLES[stone[i].kind];
            if ( stone[i].gone || o.whole )
                continue;
            bool here = false;
            n = 0;
            for ( int k = 0; k < o.tiles; ++k ) {
                int h = OBSTACLE_TILES[o.first + k] + stone[i].at;
                if ( stone[i].at / HEX_COLS & 1 && !( h / HEX_COLS & 1 ) )
                    --h;
                to[n++] = static_cast<uint8_t>( h );
                here |= h == hex;
            }
            if ( here )
                return i;
        }
        return -1;
    }

    int Fight::area( const int id, const int g, const int hex, uint8_t * to ) const
    {
        int n = 0;
        if ( !hexField( hex ) )
            return 0;
        if ( magic( id ).way == WALL ) { /* it leans away from the hero */
            const int d = mine() ? 0 : 1, up = hexNear( hex, d );
            to[n++] = static_cast<uint8_t>( hex );
            if ( up >= 0 )
                to[n++] = static_cast<uint8_t>( up );
            if ( const int more = up < 0 ? -1 : hexNear( up, 1 - d ); g > 1 && more >= 0 )
                to[n++] = static_cast<uint8_t>( more );
            return n;
        }
        const int far0 = id == INFERNO ? 2 : id == BERSERK ? std::max( 0, g - 1 ) : magic( id ).way == BURST ? 1 : 0;
        for ( int h = 0; h < HEXES; ++h )
            if ( hexField( h ) && hexFar( h, hex ) <= far0 && !( id == FROST_RING && h == hex ) )
                to[n++] = static_cast<uint8_t>( h );
        return n;
    }

    bool Fight::aims( const int id, const int hex ) const
    {
        if ( now < 0 || !hexField( hex ) )
            return false;
        const Magic & m = magic( id );
        const int g = grade( mine(), id ), j = at( hex );
        uint8_t all[32];
        switch ( m.way ) {
        case HIT:
        case LEAPS:
            return j >= 0 && team( j ) != mine() && takes( id, g, j );
        case LASTS:
            if ( id == BERSERK ) {
                for ( int n = area( id, g, hex, all ), i = 0; i < n; ++i )
                    if ( const int k = at( all[i] ); k >= 0 && takes( id, g, k ) )
                        return true;
                return false;
            }
            if ( id == HYPNOTIZE && j >= 0 ) {
                const FightSide & s = side[mine()];
                if ( ( f[j].many - 1 ) * full( j ) + f[j].hp > ( s.power * worldSpell( id ).power + worldSpell( id ).effect[g] ) * ( 100 + mastery( mine(), id, j ) ) / 100 )
                    return false;
            }
            return j >= 0 && ( team( j ) == mine() ) == ( ( m.traits & GOOD ) != 0 ) && takes( id, g, j );
        case UNDO:
            return j >= 0 && ( g > 1 || team( j ) == mine() );
        case HEAL: {
            if ( j < 0 || team( j ) != mine() || !takes( id, g, j ) )
                return false;
            bool ill = f[j].hp < full( j );
            for ( int k = 0; k < CHARMS; ++k )
                ill |= f[j].turns[k] && magic( SHIELD + k ).traits & BAD;
            for ( const int k : { POISON, DISEASE, PARALYZE, AGE } )
                ill |= this->ill( j, k );
            return ill;
        }
        case RAISE: {
            const int d = lying( hex, mine() );
            const Creature * const c = d < 0 ? nullptr : &worldCreature( f[d].who );
            const int life = ( side[mine()].power * worldSpell( id ).power + worldSpell( id ).effect[g] ) * ( 100 + ( d < 0 ? 0 : mastery( mine(), id, d ) ) ) / 100;
            return c && takes( id, g, d ) && ( f[d].many ? full( d ) - f[d].hp : 0 ) + life >= full( d );
        }
        case TRADE: {
            const int d = lying( hex, mine() );
            return d >= 0 && takes( id, g, d );
        }
        case MOVE:
        case TWIN:
            return j >= 0 && team( j ) == mine() && takes( id, g, j );
        case CLEAR: {
            int n;
            const int s = spotAt( hex );
            return stoneAt( hex, all, n ) >= 0 || ( s >= 0 && spot[s].grade != TOWN_MINE && ( g == 3 || ( g == 2 && spot[s].id == FIRE_WALL ) ) );
        }
        case BURST:
            return true;
        case WALL: {
            const int n = area( id, g, hex, all );
            for ( int i = 0; i < n; ++i )
                if ( !hexField( all[i] ) || blocked[all[i]] || ( siege.fort && ( all[i] == GATE_OUT || all[i] == GATE_IN ) ) || at( all[i] ) >= 0 || spotAt( all[i] ) >= 0 )
                    return false;
            return n == ( g > 1 ? 3 : 2 ) && spots < SPOTS;
        }
        default:
            return false;
        }
    }

    bool Fight::aimsNext( const int id, const int hex, const int to ) const
    {
        if ( !aims( id, hex ) || !hexField( to ) )
            return false;
        if ( id == TELEPORT )
            return to != f[at( hex )].at && stands( at( hex ), to ) && ( !siege.fort || grade( mine(), id ) == 3 || outside( to ) == outside( hex ) );
        const int j = at( to ), d = lying( hex, mine() );
        return j >= 0 && j != d && team( j ) == mine() && takes( id, grade( mine(), id ), j );
    }

    /* ---- what it does ---- */

    double Fight::spellForce( const int id, const int g, const int s ) const
    {
        const Spell & p = worldSpell( id );
        const double sum = ( side[s].power * p.power + p.effect[g] ) * ( 100 + side[s].more( SORCERY, 5 * side[s].can[SORCERY] ) ) / 100.0;
        int more = 0;
        for ( int k = 0; k < 4; ++k )
            if ( p.schools >> k & 1 )
                more = std::max<int>( more, side[s].harm[k] );
        return sum * ( 100 + more ) / 100;
    }

    int Fight::spellDamage( const int id, const int g, const int s, const int j ) const
    {
        return g == TOWN_MINE ? static_cast<int>( SIEGES[siege.type].hurts ) : against( id, spellForce( id, g, s ) * ( 100 + mastery( s, id, j ) ) / 100, j );
    }

    int Fight::against( const int id, double sum, const int j ) const
    {
        const Spell & p = worldSpell( id );
        const Nature & n = nature( j );
        static const uint8_t from[4] = { FROM_EARTH, FROM_WATER, FROM_FIRE, FROM_AIR };
        int part = 100;
        for ( int k = 0; k < 4; ++k )
            if ( p.schools >> k & 1 && under( j, from[k] ) )
                part = std::min( part, effect( j, from[k] ) );
        sum = sum * part / 100 * ( 100 - n.less ) / 100;
        if ( ( n.ward & OF_WATER && one( id, { FIREBALL, INFERNO, ARMAGEDDON, FIRE_WALL } ) ) || ( n.ward & OF_AIR && one( id, { LIGHTNING, CHAIN, ARMAGEDDON, TITANS_BOLT } ) )
             || ( n.ward & OF_EARTH && id == METEORS ) || ( n.ward & OF_FIRE && one( id, { ICE_BOLT, FROST_RING } ) ) )
            sum *= 2;
        return std::max( 1, static_cast<int>( sum ) );
    }

    bool Fight::resists( const int j )
    {
        static const uint8_t percent[4] = { 0, 5, 10, 20 };
        if ( side[0].bare || side[1].bare )
            return false;
        int n = nature( j ).resist + side[f[j].side].more( RESISTANCE, percent[side[f[j].side].can[RESISTANCE]] ) + side[f[j].side].resisting, aura = 0;
        for ( int k = 0; k < count; ++k )
            if ( k != j && f[k].many && f[k].side == f[j].side && nature( k ).ward & AURA )
                for ( const int a : { static_cast<int>( f[j].at ), tail( j ) } )
                    for ( const int b : { static_cast<int>( f[k].at ), tail( k ) } )
                        if ( a >= 0 && b >= 0 && hexFar( a, b ) == 1 )
                            aura = 20;
        n += aura;
        if ( !n || roll( 100 ) >= n )
            return false;
        add( TOLD_RESIST, -1, j, 0, 0 );
        return true;
    }

    void Fight::damage( const int i, const int j, const int sum )
    {
        const int killed = hurt( j, sum );
        add( TOLD_HURT, i, j, f[j].at, f[j].at, sum, killed );
    }

    void Fight::wither( const int j, const int mood )
    {
        for ( int k = 0; k < CHARMS; ++k )
            if ( !mood || magic( SHIELD + k ).traits & ( mood < 0 ? BAD : GOOD ) )
                f[j].turns[k] = 0;
        for ( const int k : { STONE_GAZE, POISON, DISEASE, PARALYZE, AGE } ) /* who is bound stays so */
            if ( !mood || ( mood < 0 && k != STONE_GAZE ) )
                f[j].ill[k - STONE_GAZE] = 0;
        if ( mood <= 0 )
            f[j].venom = 0;
    }

    void Fight::charm( const int j, const int id, const int turns, const int g )
    {
        static const uint8_t against[][2] = { { BLESS, CURSE }, { BLOODLUST, WEAKNESS }, { MIRTH, SORROW }, { FORTUNE, MISFORTUNE }, { HASTE, SLOW }, { BERSERK, HYPNOTIZE } };
        Fighter & t = f[j];
        if ( id == ANTI_MAGIC )
            wither( j, 0 );
        for ( const auto & p : against )
            for ( int k = 0; k < 2; ++k )
                if ( p[k] == id )
                    t.turns[p[1 - k] - SHIELD] = 0;
        if ( id == DISRUPTING_RAY )
            t.rays = static_cast<int16_t>( t.rays + worldSpell( id ).effect[g] );
        else {
            if ( id == COUNTERSTRIKE && t.answers != HERE_ALL )
                t.answers = static_cast<uint8_t>( t.answers + std::max( 0, worldSpell( id ).effect[g] - effect( j, id ) ) );
            t.turns[id - SHIELD] = static_cast<uint8_t>( turns );
            t.artful &= ~( uint64_t( 1 ) << ( id - SHIELD ) );
            t.grade[id - SHIELD] = static_cast<uint8_t>( g );
        }
        add( TOLD_CHARM, -1, j, 0, 0, id );
    }

    void Fight::raise( const int j, const int64_t life, const bool forNow )
    {
        Fighter & t = f[j];
        if ( !t.many ) {
            memset( t.turns, 0, sizeof t.turns );
            memset( t.ill, 0, sizeof t.ill );
            t.venom = 0;
            t.rays = 0;
            t.defends = false;
        }
        const int full = this->full( j ), before = t.many;
        const int64_t had = t.many ? int64_t( t.many - 1 ) * full + t.hp : 0, all = std::min( had + life, int64_t( t.was ) * full );
        t.many = static_cast<uint16_t>( ( all + full - 1 ) / full );
        t.hp = static_cast<int16_t>( all - int64_t( t.many - 1 ) * full );
        if ( forNow )
            t.risen = static_cast<uint16_t>( t.risen + t.many - before );
        add( TOLD_RISE, -1, j, 0, 0, static_cast<int>( all - had ), t.many - before );
    }

    int Fight::newcomer( const int who, const int many, const int s, const int hex )
    {
        if ( count == FIGHTERS )
            return -1;
        const int i = count;
        Fighter & t = f[i];
        t = {};
        t.who = static_cast<uint16_t>( who );
        t.side = static_cast<uint8_t>( s );
        int best = -1;
        for ( int h = 0; h < HEXES; ++h )
            if ( hexField( h ) && stands( i, h ) && spotAt( h ) < 0 && ( best < 0 || hexFar( h, hex ) < hexFar( best, hex ) ) )
                best = h;
        if ( best < 0 )
            return -1;
        ++count;
        t.many = t.was = static_cast<uint16_t>( std::max( 1, many ) );
        t.hp = static_cast<int16_t>( full( i ) );
        t.at = static_cast<uint8_t>( best );
        t.slot = NO_HEX;
        t.shots = static_cast<uint8_t>( std::min<int>( worldCreature( who ).shots, 255 ) );
        t.casts = beastCasts( who );
        t.answers = nature( i ).does & ANSWERS_ALL ? HERE_ALL : nature( i ).does & ANSWERS_TWICE ? 2 : 1;
        t.guest = true;
        add( TOLD_COME, i, -1, 0, best );
        return i;
    }

    /* only the hexes it was not on before */
    bool Fight::trap( const int i, const int from )
    {
        bool stop = false;
        for ( const int h : { static_cast<int>( f[i].at ), tail( i ) } ) {
            const int n = h < 0 || h == from || h == tail( i, from ) ? -1 : spotAt( h );
            if ( n < 0 || !f[i].many )
                continue;
            const Spot s = spot[n];
            if ( s.id == FORCE_FIELD )
                continue;
            add( TOLD_TRAP, i, -1, 0, h, s.id );
            if ( s.id == QUICKSAND ) {
                stop = true;
                continue;
            }
            if ( s.id == LAND_MINE )
                spot[n] = spot[--spots];
            if ( takes( s.id, s.grade, i ) && !resists( i ) )
                damage( -1, i, spellDamage( s.id, s.grade, s.side, i ) );
            if ( s.id == LAND_MINE )
                add( TOLD_SPOTS, -1, -1, 0, 0 );
        }
        bool in = false;
        if ( siege.fort > 1 && f[i].many )
            for ( const int h : { static_cast<int>( f[i].at ), tail( i ) } )
                in |= h >= 0 && h != from && h != tail( i, from ) && wet( i, h );
        if ( in )
            soak( i );
        return stop || in || !f[i].many;
    }

    void Fight::fade()
    {
        for ( int i = 0; i < count; ++i ) {
            Fighter & t = f[i];
            if ( !t.many )
                continue;
            for ( int k = 0; k < CHARMS; ++k )
                if ( t.turns[k] && t.turns[k] != 255 && !--t.turns[k] )
                    add( TOLD_FADE, i, -1, 0, 0, SHIELD + k );
            for ( int k = 0; k < ILLS; ++k )
                if ( t.ill[k] && t.ill[k] != 255 && !--t.ill[k] ) {
                    if ( k == POISON - STONE_GAZE )
                        t.venom = 0;
                    add( TOLD_FADE, i, -1, 0, 0, STONE_GAZE + k );
                }
            if ( t.stays && !--t.stays ) {
                t.many = 0;
                t.hp = 0;
                add( TOLD_GO, i, -1, 0, 0 );
            }
        }
        const int before = spots;
        for ( int i = 0; i < spots; )
            if ( spot[i].turns != 255 && !--spot[i].turns ) {
                for ( int k = 0; k < spot[i].hexes && spot[i].id == FORCE_FIELD; ++k )
                    blocked[spot[i].hex[k]] = false;
                spot[i] = spot[--spots];
            }
            else
                ++i;
        if ( spots != before )
            add( TOLD_SPOTS, -1, -1, 0, 0 );
    }

    void Fight::opening()
    {
        for ( int s = 0; s < 2; ++s )
            for ( const auto & o : side[s].opens )
                if ( o.id ) {
                    add( TOLD_CAST, -1, -1, NO_HEX, NO_HEX, o.id, s );
                    const bool good = spellMood( o.id ) > 0;
                    for ( int j = 0; j < count; ++j )
                        if ( f[j].many && ( f[j].side == s ) == good && takes( o.id, 3, j ) && ( good || !resists( j ) ) )
                            charm( j, o.id, o.power, 3 );
                }
    }

    bool Fight::castSpell( const int id, const int hex, const int to )
    {
        if ( cannot( id ) )
            return false;
        const Wants w = wants( id );
        if ( ( w != WANTS_NOTHING && !aims( id, hex ) ) || ( w == WANTS_TWO && !aimsNext( id, hex, to ) ) )
            return false;
        const int me = mine(), g = grade( me, id ), cost = price( me, id );
        const Spell & s = worldSpell( id );
        FightSide & hero = side[me];
        hero.mana -= cost;
        cast[me] = true;
        hero.used[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
        add( TOLD_CAST, -1, -1, to, w == WANTS_NOTHING ? static_cast<int>( NO_HEX ) : hex, id, me );
        cause( { me, g, std::max( 1, std::min( hero.power + hero.lasting, 250 ) ), hero.power * s.power + s.effect[g], spellForce( id, g, me ), true }, id, hex, to, w == WANTS_NOTHING );
        for ( int i = 0; i < count; ++i ) /* the familiars catch some of it for their hero */
            if ( f[i].who == 43 && f[i].many && f[i].side != me && side[!me].hero && cost >= 5 ) {
                side[!me].mana += cost / 5;
                add( TOLD_LEECH, i, -1, 0, 0, cost / 5, 1 );
                break;
            }
        if ( over() )
            return true;
        if ( !f[now].many || still( now ) ) { /* the one whose turn it was cannot go on */
            f[now].acted = true;
            advance();
        }
        else
            reach();
        return true;
    }

    void Fight::cause( const Caster & c, const int id, const int hex, const int to, const bool everyone )
    {
        const int me = c.side, g = c.grade, turns = c.turns;
        const Spell & s = worldSpell( id );
        const Magic & m = magic( id );
        uint8_t all[32];
        const auto hits = [&]( const int j ) { return c.hero ? spellDamage( id, g, me, j ) : against( id, c.force, j ); };
        const auto life = [&]( const int j ) { return c.hero ? c.sum * ( 100 + mastery( me, id, j ) ) / 100 : c.sum; };
        const auto lay = [&]( const int j, const int n ) {
            charm( j, id, n, g );
            if ( c.hero && side[me].master( id ) && id >= SHIELD )
                f[j].artful |= uint64_t( 1 ) << ( id - SHIELD );
            if ( c.hero && side[me].master( id ) && id == DISRUPTING_RAY )
                f[j].rays = static_cast<int16_t>( f[j].rays + 2 );
        };
        const auto clear = [&]( const int n ) {
            for ( int k = 0; k < spot[n].hexes && spot[n].id == FORCE_FIELD; ++k )
                blocked[spot[n].hex[k]] = false;
            spot[n] = spot[--spots];
            add( TOLD_SPOTS, -1, -1, 0, 0 );
        };
        switch ( m.way ) {
        case HIT: {
            int j = at( hex );
            const int back = nature( j ).ward & MIRROR ? 20 : effect( j, MAGIC_MIRROR );
            if ( back && roll( 100 ) < back ) { /* it goes to one of his own */
                int many = 0;
                for ( int i = 0; i < count; ++i )
                    many += f[i].many && team( i ) == me && takes( id, g, i );
                if ( many ) {
                    add( TOLD_RESIST, -1, j, 0, 0, 1 );
                    int pick = roll( many );
                    for ( int i = 0; i < count; ++i )
                        if ( f[i].many && team( i ) == me && takes( id, g, i ) && !pick-- ) {
                            j = i;
                            break;
                        }
                }
            }
            if ( !resists( j ) )
                damage( -1, j, hits( j ) );
            break;
        }
        case LEAPS: {
            uint32_t met = 0;
            int j = at( hex );
            for ( int n = 0, part = 1; n < ( g > 1 ? 5 : 4 ) && j >= 0; ++n, part *= 2 ) {
                met |= 1u << j;
                const int from = f[j].at;
                if ( !resists( j ) )
                    damage( -1, j, std::max( 1, hits( j ) / part ) );
                j = -1;
                for ( int i = 0; i < count; ++i )
                    if ( f[i].many && !( met >> i & 1 ) && takes( id, g, i ) && ( j < 0 || hexFar( from, f[i].at ) < hexFar( from, f[j].at ) ) )
                        j = i;
            }
            break;
        }
        case BURST: {
            uint32_t met = 0;
            for ( int n = area( id, g, hex, all ), k = 0; k < n; ++k )
                if ( const int j = at( all[k] ); j >= 0 )
                    met |= 1u << j;
            for ( int j = 0; j < count; ++j )
                if ( met >> j & 1 && takes( id, g, j ) && !resists( j ) )
                    damage( -1, j, hits( j ) );
            break;
        }
        case EVERY:
            for ( int j = 0; j < count; ++j )
                if ( f[j].many && takes( id, g, j ) && !resists( j ) )
                    damage( -1, j, hits( j ) );
            break;
        case LASTS: {
            uint32_t met = 0;
            if ( everyone ) {
                for ( int j = 0; j < count; ++j )
                    if ( f[j].many && ( team( j ) == me ) == ( ( m.traits & GOOD ) != 0 ) )
                        met |= 1u << j;
            }
            else
                for ( int n = area( id, g, hex, all ), k = 0; k < n; ++k )
                    if ( const int j = at( all[k] ); j >= 0 )
                        met |= 1u << j;
            for ( int j = 0; j < count; ++j )
                if ( met >> j & 1 && takes( id, g, j ) && !( m.traits & BAD && resists( j ) ) )
                    lay( j, id == FRENZY || id == BERSERK ? 255 : turns );
            break;
        }
        case UNDO:
            for ( int j = 0; j < count; ++j )
                if ( f[j].many && ( everyone || j == at( hex ) ) ) {
                    wither( j, 0 );
                    add( TOLD_CHARM, -1, j, 0, 0, id );
                }
            while ( everyone && spots )
                clear( spots - 1 );
            break;
        case HEAL:
            for ( int j = 0; j < count; ++j )
                if ( f[j].many && ( everyone ? team( j ) == me && takes( id, g, j ) : j == at( hex ) ) ) {
                    wither( j, -1 );
                    raise( j, std::min<int64_t>( life( j ), full( j ) - f[j].hp ), false );
                }
            break;
        case RAISE:
            raise( lying( hex, me ), life( lying( hex, me ) ), id == RESURRECTION && g < 2 );
            break;
        case TRADE: {
            const int j = at( to ), d = lying( hex, me );
            const int64_t life = int64_t( side[me].power + full( j ) + s.effect[g] ) * f[j].many;
            const int gone = f[j].many;
            f[j].many = 0;
            f[j].hp = 0;
            add( TOLD_HURT, -1, j, f[j].at, f[j].at, 0, gone );
            raise( d, life, false );
            break;
        }
        case MOVE: {
            const int j = at( hex ), from = f[j].at;
            f[j].at = static_cast<uint8_t>( to );
            add( TOLD_JUMP, j, -1, from, to );
            break;
        }
        case CLEAR: {
            int n = 0;
            const int k = stoneAt( hex, all, n );
            if ( k < 0 ) {
                clear( spotAt( hex ) );
                break;
            }
            stone[k].gone = true;
            for ( int i = 0; i < n; ++i )
                blocked[all[i]] = false;
            add( TOLD_SPOTS, -1, -1, 0, 0 );
            break;
        }
        case TWIN: {
            const int j = at( hex ), i = newcomer( f[j].who, f[j].many, f[j].side, f[j].at );
            if ( i >= 0 ) {
                f[i].stays = static_cast<uint8_t>( turns );
                f[i].shots = f[j].shots;
            }
            break;
        }
        case SUMMON: {
            static const uint8_t who[4] = { 114, 113, 115, 112 };
            newcomer( who[id - FIRE_ELEMENTAL], side[me].power * s.effect[g], me, HEX_COLS * 5 + ( me ? 15 : 1 ) );
            summons = static_cast<uint8_t>( id );
            break;
        }
        case SCATTER:
            for ( int left = g < 2 ? 4 : g == 2 ? 6 : 8, tries = 0; left && tries < 500 && spots < SPOTS; ++tries ) {
                const int h = roll( HEXES );
                if ( !hexField( h ) || blocked[h] || at( h ) >= 0 || spotAt( h ) >= 0 || ( siege.fort && ( h == GATE_OUT || h == GATE_IN ) ) )
                    continue;
                spot[spots++] = { static_cast<uint8_t>( id ), static_cast<uint8_t>( h ), 1, { static_cast<uint8_t>( h ) }, 255, static_cast<uint8_t>( g ), static_cast<uint8_t>( me ) };
                --left;
            }
            add( TOLD_SPOTS, -1, -1, 0, 0 );
            break;
        case WALL: {
            Spot & p = spot[spots++];
            p = { static_cast<uint8_t>( id ), static_cast<uint8_t>( hex ), 0, {}, 2, static_cast<uint8_t>( g ), static_cast<uint8_t>( me ) };
            p.hexes = static_cast<uint8_t>( area( id, g, hex, p.hex ) );
            for ( int k = 0; k < p.hexes && id == FORCE_FIELD; ++k )
                blocked[p.hex[k]] = true;
            add( TOLD_SPOTS, -1, -1, 0, 0 );
            break;
        }
        case WITHOUT: /* the earthquake */
            for ( int n = g < 2 ? 2 : g + 1; n; --n ) {
                int have = 0, pick;
                for ( const uint8_t w : wall )
                    have += w != 0;
                if ( !have )
                    break;
                pick = roll( have );
                for ( int p = 0; p < PARTS; ++p )
                    if ( wall[p] && !pick-- ) {
                        breakWall( TOLD_QUAKE, -1, p, 1 );
                        break;
                    }
            }
            break;
        }
    }
}
