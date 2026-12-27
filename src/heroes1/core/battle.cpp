/*
 * pico-heroes - see battle.h: the rules of a battle and how the computer fights.
 *
 * The numbers, the order of turns and of the search for ways, what a strike does and whom the computer strikes are those of the original
 * as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and wrote them down: Copyright (c) 2026 OpenHeroes1 contributors, MIT
 * licence, ../LICENSE.openheroes1.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace h1
{
    const Breed BREED[CREATURES] = {
        { "peasant", "peasants", "peasant", KNIGHT, PHYSICAL, 1, 1, 1, 1, 1, 1, 0, 0 },
        { "archer", "archers", "archer", KNIGHT, PHYSICAL, 5, 3, 2, 3, 10, 1, 12, 0 },
        { "pikeman", "pikemen", "pikeman", KNIGHT, PHYSICAL, 5, 9, 3, 4, 15, 2, 0, 0 },
        { "swordsman", "swordsmen", "swrdsman", KNIGHT, PHYSICAL, 7, 9, 4, 6, 25, 2, 0, 0 },
        { "cavalry", "cavalries", "cavalry", KNIGHT, PHYSICAL, 10, 9, 5, 10, 30, 3, 0, WIDE },
        { "paladin", "paladins", "paladin", KNIGHT, PHYSICAL, 11, 12, 10, 20, 50, 3, 0, TWICE },
        { "goblin", "goblins", "goblin", BARBARIAN, PHYSICAL, 3, 1, 1, 2, 3, 2, 0, 0 },
        { "orc", "orcs", "orc", BARBARIAN, PHYSICAL, 3, 4, 2, 3, 10, 1, 8, 0 },
        { "wolf", "wolves", "wolf", BARBARIAN, PHYSICAL, 6, 2, 3, 5, 20, 3, 0, WIDE | TWICE },
        { "ogre", "ogres", "ogre", BARBARIAN, PHYSICAL, 9, 5, 4, 6, 40, 1, 0, 0 },
        { "troll", "trolls", "troll", BARBARIAN, PHYSICAL, 10, 5, 5, 7, 40, 2, 8, REGROWS },
        { "cyclops", "cyclopes", "cyclops", BARBARIAN, RED_FIRE, 12, 9, 12, 24, 80, 2, 0, REACHES },
        { "sprite", "sprites", "sprite", SORCERESS, ELECTRIC, 4, 2, 1, 2, 2, 2, 0, FLIES | NO_ANSWER },
        { "dwarf", "dwarves", "dwarf", SORCERESS, PHYSICAL, 6, 5, 2, 4, 20, 1, 0, 0 },
        { "elf", "elves", "elf", SORCERESS, PHYSICAL, 4, 3, 2, 3, 15, 2, 24, 0 },
        { "druid", "druids", "druid", SORCERESS, RED_FIRE, 7, 5, 5, 8, 25, 3, 8, 0 },
        { "unicorn", "unicorns", "unicorn", SORCERESS, ELECTRIC, 10, 9, 7, 14, 40, 2, 0, WIDE },
        { "phoenix", "phoenix", "phoenix", SORCERESS, RED_FIRE, 12, 10, 20, 40, 100, 3, 0, WIDE | FLIES | REACHES },
        { "centaur", "centaurs", "centaur", WARLOCK, PHYSICAL, 3, 1, 1, 2, 5, 2, 8, WIDE },
        { "gargoyle", "gargoyles", "gargoyle", WARLOCK, BLUE_FIRE, 4, 7, 2, 3, 15, 3, 0, FLIES },
        { "griffin", "griffins", "griffin", WARLOCK, PHYSICAL, 6, 6, 3, 5, 25, 2, 0, WIDE | FLIES | ALWAYS },
        { "minotaur", "minotaurs", "minotaur", WARLOCK, PHYSICAL, 9, 8, 5, 10, 35, 2, 0, 0 },
        { "hydra", "hydras", "hydra", WARLOCK, PHYSICAL, 8, 9, 6, 12, 75, 1, 0, WIDE | NO_ANSWER | AROUND },
        { "dragon", "dragons", "dragon", WARLOCK, BLUE_FIRE, 12, 12, 25, 50, 200, 2, 0, WIDE | FLIES | REACHES | IMMUNE },
        { "rogue", "rogues", "rogue", ANY_SIDE, PHYSICAL, 6, 1, 1, 2, 4, 3, 0, NO_ANSWER },
        { "nomad", "nomads", "nomad", ANY_SIDE, PHYSICAL, 7, 6, 2, 5, 20, 3, 0, WIDE },
        { "ghost", "ghosts", "ghost", ANY_SIDE, CLOUD, 8, 7, 4, 6, 20, 2, 0, FLIES | RAISES | DEAD },
        { "genie", "genies", "genie", ANY_SIDE, ELECTRIC, 10, 9, 20, 30, 50, 3, 0, FLIES },
    };

    namespace
    {
        constexpr int TROLL = 10, CYCLOPS = 11, DWARF = 13, ELF = 14, UNICORN = 16, GHOST = 26, GENIE = 27;
        constexpr int FASTEST = 4, SLOWEST = 1, HOLDS = 3 /* rounds of what a blow does */, MOST_DAMAGE = 32000, MOST_MANY = 32000;
        constexpr int ABOVE = 6, BELOW = 7; /* directions of a wide one */
        constexpr int HERO_COUNTS = 500, PROTECTS = 3;
        /* attack less defence, from -16 to 17; hundredths */
        constexpr uint16_t FORCE[34] = { 20,  21,  23,  25,  28,  31,  35,  39,  43,  48,  53,  59,  66,  73,  81,  90,  100,
                                         110, 121, 133, 146, 161, 177, 195, 214, 236, 259, 285, 314, 345, 380, 418, 459, 500 };

        uint64_t bit( const int cell )
        {
            return uint64_t( 1 ) << cell;
        }
        int ahead( const Unit & u, const int cell )
        {
            return u.side ? cell - 1 : cell + 1;
        }
        const char * called( const Unit & u, const int many )
        {
            return many == 1 ? u.breed().name : u.breed().names;
        }
    }

    int beside( const int cell, const int dir )
    {
        static const int8_t DX[2][6] = { { 0, 1, 0, -1, -1, -1 }, { 1, 1, 1, 0, -1, 0 } }, DY[6] = { -1, 0, 1, 1, 0, -1 };
        const int y = cell / COLS, x = cell % COLS + DX[y & 1][dir], ty = y + DY[dir];
        return x < 0 || ty < 0 || x >= COLS || ty >= ROWS ? -1 : ty * COLS + x;
    }

    Beat * Script::add( const Beat::What what, const int who, const int at )
    {
        if ( !beat || n >= MOST )
            return nullptr;
        Beat & b = beat[n++];
        b = {};
        b.what = what;
        b.who = static_cast<int8_t>( who );
        b.at = static_cast<int8_t>( at );
        return &b;
    }
    void Script::say( const char * const fmt, ... )
    {
        if ( Beat * const b = add( Beat::SAY ) ) {
            va_list va;
            va_start( va, fmt );
            vsnprintf( b->text, sizeof b->text, fmt, va );
            va_end( va );
        }
    }

    uint32_t Battle::chance( const uint32_t n )
    {
        _seed ^= _seed << 13;
        _seed ^= _seed >> 17;
        _seed ^= _seed << 5;
        return static_cast<uint32_t>( static_cast<uint64_t>( _seed ) * n >> 32 );
    }

    /* ---- the beginning ---- */
    void Battle::open( const Army & attacker, const Army & defender, const uint32_t seed )
    {
        _army[0] = attacker;
        _army[1] = defender;
        _seed = seed ? seed : 1;
        _units = _round = 0;
        _now = _fled = -1;
        _sold = false;
        _last = 1; /* so the attacker begins */
        _first = true;
        _more = false;
        _blocked = 0;
        _chosen = false;
        for ( int i = 0; i < ROWS; ++i ) {
            _wall[i] = siege() ? WHOLE_WALL : 0;
            if ( siege() )
                block( i * COLS + WALL );
        }
        const auto put = [this]( const int side, const int slot, const int row, const int kind, const int many ) {
            if ( many <= 0 )
                return;
            Unit & u = _unit[_units++];
            u = {};
            u.spell = NO_SPELL;
            u.kind = static_cast<uint8_t>( kind % CREATURES );
            u.side = static_cast<uint8_t>( side );
            u.slot = static_cast<int8_t>( slot );
            u.cell = static_cast<int8_t>( row * COLS + ( side ? COLS - 1 : 0 ) );
            u.many = u.first = static_cast<int16_t>( std::min( many, MOST_MANY ) );
            u.top = u.breed().health;
            u.shots = u.breed().shots;
        };
        for ( int side = 0; side < 2; ++side ) {
            const Army & a = _army[side];
            const int before = _units;
            if ( const Stack * const army = a.hero ? a.hero->army : a.guards )
                for ( int i = 0; i < STACKS; ++i )
                    put( side, i, i, army[i].kind, army[i].many );
            else { /* they part, and stand in the middle if they are few */
                static const uint8_t FEW[5] = { 0, 0x04, 0x0a, 0x0e, 0x1b };
                for ( int i = 0; i < ROWS; ++i )
                    put( side, -1, i, a.kind, a.many < ROWS ? FEW[std::max( a.many, 0 )] >> i & 1 : a.many / ROWS + ( i < a.many % ROWS ) );
            }
            uint32_t kinds = 0, sides = 0;
            for ( int i = before; i < _units; ++i ) {
                kinds |= 1u << _unit[i].kind;
                sides |= 1u << _unit[i].breed().from;
            }
            int n = 0;
            for ( ; sides; sides &= sides - 1 )
                ++n;
            _mixed[side] = !( kinds & ( kinds - 1 ) ) ? 0 : n == 1 ? 1 : 2 - n;
        }
        round();
    }

    void Battle::round()
    {
        ++_round;
        _speed = FASTEST;
        _cast[0] = _cast[1] = false;
        _tower = siege();
        _stones = static_cast<int8_t>( !siege() ? 0 : _army[0].hero && _army[0].hero->gives( FIRES ) ? 2 : 1 );
        for ( int i = 0; i < _units; ++i ) {
            Unit & u = _unit[i];
            u.answered = u.spent = u.acted = u.again = false;
            if ( u.breed().can & REGROWS && u.many > 0 )
                u.top = u.breed().health;
            if ( u.spell != NO_SPELL && !--u.rounds )
                clear( u );
        }
    }

    /* the least damage of a paralysed one stays with him; the original does it so */
    void Battle::clear( Unit & u )
    {
        if ( u.spell == HASTE || u.spell == SLOW || u.spell == BLIND || u.spell == BLESS || u.spell == CURSE )
            u.roll = 0;
        u.spell = NO_SPELL;
    }
    void Battle::enchant( Unit & u, const int spell, const int rounds )
    {
        clear( u );
        u.spell = static_cast<uint8_t>( spell );
        u.rounds = static_cast<uint8_t>( std::clamp( rounds, 1, 255 ) );
        u.roll = static_cast<int8_t>( spell == BLESS ? 1 : spell == CURSE || u.asleep() ? -1 : u.roll );
    }

    int Battle::winner() const
    {
        if ( _fled >= 0 )
            return 1 - _fled;
        bool alive[2] = {};
        for ( int i = 0; i < _units; ++i )
            alive[_unit[i].side] = alive[_unit[i].side] || _unit[i].many > 0;
        return alive[0] == alive[1] ? ( alive[0] ? -1 : NOBODY_WINS ) : alive[0] ? 0 : 1;
    }

    int32_t Battle::experienceFor( const int side ) const
    {
        int32_t sum = 0;
        for ( int i = 0; i < _units; ++i )
            if ( const Unit & u = _unit[i]; u.side != side && u.first > u.many ) {
                const int32_t health = ( u.first - u.many ) * u.breed().health;
                sum += u.kind == TROLL ? health * 5 / 4 : u.kind == CYCLOPS ? health * 3 / 4 : health;
            }
        return sum + ( _army[1 - side].hero && _fled < 0 ? HERO_COUNTS : 0 ) + ( side == 0 && _army[1].keep.town ? HERO_COUNTS : 0 );
    }

    int32_t Battle::ransom( const int side ) const
    {
        static const int16_t OTHERS[] = { 50, 200, 250, 650 }; /* rogue, nomad, ghost, genie: nobody hires them out in a town */
        int32_t sum = 0;
        for ( int i = 0; i < _units; ++i )
            if ( const Unit & u = _unit[i]; u.side == side && u.many > 0 )
                sum += u.many * ( u.kind < 4 * TIERS ? TRADE[u.kind].gold : OTHERS[u.kind - 4 * TIERS] );
        return sum / 2;
    }
    void Battle::survivors( const int side, Stack to[STACKS] ) const
    {
        for ( int i = 0; i < STACKS; ++i )
            to[i] = {};
        for ( int i = 0; i < _units; ++i )
            if ( const Unit & u = _unit[i]; u.side == side && u.many > 0 ) {
                Stack & s = to[std::max<int>( u.slot, 0 )];
                s = { u.kind, static_cast<int16_t>( std::min( s.many + u.many, MOST_MANY ) ) };
            }
    }

    /* ---- whose turn it is ---- */
    int Battle::next( Script & s )
    {
        if ( winner() >= 0 )
            return OVER;
        if ( _more && _now >= 0 && _unit[_now].able() ) {
            _more = false;
            return _now;
        }
        if ( _now >= 0 && !_chosen ) /* what he had more is lost */
            _unit[_now].acted = _unit[_now].spent = true;
        _more = false;
        if ( !_chosen )
            _now = -1;
        for ( int tries = 0; _now < 0 && tries < 16; ++tries ) { /* so long all of them may be blind */
            for ( int k = 0; k < FASTEST && _now < 0; ++k ) {
                const int speed = ( _speed - 1 - k + FASTEST ) % FASTEST + 1;
                for ( int j = 0; j < 2 * _units && _now < 0; ++j )
                    if ( const Unit & u = _unit[j % _units]; u.side == ( j < _units ? 1 - _last : _last ) && u.able() && u.speed() == speed )
                        _now = j % _units;
            }
            if ( _now < 0 )
                round();
        }
        if ( _now < 0 )
            return OVER;
        Unit & u = _unit[_now];
        _speed = u.speed();
        if ( !_chosen && ( u.side ? _tower : _stones > 0 ) ) { /* before the first of its side in this round */
            _chosen = true;
            if ( u.side )
                shootDown( s );
            else
                hurl( s );
            return FIRED;
        }
        _chosen = false;
        const bool first = _first;
        _first = false;
        const int morale = moraleOf( _now );
        if ( first || morale >= 0 || static_cast<int>( chance( 12 ) ) >= -morale || ( computer( u.side ) && !chance( 4 ) ) )
            return _now;
        s.say( "Low morale causes the %s to freeze in panic.", called( u, u.many ) );
        s.add( Beat::MORALE, _now );
        u.acted = u.spent = true;
        _now = -1;
        return FROZEN;
    }

    int Battle::moraleOf( const int who ) const
    {
        const Unit & u = _unit[who];
        const Hero * const h = _army[u.side].hero;
        return u.breed().can & DEAD ? 0 : std::clamp( _mixed[u.side] + ( h ? h->morale() : 0 ) + ( u.side && _army[1].keep.tavern ), -3, 3 );
    }
    int Battle::luckOf( const int who ) const
    {
        const Hero * const h = _army[_unit[who].side].hero;
        return h ? h->luck() : 0;
    }
    int Battle::attackOf( const int who ) const
    {
        const Hero * const h = _army[_unit[who].side].hero;
        return _unit[who].breed().attack + ( h ? h->skillOf( 0 ) : 0 );
    }
    int Battle::defenseOf( const int who ) const
    {
        const Hero * const h = _army[_unit[who].side].hero;
        return _unit[who].breed().defense + ( h ? h->skillOf( 1 ) : 0 ) + ( _unit[who].spell == PROTECTION ? PROTECTS : 0 );
    }

    /* ---- the field ---- */
    int Battle::unitAt( const int cell ) const
    {
        for ( int i = 0; i < _units && cell >= 0; ++i )
            if ( _unit[i].many > 0 && ( _unit[i].cell == cell || _unit[i].front() == cell ) )
                return i;
        return -1;
    }
    uint64_t Battle::taken( const int but ) const
    {
        uint64_t t = _blocked;
        for ( int i = 0; i < _units; ++i )
            if ( i != but && _unit[i].many > 0 )
                t |= bit( _unit[i].cell ) | bit( _unit[i].front() );
        return t;
    }
    bool Battle::fits( const Unit & u, const int cell, const uint64_t held ) const
    {
        if ( held & bit( cell ) )
            return false;
        return !u.wide() || ( cell % COLS != ( u.side ? 0 : COLS - 1 ) && !( held & bit( ahead( u, cell ) ) ) );
    }
    bool Battle::touches( const Unit & u, const int cell, const int other ) const
    {
        if ( cell == other || ( u.wide() && ahead( u, cell ) == other ) )
            return false;
        for ( int d = 0; d < 6; ++d )
            if ( beside( cell, d ) == other || ( u.wide() && beside( ahead( u, cell ), d ) == other ) )
                return true;
        return false;
    }
    bool Battle::touches( const Unit & u, const int cell, const Unit & to ) const
    {
        return touches( u, cell, to.cell ) || touches( u, cell, to.front() );
    }
    bool Battle::touch( const int a, const int b ) const
    {
        return touches( _unit[a], _unit[a].cell, _unit[b] );
    }
    bool Battle::pressed( const int who ) const
    {
        for ( int i = 0; i < _units; ++i )
            if ( _unit[i].many > 0 && _unit[i].side != _unit[who].side && touch( who, i ) )
                return true;
        return false;
    }

    void Battle::search( const int who, Search & s ) const
    {
        const Unit & u = _unit[who];
        const uint64_t held = taken( who );
        std::fill( s.dist, s.dist + FIELD, -1 );
        s.dist[u.cell] = 0;
        s.from[u.cell] = -1;
        s.order[0] = u.cell;
        s.n = 1;
        for ( int i = 0; i < s.n; ++i )
            for ( int d = 0; d < 6; ++d ) {
                const int c = s.order[i], n = beside( c, d );
                if ( n < 0 || s.dist[n] >= 0 || !fits( u, n, held ) )
                    continue;
                s.dist[n] = static_cast<int8_t>( s.dist[c] + 1 );
                s.from[n] = static_cast<int8_t>( c );
                s.order[s.n++] = static_cast<int8_t>( n );
            }
    }
    uint64_t Battle::reach( const int who ) const
    {
        const Unit & u = _unit[who];
        uint64_t r = 0;
        if ( u.flies() ) {
            const uint64_t held = taken( who );
            for ( int c = 0; c < FIELD; ++c )
                if ( c != u.cell && fits( u, c, held ) )
                    r |= bit( c );
            return r;
        }
        Search s;
        search( who, s );
        for ( int i = 1; i < s.n; ++i )
            if ( s.dist[s.order[i]] <= u.speed() )
                r |= bit( s.order[i] );
        return r;
    }
    int Battle::wayOf( const int who, const int to, int8_t path[FIELD] ) const
    {
        if ( _unit[who].flies() ) {
            path[0] = static_cast<int8_t>( to );
            return 1;
        }
        Search s;
        search( who, s );
        const int n = std::max<int>( s.dist[to], 0 );
        for ( int i = n, c = to; i > 0; c = s.from[c] )
            path[--i] = static_cast<int8_t>( c );
        return n;
    }

    bool Battle::can( const int who, const Action & a ) const
    {
        const Unit & u = _unit[who];
        const bool goes = a.to < 0 || ( a.to < FIELD && reach( who ) & bit( a.to ) );
        const bool foe = a.at >= 0 && a.at < _units && _unit[a.at].many > 0 && ( _unit[a.at].side != u.side || ( u.spell == BERSERK && a.what == Action::STRIKE && a.at != who ) );
        switch ( a.what ) {
        case Action::PASS:
            return true;
        case Action::FLEE:
            return _army[u.side].hero && !( u.side && _army[1].keep.town );
        case Action::YIELD:
            return _army[0].hero && _army[1].hero && _army[u.side].purse >= ransom( u.side );
        case Action::MOVE:
            return a.to >= 0 && goes;
        case Action::SHOOT:
            return foe && shoots( who );
        case Action::STRIKE:
            return foe && goes && touches( u, a.to < 0 ? u.cell : a.to, _unit[a.at] );
        }
        return false;
    }

    /* ---- a blow ---- */
    int Battle::hurt( Unit & u, const int damage )
    {
        const int before = u.many, health = u.breed().health, left = ( u.many - 1 ) * health + u.top - damage;
        u.many = static_cast<int16_t>( left <= 0 ? 0 : ( left + health - 1 ) / health );
        u.top = static_cast<int16_t>( left <= 0 ? 0 : left - ( u.many - 1 ) * health );
        if ( u.many && damage > 0 && u.asleep() ) { /* it wakes him, and that is his turn */
            u.spent = true;
            u.answered = u.answered || u.spell == PARALYZE;
            clear( u );
        }
        return before - u.many;
    }
    int Battle::rollLuck( const int who )
    {
        const int luck = luckOf( who );
        if ( !luck || luck == -1 )
            return 0;
        const int roll = static_cast<int>( chance( 12 ) );
        return luck > 0 ? roll < luck : roll < -( luck + 1 ) ? -1 : 0;
    }
    Battle::Blow Battle::blow( const int who, const int at, const bool hand, const int luck, const bool spells )
    {
        Unit & u = _unit[who];
        Unit & t = _unit[at];
        const Breed & b = u.breed();
        int64_t sum = 0;
        if ( u.roll || b.least == b.most )
            sum = u.many * ( u.roll > 0 ? b.most : b.least );
        else
            for ( int i = 0; i < u.many; ++i )
                sum += b.least + chance( b.most - b.least + 1 );
        /* hundredths times four, so a half of a half is still whole */
        sum *= FORCE[std::clamp( attackOf( who ) - defenseOf( at ) - ( hand ? 0 : cover( who, at ) ), -16, 17 ) + 16] * 4;
        sum = luck > 0 ? sum * 2 : luck < 0 ? sum / 2 : sum;
        if ( hand && b.shots )
            sum /= 2;
        Blow r = {};
        r.damage = static_cast<int>( std::clamp<int64_t>( ( sum + 200 ) / 400, 1, MOST_DAMAGE ) );
        const int half = ( t.many + 1 ) / 2 * t.breed().health;
        if ( u.kind == GENIE && half > r.damage && !chance( 5 ) ) {
            r.damage = std::min( half, MOST_DAMAGE );
            r.halved = true;
        }
        r.killed = hurt( t, r.damage );
        if ( b.can & RAISES )
            u.many = static_cast<int16_t>( std::min( u.many + r.killed, MOST_MANY ) );
        const int spell = u.kind == UNICORN ? BLIND : u.kind == CYCLOPS ? PARALYZE : NO_SPELL;
        if ( t.many > 0 && spell != NO_SPELL && ( spells || spell == BLIND ) && !chance( 5 ) ) {
            r.tried = true;
            if ( t.closed() || ( t.kind == DWARF && !chance( spell == BLIND ? 4 : 5 ) ) )
                return r;
            r.worked = true;
            if ( t.kind == DWARF && spell == PARALYZE && !chance( 5 ) )
                return r;
            r.cast = true;
            enchant( t, spell, HOLDS );
        }
        return r;
    }

    /* a wide one strikes to the right from his right cell, to the left from the left one, and straight up or down from between them */
    int Battle::strikeFrom( const Unit & u, const int dir ) const
    {
        const int left = std::min<int>( u.cell, u.front() ), right = std::max<int>( u.cell, u.front() );
        return dir <= 2 || dir >= ABOVE ? right : left;
    }
    int Battle::strikeTo( const Unit & u, const int dir ) const
    {
        return beside( strikeFrom( u, dir ), dir == ABOVE ? 5 : dir == BELOW ? 3 : dir );
    }
    int Battle::strikeDir( const Unit & u, const Unit & at ) const
    {
        int dir = -1;
        for ( int d = 0; d < ( u.wide() ? 8 : 6 ); ++d )
            if ( const int c = strikeTo( u, d ); c >= 0 && ( c == at.cell || c == at.front() ) )
                dir = d;
        return dir;
    }
    int Battle::dirOf( const int who, const int at ) const
    {
        return strikeDir( _unit[who], _unit[at] );
    }
    int Battle::behind( const Unit & u, const int dir ) const
    {
        if ( dir < 0 || dir >= ABOVE )
            return -1;
        const int c = strikeTo( u, dir ), other = c < 0 ? -1 : unitAt( beside( c, dir ) );
        return other == unitAt( c ) ? -1 : other;
    }

    bool Battle::swing( const int who, const int at, const int second, Script & s )
    {
        Unit & u = _unit[who];
        int victim[8] = { at }, victims = 1;
        if ( u.breed().can & AROUND ) {
            victims = 0;
            for ( int d = 0; d < 8; ++d ) {
                const int c = strikeTo( u, d ), v = c < 0 ? -1 : unitAt( c );
                if ( v >= 0 && v != who && ( v == at || _unit[v].side != u.side || u.spell == BERSERK ) && std::find( victim, victim + victims, v ) == victim + victims )
                    victim[victims++] = v;
            }
        }
        else if ( second >= 0 )
            victim[victims++] = second;
        const int many = u.many, luck = rollLuck( who );
        if ( luck ) {
            s.say( luck > 0 ? "Good luck shines on the %s" : "Bad luck descends on the %s", called( u, many ) );
            if ( Beat * const b = s.add( Beat::LUCK, who ) )
                b->good = luck > 0;
        }
        if ( Beat * const b = s.add( Beat::SWING, who, at ) )
            b->n = victims > 1;
        /* the line in the bar is written when the strike falls, and before the numbers are known here */
        const int line = s.n;
        s.say( " " );
        Beat * const hit = s.add( Beat::HURT, who, at );
        if ( hit )
            hit->many = u.breed().fire;
        Blow all[8];
        bool worked = false, spells = true;
        int damage = 0, killed = 0, first = 0;
        for ( int i = 0; i < victims; ++i ) {
            all[i] = blow( who, victim[i], true, i ? 0 : luck, spells );
            spells = spells && !all[i].tried;
            worked = worked || all[i].worked;
            damage += all[i].damage;
            killed += all[i].killed;
            if ( victim[i] == at )
                first = i;
            if ( hit )
                hit->hit[hit->n++] = { static_cast<int8_t>( victim[i] ), all[i].killed > 0, _unit[victim[i]].many };
        }
        if ( hit ) {
            char name[24];
            snprintf( name, sizeof name, "%s", called( u, many ) );
            name[0] = static_cast<char>( name[0] - 'a' + 'A' );
            char * const text = s.beat[line].text;
            const bool around = u.breed().can & AROUND;
            if ( !around ) { /* of two the damage of the second and the dead of the first: so the original says it */
                damage = all[victims - 1].damage;
                killed = all[0].killed;
            }
            if ( all[0].halved )
                snprintf( text, sizeof s.beat->text, "%s %s half the enemy troops!", name, many == 1 ? "destroys" : "destroy" );
            else {
                const int n = snprintf( text, sizeof s.beat->text, "%s %s %d Damage.", name, many == 1 ? "does" : "do", damage );
                if ( killed )
                    snprintf( text + n, sizeof s.beat->text - n, "  %d %s %s.", killed, around ? ( killed == 1 ? "creature" : "creatures" ) : called( _unit[at], killed ),
                              killed == 1 ? "perishes" : "perish" );
            }
        }
        if ( u.many != many )
            if ( Beat * const b = s.add( Beat::GROW, who ) )
                b->many = u.many;
        for ( int i = 0; i < victims; ++i )
            if ( const int k = ( first + i ) % victims; all[k].cast )
                if ( Beat * const b = s.add( Beat::MAGIC ) ) {
                    b->many = _unit[victim[k]].spell;
                    b->good = true;
                    b->hit[b->n++] = { static_cast<int8_t>( victim[k] ), false, b->many };
                }
        s.add( Beat::REST, who );
        return worked;
    }

    void Battle::exchange( const int who, const int at, Script & s )
    {
        constexpr int BETWEEN = 80;
        const auto pause = [&s]() {
            if ( Beat * const b = s.add( Beat::PAUSE ) )
                b->many = BETWEEN;
        };
        Unit & u = _unit[who];
        Unit & t = _unit[at];
        const int dir = strikeDir( u, t );
        const bool worked = swing( who, at, u.breed().can & REACHES ? behind( u, dir ) : -1, s );
        if ( t.many > 0 && !worked && !( u.breed().can & NO_ANSWER ) && ( t.breed().can & ALWAYS || !t.answered ) && t.spell != PARALYZE ) {
            t.answered = true;
            int back = dir < ABOVE ? ( dir + 3 ) % 6 : ABOVE + BELOW - dir;
            if ( t.wide() )
                back = u.cell == strikeTo( t, ABOVE ) ? ABOVE : u.cell == strikeTo( t, BELOW ) ? BELOW : back;
            pause();
            swing( at, who, t.breed().can & REACHES ? behind( t, back ) : -1, s );
        }
        if ( u.breed().can & TWICE && u.many > 0 && t.many > 0 && u.spell != PARALYZE ) {
            pause();
            swing( who, at, -1, s );
        }
    }

    void Battle::shoot( const int who, const int at, Script & s )
    {
        Unit & u = _unit[who];
        u.shots = static_cast<int16_t>( std::max( u.shots - 1, 0 ) );
        const int luck = rollLuck( who );
        if ( luck ) {
            s.say( luck > 0 ? "Good luck shines on the %s" : "Bad luck descends on the %s", called( u, u.many ) );
            if ( Beat * const b = s.add( Beat::LUCK, who ) )
                b->good = luck > 0;
        }
        s.add( Beat::SHOT, who, at );
        const Blow r = blow( who, at, false, luck, false );
        char name[24];
        snprintf( name, sizeof name, "%s", called( u, u.many ) );
        name[0] = static_cast<char>( name[0] - 'a' + 'A' );
        if ( r.killed )
            s.say( "%s %s %d Damage.  %d %s %s.", name, u.many == 1 ? "does" : "do", r.damage, r.killed, called( _unit[at], r.killed ), r.killed == 1 ? "perishes" : "perish" );
        else
            s.say( "%s %s %d Damage.", name, u.many == 1 ? "does" : "do", r.damage );
        if ( Beat * const b = s.add( Beat::HURT, who, at ) ) {
            b->many = u.breed().fire;
            b->hit[b->n++] = { static_cast<int8_t>( at ), r.killed > 0, _unit[at].many };
        }
        s.add( Beat::REST, who );
    }

    void Battle::act( const int who, const Action & wish, Script & s )
    {
        Action a = can( who, wish ) ? wish : Action{};
        if ( a.what != Action::MOVE && a.what != Action::STRIKE )
            a.to = -1;
        Unit & u = _unit[who];
        if ( a.to >= 0 ) {
            if ( Beat * const b = s.add( u.flies() ? Beat::FLY : Beat::WALK, who ) )
                b->n = static_cast<uint8_t>( wayOf( who, a.to, b->path ) );
            u.cell = a.to;
        }
        if ( a.what == Action::STRIKE )
            exchange( who, a.at, s );
        else if ( a.what == Action::SHOOT ) {
            shoot( who, a.at, s );
            if ( u.kind == ELF && _unit[a.at].many > 0 )
                shoot( who, a.at, s );
        }
        else if ( a.what == Action::FLEE || a.what == Action::YIELD ) {
            _fled = u.side;
            _sold = a.what == Action::YIELD;
        }
        if ( u.spell == BERSERK && u.many > 0 && ( a.what == Action::STRIKE || a.what == Action::SHOOT ) ) {
            clear( u );
            s.add( Beat::CALM, who );
        }
        _last = u.side;
        const int morale = moraleOf( who );
        if ( a.what == Action::PASS || u.again || u.many <= 0 || winner() >= 0 || morale <= 0 || static_cast<int>( chance( 24 ) ) >= morale )
            return;
        u.again = true;
        if ( !u.able() )
            return;
        _more = true;
        s.say( "High morale enables the %s to attack again.", called( u, u.many ) );
        if ( Beat * const b = s.add( Beat::MORALE, who ) )
            b->good = true;
    }

    /* ---- sieges ---- */
    /* first at the second and the fourth part, until both are hit, and then at any that still stands */
    void Battle::hurl( Script & s )
    {
        constexpr uint32_t OF = 151, AT_ONCE = 30, AT_ONCE_COMPUTER = 45;
        for ( ; _stones > 0; --_stones ) {
            int8_t row[ROWS];
            uint32_t n = 0;
            for ( const int i : { 1, 3 } )
                if ( _wall[i] == WHOLE_WALL )
                    row[n++] = static_cast<int8_t>( i );
            for ( int i = 0, any = !n; i < ROWS && any; ++i )
                if ( _wall[i] )
                    row[n++] = static_cast<int8_t>( i );
            if ( !n )
                continue;
            const int at = row[chance( n )];
            _wall[at] = static_cast<int8_t>( chance( OF ) < ( computer( 0 ) ? AT_ONCE_COMPUTER : AT_ONCE ) ? 0 : _wall[at] - 1 );
            if ( !_wall[at] )
                _blocked &= ~bit( at * COLS + WALL );
            if ( Beat * const b = s.add( Beat::STONE, -1, at ) )
                b->many = _wall[at];
        }
    }
    /* at those who can shoot, with or without arrows, then at the flyers, then at the others */
    void Battle::shootDown( Script & s )
    {
        constexpr int ATTACK = 2, LEAST = 2;
        const Keep & k = _army[1].keep;
        _tower = false;
        int at = -1, group = -1;
        for ( int i = 0; i < _units; ++i ) {
            const Unit & u = _unit[i];
            if ( u.side || u.many <= 0 )
                continue;
            const int g = u.breed().shots ? 2 : u.flies();
            if ( g > group || ( g == group && worth( i ) > worth( at ) ) ) {
                at = i;
                group = g;
            }
        }
        if ( at < 0 )
            return;
        int damage = 0;
        for ( int i = 0; i < k.power; ++i )
            damage += LEAST + static_cast<int>( chance( 2 ) );
        const Hero * const h = _army[1].hero;
        const int attack = ATTACK + ( h ? h->skillOf( 0 ) : 0 ) + k.floors;
        damage = std::max( damage * FORCE[std::clamp( attack - defenseOf( at ), -16, 17 ) + 16] / 100, 1 );
        Unit & u = _unit[at];
        const int killed = hurt( u, damage );
        if ( killed )
            s.say( "Garrison does %d Damage. %d %s %s.", damage, killed, called( u, killed ), killed == 1 ? "perishes" : "perish" );
        else
            s.say( "Garrison does %d Damage.", damage );
        s.add( Beat::BOLT, -1, at );
        if ( Beat * const b = s.add( Beat::HURT, -1, at ) ) {
            b->many = PHYSICAL;
            b->hit[b->n++] = { static_cast<int8_t>( at ), killed > 0, u.many };
        }
    }
    /* a shot crosses the wall in the row of who shoots, or half way to the other's if that is two rows off or more */
    int Battle::cover( const int who, const int at ) const
    {
        constexpr int COVERS = 4;
        const int from = _unit[who].cell, to = _unit[at].cell;
        if ( !siege() || from % COLS >= WALL || to % COLS <= WALL )
            return 0;
        return _wall[from / COLS + ( to / COLS - from / COLS ) / 2] ? COVERS : 0;
    }
    /* on foot, and no way to anybody: before the wall in his own row */
    Action Battle::toWall( const int who, const Search & s ) const
    {
        const Unit & u = _unit[who];
        const int cell = u.cell / COLS * COLS + WALL - 1;
        if ( !siege() || u.side || u.cell >= cell || unitAt( cell ) >= 0 )
            return {};
        for ( const int to : { cell, cell - 1 } )
            if ( s.dist[to] > 0 && ( to == cell || u.wide() ) )
                return { Action::MOVE, static_cast<int8_t>( along( who, to, s ) ), -1 };
        return {};
    }

    /* ---- magic ---- */
    namespace
    {
        constexpr int damageOf( const int spell ) /* of each point of power */
        {
            return spell == LIGHTNING || spell == STORM || spell == METEORS ? 25 : spell == FIREBALL ? 10 : spell == ARMAGEDDON ? 50 : 0;
        }
        constexpr int RAISED = 50; /* hit points for each point of power */
        constexpr int DWARF_HOLDS = 5, DWARF_HOLDS_AREA = 4; /* one of so many */
    }
    Battle::Aim Battle::aimOf( const int spell )
    {
        switch ( spell ) {
        case BLESS:
        case PROTECTION:
        case HASTE:
        case ANTI_MAGIC:
        case RESURRECT:
            return ON_MINE;
        case SLOW:
        case CURSE:
        case BLIND:
        case BERSERK:
        case PARALYZE:
        case LIGHTNING:
        case TURN_UNDEAD:
            return ON_ENEMY;
        case FIREBALL:
        case METEORS:
            return ON_CELL;
        case TELEPORT:
            return ON_JUMP;
        default:
            return NO_AIM;
        }
    }
    int Battle::powerOf( const int side ) const
    {
        return std::max( _army[side].hero ? _army[side].hero->skillOf( CASTS ) : 0, 1 );
    }
    int Battle::jumpTo( const int who, const int cell ) const
    {
        const Unit & u = _unit[who];
        const uint64_t held = taken( who );
        const int back = u.side ? cell + 1 : cell - 1;
        if ( cell < 0 || cell >= FIELD || unitAt( cell ) >= 0 )
            return -1;
        return fits( u, cell, held ) ? cell : u.wide() && back >= 0 && back / COLS == cell / COLS && fits( u, back, held ) ? back : -1;
    }
    bool Battle::canCast( const int side, const Cast & c ) const
    {
        const Hero * const h = _army[side].hero;
        if ( !h || !h->book || _cast[side] || c.spell >= SPELLS || !SPELL[c.spell].fight || !h->timesOf( c.spell ) || winner() >= 0 )
            return false;
        const Aim aim = aimOf( c.spell );
        if ( aim == NO_AIM )
            return true;
        if ( aim == ON_CELL )
            return c.to >= 0 && c.to < FIELD;
        if ( c.at < 0 || c.at >= _units || _unit[c.at].many <= 0 || ( _unit[c.at].side == side ) != ( aim != ON_ENEMY ) )
            return false;
        if ( c.spell == TURN_UNDEAD )
            return _unit[c.at].breed().can & DEAD;
        return aim != ON_JUMP || ( c.to >= 0 && c.to < FIELD && fits( _unit[c.at], c.to, taken( c.at ) ) );
    }
    bool Battle::canAim( const int side, const Cast & c ) const
    {
        return canCast( side, c ) && ( c.at < 0 || !_unit[c.at].closed() );
    }
    bool Battle::resists( const Unit & u, const int spell )
    {
        if ( u.breed().can & IMMUNE || ( u.spell == ANTI_MAGIC && spell != ANTI_MAGIC ) )
            return true;
        if ( u.kind != DWARF )
            return false;
        if ( spell == FIREBALL || spell == STORM || spell == METEORS || spell == ARMAGEDDON )
            return !chance( DWARF_HOLDS_AREA );
        return ( spell == LIGHTNING || spell == SLOW || spell == CURSE || spell == BERSERK || spell == PARALYZE ) && !chance( DWARF_HOLDS );
    }

    bool Battle::cast( const int side, const Cast & c, Script & s )
    {
        if ( !canCast( side, c ) )
            return false;
        _army[side].hero->cast( c.spell );
        _cast[side] = true;
        const int power = powerOf( side ), damage = damageOf( c.spell ) * power;
        const Aim aim = aimOf( c.spell );
        const auto quiet = [&] { /* the bar is empty after a spell of which there is nothing to tell; not after the computer's */
            if ( !computer( side ) )
                s.say( "%s", "" );
        };
        const auto magic = [&]( const int who, const int then ) {
            if ( Beat * const b = s.add( Beat::MAGIC ) ) {
                b->many = c.spell;
                b->hit[b->n++] = { static_cast<int8_t>( who ), false, static_cast<int16_t>( then ) };
            }
        };
        if ( aim == ON_MINE || aim == ON_ENEMY ) {
            Unit & u = _unit[c.at];
            if ( resists( u, c.spell ) ) {
                const bool told = c.spell == LIGHTNING || c.spell == SLOW || c.spell == CURSE || c.spell == TURN_UNDEAD || c.spell == BERSERK || c.spell == PARALYZE;
                if ( told && ( u.breed().can & IMMUNE || u.kind == DWARF ) )
                    s.say( "%s", u.kind == DWARF ? "The Dwarves' magic resistance canceled the spell!" : "Dragons are not affected by magic!" );
                if ( told && s.n && s.beat[s.n - 1].what == Beat::SAY )
                    s.beat[s.n - 1].good = true;
                else
                    quiet();
                return true;
            }
            const int many = u.many;
            if ( c.spell == LIGHTNING || c.spell == TURN_UNDEAD ) {
                if ( c.spell == LIGHTNING )
                    s.say( "The lightning bolt does %d damage to the %s.", damage, called( u, many ) );
                else
                    quiet();
                magic( c.at, u.spell );
                const int killed = hurt( u, c.spell == LIGHTNING ? damage : ( many - 1 ) * u.breed().health + u.top );
                if ( Beat * const b = s.add( Beat::HURT, -1, c.at ) ) {
                    b->many = c.spell == LIGHTNING ? RED_FIRE : PHYSICAL;
                    b->hit[b->n++] = { c.at, killed > 0, u.many };
                }
            }
            else if ( c.spell == RESURRECT ) { /* ghosts may be more than they were */
                u.many = static_cast<int16_t>( std::min<int>( std::max( u.first, u.many ), u.many + RAISED * power / u.breed().health ) );
                const int more = u.many - many;
                s.say( "%d %s %s from the dead!", more, called( u, std::max( more, 1 ) ), more > 1 ? "rise" : "rises" );
                magic( c.at, u.spell );
                if ( Beat * const b = s.add( Beat::GROW, c.at ) )
                    b->many = u.many;
            }
            else {
                enchant( u, c.spell, power );
                if ( c.spell == HASTE ) /* he may be the next one */
                    _speed = FASTEST;
                quiet();
                magic( c.at, c.spell );
            }
            return true;
        }
        if ( aim == ON_JUMP ) {
            quiet();
            s.add( Beat::JUMP, c.at, c.to );
            _unit[c.at].cell = c.to;
            return true;
        }
        if ( !damage ) { /* dispel, cure: over all of them at once */
            quiet();
            Beat * const b = s.add( Beat::MAGIC );
            if ( b )
                b->many = c.spell;
            for ( int i = 0; i < _units; ++i )
                if ( Unit & u = _unit[i]; u.many > 0 && ( c.spell == DISPEL ? u.spell != NO_SPELL && u.spell != ANTI_MAGIC : u.side == side && harms( u.spell ) ) ) {
                    clear( u );
                    if ( b )
                        b->hit[b->n++] = { static_cast<int8_t>( i ), false, NO_SPELL };
                }
            return true;
        }
        uint64_t cells = aim == ON_CELL ? bit( c.to ) : ~uint64_t( 0 );
        for ( int d = 0; d < 6 && aim == ON_CELL; ++d )
            if ( const int n = beside( c.to, d ); n >= 0 )
                cells |= bit( n );
        Beat hits;
        hits.n = 0;
        for ( int i = 0; i < _units; ++i )
            if ( Unit & u = _unit[i]; u.many > 0 && cells & ( bit( u.cell ) | bit( u.front() ) ) && !resists( u, c.spell ) ) {
                const int killed = hurt( u, damage );
                hits.hit[hits.n++] = { static_cast<int8_t>( i ), killed > 0, u.many };
            }
        if ( hits.n )
            s.say( "The %s does %d damage.", c.spell == FIREBALL ? "fireball" : c.spell == METEORS ? "meteor shower" : c.spell == STORM ? "elemental storm" : "armaggedon", damage );
        else
            quiet();
        if ( Beat * const b = s.add( Beat::AREA, -1, c.to ) )
            b->many = c.spell;
        if ( hits.n )
            if ( Beat * const b = s.add( Beat::HURT ) ) {
                b->many = c.spell == STORM ? ELECTRIC : c.spell == METEORS ? PHYSICAL : RED_FIRE;
                b->n = hits.n;
                std::copy( hits.hit, hits.hit + hits.n, b->hit );
            }
        return true;
    }

    /* ---- what the computer casts: the spell that is worth the most, and of two the one learnt first ---- */
    int Battle::inOrder( const int side, uint8_t to[MOST_UNITS] ) const
    {
        int n = 0;
        for ( int c = 0; c < FIELD; ++c )
            for ( int i = 0; i < _units; ++i )
                if ( const Unit & u = _unit[i]; u.side == side && u.many > 0 && std::min<int>( u.cell, u.front() ) == c )
                    to[n++] = static_cast<uint8_t>( i );
        return n;
    }
    /* the original counts in floats and cuts each product */
    int32_t Battle::effectWorth( const Unit & u, const int spell ) const
    {
        if ( u.closed() )
            return 0;
        const double all = static_cast<double>( u.many ) * worthOf( u.kind );
        const auto part = [all]( const float w, const double times = 1 ) { return static_cast<int32_t>( all * static_cast<double>( w ) * times ); };
        const int speed = u.spell == BLIND ? 0 : u.speed();
        const bool shooter = u.breed().shots;
        int32_t v = 0;
        switch ( spell ) {
        case SLOW:
            v = shooter ? 0 : part( -.11f, u.flies() ? 3 : speed - 1 );
            break;
        case HASTE:
            v = u.flies() || shooter || speed > 2 ? 0 : part( .33f, speed < 2 ? 1 : .5 );
            break;
        case BLIND:
        case BERSERK:
            v = part( -.6f );
            break;
        case PARALYZE:
            v = part( -.7f );
            break;
        case CURSE:
            v = part( -.18f );
            break;
        case BLESS:
            v = part( .18f );
            break;
        case PROTECTION:
            v = part( .24f );
            break;
        case ANTI_MAGIC:
            v = part( .15f );
            break;
        default:
            break;
        }
        return v < 0 && u.kind == DWARF ? static_cast<int32_t>( v * .75 ) : v;
    }
    int32_t Battle::damageWorth( const int side, const int spell, const uint8_t * const hit, const int hits, const int damage ) const
    {
        constexpr int32_t THE_END = 100000000;
        int64_t partly[2] = {}, whole[2] = {};
        int gone[2] = {}, all[2] = {};
        for ( int i = 0; i < _units; ++i )
            ++all[_unit[i].side];
        for ( int i = 0; i < hits; ++i ) {
            const Unit & u = _unit[hit[i]];
            if ( u.closed() )
                continue;
            const int d = u.kind == DWARF ? damage * 3 / 4 : damage, health = u.breed().health, wound = health - u.top;
            int kills = d / health, rest = d % health;
            if ( rest + wound >= health ) {
                ++kills;
                rest -= u.top;
            }
            if ( u.many <= kills ) {
                kills = u.many;
                rest = 0;
                ++gone[u.side];
            }
            const int value = worthOf( u.kind );
            partly[u.side] += static_cast<int64_t>( ( static_cast<double>( kills ) * health + rest * .75 ) * value / health );
            whole[u.side] += static_cast<int64_t>( kills ) * value;
        }
        const int foe = 1 - side;
        if ( gone[0] < all[0] && gone[1] < all[1] )
            return static_cast<int32_t>( partly[foe] - partly[side] );
        return whole[side] > 0 ? static_cast<int32_t>( whole[foe] - whole[side] ) : THE_END - ( spell == LIGHTNING ? 350 : spell == FIREBALL ? 500 : spell == METEORS ? 700 : spell == STORM ? 1700 : 2000 );
    }
    Cast Battle::wish( const int side ) const
    {
        const Hero * const h = _army[side].hero;
        Cast best;
        int32_t most = 0;
        if ( !h || !h->book || _cast[side] )
            return best;
        const auto take = [&]( const int32_t v, const int spell, const int at, const int to ) {
            if ( v <= most )
                return;
            most = v;
            best = { static_cast<uint8_t>( spell ), static_cast<int8_t>( at ), static_cast<int8_t>( to ) };
        };
        const int power = powerOf( side ), shift = power < 3 ? 3 - power : 0, foe = 1 - side;
        uint8_t who[2][MOST_UNITS];
        const int n[2] = { inOrder( 0, who[0] ), inOrder( 1, who[1] ) };
        for ( int p = 0; p < h->spells; ++p ) {
            const int spell = h->page[p].spell, damage = damageOf( spell ) * power;
            const Aim aim = aimOf( spell );
            if ( !SPELL[spell].fight || aim == ON_JUMP )
                continue;
            if ( spell == DISPEL || spell == CURE ) {
                int32_t v = 0;
                for ( int i = 0; i < _units; ++i )
                    if ( const Unit & u = _unit[i]; u.many > 0 && u.spell != NO_SPELL && ( spell == DISPEL || ( u.side == side && harms( u.spell ) ) ) )
                        v += u.side == side ? -effectWorth( u, u.spell ) : effectWorth( u, u.spell );
                take( v, spell, -1, -1 );
            }
            else if ( aim == NO_AIM ) {
                uint8_t all[MOST_UNITS];
                int k = 0;
                for ( int i = 0; i < _units; ++i )
                    if ( _unit[i].many > 0 )
                        all[k++] = static_cast<uint8_t>( i );
                take( damageWorth( side, spell, all, k, damage ), spell, -1, -1 );
            }
            else if ( aim == ON_CELL ) /* whom it would hit in the middle he does not count */
                for ( int c = 0; c < FIELD; ++c ) {
                    uint8_t hit[MOST_UNITS];
                    int k = 0;
                    for ( int d = 0; d < 6; ++d )
                        if ( const int i = unitAt( beside( c, d ) ); i >= 0 && std::find( hit, hit + k, i ) == hit + k )
                            hit[k++] = static_cast<uint8_t>( i );
                    take( damageWorth( side, spell, hit, k, damage ), spell, -1, c );
                }
            else if ( spell != ANTI_MAGIC || _army[foe].hero )
                for ( int k = 0, on = aim == ON_MINE ? side : foe; k < n[on]; ++k ) {
                    const int i = who[on][k];
                    const Unit & u = _unit[i];
                    int32_t v = 0;
                    if ( spell == LIGHTNING )
                        v = damageWorth( side, spell, &who[on][k], 1, damage );
                    else if ( spell == TURN_UNDEAD )
                        v = u.breed().can & DEAD && u.spell != ANTI_MAGIC ? worth( i ) : 0;
                    else if ( spell == RESURRECT )
                        v = u.closed() ? 0 : std::max( std::min( RAISED * power / u.breed().health, u.first - u.many ), 0 ) * worthOf( u.kind );
                    else {
                        const int32_t then = effectWorth( u, spell ) >> shift, now = effectWorth( u, u.spell );
                        v = aim == ON_MINE ? then - now : now - then;
                    }
                    take( v, spell, i, -1 );
                }
        }
        return best;
    }

    /* ---- berserk: he strikes whoever stands beside him, or goes a step somewhere ---- */
    bool Battle::rages( const int who, const bool commanded, Action & a )
    {
        const Unit & u = _unit[who];
        a = {};
        if ( u.spell != BERSERK )
            return false;
        int cell[2 * FIELD], n = 0;
        for ( const int c : { static_cast<int>( u.cell ), u.front() } ) /* a cell counts once, one who has two of them twice */
            for ( int d = 0; d < 6; ++d )
                if ( const int b = beside( c, d ), i = unitAt( b ); i >= 0 && i != who && std::find( cell, cell + n, b ) == cell + n )
                    cell[n++] = b;
        if ( n ) {
            a = { Action::STRIKE, -1, static_cast<int8_t>( unitAt( cell[chance( n )] ) ) };
            return true;
        }
        if ( u.flies() ) {
            for ( int c = 0; c < FIELD; ++c )
                if ( const int i = unitAt( c ); i >= 0 && i != who && landing( who, i ) >= 0 )
                    cell[n++] = c;
            if ( n ) {
                const int at = unitAt( cell[chance( n )] );
                a = { Action::STRIKE, static_cast<int8_t>( landing( who, at ) ), static_cast<int8_t>( at ) };
            }
            return true;
        }
        const uint64_t r = reach( who );
        for ( int d = 0; d < 6; ++d )
            if ( const int c = beside( u.cell, d ); !commanded || ( c >= 0 && r & bit( c ) ) )
                cell[n++] = c;
        const int to = n ? cell[chance( n )] : -1;
        if ( to < 0 || !( r & bit( to ) ) )
            return false;
        a = { Action::MOVE, static_cast<int8_t>( to ), -1 };
        return true;
    }
    /* a hero whose artifacts are worth it saves them when he sees no hope; not from his own town */
    bool Battle::despairs( const int side ) const
    {
        const Army & a = _army[side];
        if ( !a.flees || !a.hero || !a.computer || ( side && a.keep.town ) )
            return false;
        int32_t treasure = 0, force[2];
        for ( int i = 0; i < a.hero->relics; ++i )
            treasure += relicWorth( a.hero->bag[i] );
        if ( treasure < 1000 )
            return false;
        for ( int k = 0; k < 2; ++k ) {
            Stack now[STACKS] = {};
            int n = 0;
            for ( int i = 0; i < _units && n < STACKS; ++i )
                if ( const Unit & u = _unit[i]; u.side == k && u.many > 0 )
                    now[n++] = { u.kind, static_cast<int16_t>( u.spent || u.acted ? u.many : std::min( u.many * 6 / 5, 32000 ) ) };
            force[k] = forceOf( now, _army[k].hero );
            if ( k && _army[1].keep.town )
                force[k] = force[k] / 10 * 11;
        }
        const float mine = static_cast<float>( force[side] ), sum = mine + static_cast<float>( force[1 - side] ) * 1.1f;
        if ( sum <= 0 || mine > 40000 )
            return false;
        const float hope = .16f + ( treasure > 10000 ? .06f : treasure > 5000 ? .05f : .04f ) - ( mine > 30000 ? .08f : mine > 15000 ? .06f : mine > 5000 ? .04f : mine > 2500 ? .02f : 0 )
                           + ( a.hero->experience >= 200000 ? .03f : 0 ) - ( side ? 0 : .06f ) - 2 * .03f;
        return mine < hope * sum;
    }

    void Battle::play( const int who, Script & s )
    {
        Action a;
        const int side = _unit[who].side;
        if ( !rages( who, false, a ) ) {
            a = {};
            if ( despairs( side ) ) {
                act( who, { Action::FLEE, -1, -1 }, s );
                return;
            }
            const Cast c = wish( side );
            const bool done = c.spell != NO_SPELL && cast( side, c, s );
            if ( done && ( winner() >= 0 || _unit[who].many <= 0 ) )
                a = {};
            else if ( !done || !rages( who, false, a ) )
                a = choose( who );
        }
        act( who, a, s );
    }

    /* ---- the computer ---- */
    int32_t Battle::worth( const int who ) const
    {
        return _unit[who].many * worthOf( _unit[who].kind );
    }
    void Battle::sort( Few & f, const bool lowest ) const
    {
        for ( int i = 1; i < f.n; ++i ) /* few, and those that are equal stay as they are */
            for ( int k = i; k; --k ) {
                const int32_t a = worth( f.who[k - 1] ), b = worth( f.who[k] );
                if ( lowest ? b >= a : b <= a )
                    break;
                std::swap( f.who[k - 1], f.who[k] );
            }
    }
    int Battle::nearest( const int who, const Few & f ) const
    {
        int best = -1, least = 0;
        for ( int i = 0; i < f.n; ++i ) {
            const int a = _unit[who].cell, b = _unit[f.who[i]].cell, dx = std::abs( feetX( a ) - feetX( b ) ), dy = std::abs( feetY( a ) - feetY( b ) );
            const int d = std::max( dx, dy ) + std::min( dx, dy ) / 2;
            if ( best < 0 || d < least ) {
                best = f.who[i];
                least = d;
            }
        }
        return best;
    }
    int Battle::besideAt( const int who, const int at, const Search & s ) const
    {
        for ( int i = 1; i < s.n; ++i )
            if ( touches( _unit[who], s.order[i], _unit[at] ) )
                return s.order[i];
        return -1;
    }
    int Battle::along( const int who, int goal, const Search & s ) const
    {
        while ( s.dist[goal] > _unit[who].speed() )
            goal = s.from[goal];
        return goal;
    }
    /* where a flyer comes down: on the side from which he comes, or as near to it as there is place */
    int Battle::landing( const int who, const int at ) const
    {
        static const uint8_t ASIDE[2][3][6] = { { { 5, 4, 0, 3, 1, 2 }, { 4, 5, 3, 0, 2, 1 }, { 3, 4, 2, 5, 1, 0 } }, { { 0, 1, 5, 2, 4, 3 }, { 1, 0, 2, 5, 3, 4 }, { 2, 1, 3, 0, 5, 4 } } };
        static const uint8_t STRAIGHT[2][2][6] = { { { 0, 5, 1, 4, 2, 3 }, { 5, 0, 4, 1, 3, 2 } }, { { 2, 3, 1, 4, 0, 5 }, { 3, 2, 4, 1, 5, 0 } } };
        const Unit & u = _unit[who];
        const Unit & t = _unit[at];
        const uint64_t r = reach( who );
        for ( int k = 0; k < 1 + t.wide(); ++k ) {
            const int cell = k ? t.cell : t.front(), dx = u.cell % COLS - cell % COLS, dy = u.cell / COLS - cell / COLS;
            const uint8_t * const order = dx ? ASIDE[dx > 0][1 + ( dy > 0 ) - ( dy < 0 )] : STRAIGHT[dy >= 0][cell / COLS & 1];
            for ( int i = 0; i < 6; ++i ) {
                const int land = beside( cell, order[i] );
                if ( land < 0 )
                    continue;
                if ( r & bit( land ) )
                    return land;
                const int back = u.side ? land + 1 : land - 1;
                if ( u.wide() && back >= 0 && back / COLS == land / COLS && r & bit( back ) )
                    return back;
            }
        }
        return -1;
    }
    bool Battle::strikeFirst( const int who, const Few & f, const Search & s, Action & a ) const
    {
        const Unit & u = _unit[who];
        for ( int i = 0; i < f.n; ++i ) {
            const int at = f.who[i];
            a = { Action::STRIKE, -1, static_cast<int8_t>( at ) };
            if ( touch( who, at ) )
                return true;
            const int to = u.flies() ? landing( who, at ) : besideAt( who, at, s );
            if ( to < 0 || ( !u.flies() && s.dist[to] > u.speed() ) )
                continue;
            a.to = static_cast<int8_t>( to );
            return true;
        }
        return false;
    }
    /* who has come to stand beside an enemy strikes him */
    Action Battle::engage( const int who, const Action & a, const Search & s ) const
    {
        if ( a.what != Action::MOVE )
            return a;
        for ( int d = 0; d < 6; ++d ) {
            const int at = unitAt( beside( a.to, d ) );
            if ( at < 0 || _unit[at].side == _unit[who].side )
                continue;
            if ( touch( who, at ) )
                return { Action::STRIKE, -1, static_cast<int8_t>( at ) };
            const int to = besideAt( who, at, s );
            if ( to < 0 )
                return a;
            if ( s.dist[to] > _unit[who].speed() )
                return { Action::MOVE, static_cast<int8_t>( along( who, to, s ) ), -1 };
            return { Action::STRIKE, static_cast<int8_t>( to ), static_cast<int8_t>( at ) };
        }
        return a;
    }
    /* towards one; to his feet, and if there is no way to his other cell. false: there is none at all */
    bool Battle::walkTo( const int who, const int at, const Search & s, Action & a ) const
    {
        a = {};
        if ( at < 0 )
            return false;
        if ( touch( who, at ) )
            return true;
        for ( const int cell : { static_cast<int>( _unit[at].cell ), _unit[at].front() } )
            for ( int i = 1; i < s.n; ++i )
                if ( touches( _unit[who], s.order[i], cell ) ) {
                    a = { Action::MOVE, static_cast<int8_t>( along( who, s.order[i], s ) ), -1 };
                    return true;
                }
        return false;
    }
    Action Battle::walkOn( const int who, const Few * const order[3], const Search & s ) const
    {
        Action a;
        for ( int i = 0; i < 3; ++i )
            if ( walkTo( who, nearest( who, *order[i] ), s, a ) )
                return a;
        return toWall( who, s );
    }
    /* those on foot stay before their shooters, if these are worth more than a fifth of all and no less than the enemy's */
    bool Battle::guards( const int who ) const
    {
        int64_t ours = 0, all = 0, theirs = 0;
        for ( int i = 0; i < _units; ++i ) {
            if ( _unit[i].many <= 0 )
                continue;
            const bool mine = _unit[i].side == _unit[who].side, shooter = _unit[i].shots > 0;
            if ( mine )
                all += worth( i );
            if ( shooter )
                ( mine ? ours : theirs ) += worth( i );
        }
        if ( siege() ) /* the tower counts as one who shoots */
            ( _unit[who].side ? ours : theirs ) += 100 * _army[1].keep.power;
        return ours > ( all + 4 ) / 5 && theirs <= ours;
    }

    Action Battle::choose( const int who ) const
    {
        const Unit & u = _unit[who];
        const bool ghost = u.kind == GHOST;
        Few shooters, flyers, others, near, own;
        for ( int i = 0; i < _units; ++i ) {
            const Unit & t = _unit[i];
            if ( t.many <= 0 || i == who )
                continue;
            if ( t.side == u.side ) {
                if ( t.shots > 0 )
                    own.who[own.n++] = static_cast<int8_t>( i );
                continue;
            }
            Few & f = t.shots > 0 ? shooters : t.flies() ? flyers : others;
            f.who[f.n++] = static_cast<int8_t>( i );
            if ( touch( who, i ) )
                near.who[near.n++] = static_cast<int8_t>( i );
        }
        sort( near, ghost );
        const bool flies = u.flies();
        if ( near.n && !flies )
            return { Action::STRIKE, -1, near.who[0] };
        if ( u.shots > 0 ) {
            sort( shooters, ghost );
            sort( flyers, ghost );
            const int at = shooters.n ? shooters.who[0] : flyers.n ? flyers.who[0] : nearest( who, others );
            return at < 0 ? Action{} : Action{ Action::SHOOT, -1, static_cast<int8_t>( at ) };
        }
        Search s;
        search( who, s );
        const Few * const order[3] = { &shooters, flies ? &flyers : &others, flies ? &others : &flyers };
        if ( !flies && guards( who ) ) {
            Action a;
            const int shooter = nearest( who, own );
            if ( shooter >= 0 ) {
                const Unit & t = _unit[shooter];
                const int front = t.front(), before = beside( front, t.side ? 4 : 1 );
                if ( before >= 0 && s.dist[before] > 0 )
                    return engage( who, { Action::MOVE, static_cast<int8_t>( along( who, before, s ) ), -1 }, s );
                if ( walkTo( who, shooter, s, a ) )
                    return engage( who, a, s );
            }
            return engage( who, walkOn( who, order, s ), s );
        }
        Few sorted[3] = { *order[0], *order[1], *order[2] };
        Action a;
        for ( Few & f : sorted ) {
            sort( f, ghost );
            if ( strikeFirst( who, f, s, a ) )
                return a;
        }
        return flies ? Action{} : engage( who, walkOn( who, order, s ), s );
    }
}
