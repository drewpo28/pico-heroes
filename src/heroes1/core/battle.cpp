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
        constexpr int FASTEST = 4, HOLDS = 3 /* rounds */, MOST_DAMAGE = 32000, MOST_MANY = 32000;
        constexpr int ABOVE = 6, BELOW = 7; /* directions of a wide one */
        constexpr int HERO_COUNTS = 500;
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
        _last = 1; /* so the attacker begins */
        _first = true;
        _more = false;
        _blocked = 0;
        const auto put = [this]( const int side, const int slot, const int row, const int kind, const int many ) {
            if ( many <= 0 )
                return;
            Unit & u = _unit[_units++];
            u = {};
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
        for ( int i = 0; i < _units; ++i ) {
            Unit & u = _unit[i];
            u.answered = u.spent = u.acted = u.again = false;
            if ( u.breed().can & REGROWS && u.many > 0 )
                u.top = u.breed().health;
            if ( u.spell && --u.rounds <= 0 )
                clear( u );
        }
    }

    /* the least damage of a paralysed one stays with him; the original does it so */
    void Battle::clear( Unit & u )
    {
        if ( u.spell == BLIND )
            u.roll = 0;
        u.spell = NO_SPELL;
    }

    int Battle::winner() const
    {
        if ( _fled >= 0 )
            return 1 - _fled;
        bool alive[2] = {};
        for ( int i = 0; i < _units; ++i )
            alive[_unit[i].side] = alive[_unit[i].side] || _unit[i].many > 0;
        return alive[0] == alive[1] ? ( alive[0] ? -1 : 1 ) : alive[0] ? 0 : 1;
    }

    int32_t Battle::experienceFor( const int side ) const
    {
        int32_t sum = 0;
        for ( int i = 0; i < _units; ++i )
            if ( const Unit & u = _unit[i]; u.side != side && u.first > u.many ) {
                const int32_t health = ( u.first - u.many ) * u.breed().health;
                sum += u.kind == TROLL ? health * 5 / 4 : u.kind == CYCLOPS ? health * 3 / 4 : health;
            }
        return sum + ( _army[1 - side].hero && _fled < 0 ? HERO_COUNTS : 0 );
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
        if ( _now >= 0 ) /* what he had more is lost */
            _unit[_now].acted = _unit[_now].spent = true;
        _more = false;
        _now = -1;
        for ( int tries = 0; _now < 0 && tries < 16; ++tries ) { /* so long all of them may be blind */
            for ( int k = 0; k < FASTEST && _now < 0; ++k ) {
                const int speed = ( _speed - 1 - k + FASTEST ) % FASTEST + 1;
                for ( int j = 0; j < 2 * _units && _now < 0; ++j )
                    if ( const Unit & u = _unit[j % _units]; u.side == ( j < _units ? 1 - _last : _last ) && u.able() && u.breed().speed == speed )
                        _now = j % _units;
            }
            if ( _now < 0 )
                round();
        }
        if ( _now < 0 )
            return OVER;
        Unit & u = _unit[_now];
        _speed = u.breed().speed;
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
        return u.breed().can & DEAD ? 0 : std::clamp( _mixed[u.side] + ( h ? h->morale() : 0 ), -3, 3 );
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
        return _unit[who].breed().defense + ( h ? h->skillOf( 1 ) : 0 );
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
        if ( u.breed().can & FLIES ) {
            const uint64_t held = taken( who );
            for ( int c = 0; c < FIELD; ++c )
                if ( c != u.cell && fits( u, c, held ) )
                    r |= bit( c );
            return r;
        }
        Search s;
        search( who, s );
        for ( int i = 1; i < s.n; ++i )
            if ( s.dist[s.order[i]] <= u.breed().speed )
                r |= bit( s.order[i] );
        return r;
    }
    int Battle::wayOf( const int who, const int to, int8_t path[FIELD] ) const
    {
        if ( _unit[who].breed().can & FLIES ) {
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
        const bool foe = a.at >= 0 && a.at < _units && _unit[a.at].many > 0 && _unit[a.at].side != u.side;
        switch ( a.what ) {
        case Action::PASS:
            return true;
        case Action::FLEE:
            return _army[u.side].hero;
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
        if ( u.many && u.spell ) { /* it wakes him, and that is his turn */
            u.spent = true;
            u.answered = u.answered || u.spell == PARALYZED;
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
        if ( u.roll < 0 || b.least == b.most )
            sum = u.many * b.least;
        else
            for ( int i = 0; i < u.many; ++i )
                sum += b.least + chance( b.most - b.least + 1 );
        /* hundredths times four, so a half of a half is still whole */
        sum *= FORCE[std::clamp( attackOf( who ) - defenseOf( at ), -16, 17 ) + 16] * 4;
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
        const int spell = u.kind == UNICORN ? BLIND : u.kind == CYCLOPS ? PARALYZED : NO_SPELL;
        if ( t.many > 0 && spell && ( spells || spell == BLIND ) && !chance( 5 ) ) {
            r.tried = true;
            if ( t.breed().can & IMMUNE || ( t.kind == DWARF && !chance( spell == BLIND ? 4 : 5 ) ) )
                return r;
            r.worked = true;
            if ( t.kind == DWARF && spell == PARALYZED && !chance( 5 ) )
                return r;
            r.cast = true;
            clear( t );
            t.spell = static_cast<uint8_t>( spell );
            t.rounds = HOLDS;
            t.roll = -1;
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
                if ( v >= 0 && _unit[v].side != u.side && std::find( victim, victim + victims, v ) == victim + victims )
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
                if ( Beat * const b = s.add( Beat::SPELL, victim[k] ) )
                    b->many = _unit[victim[k]].spell;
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
        if ( t.many > 0 && !worked && !( u.breed().can & NO_ANSWER ) && ( t.breed().can & ALWAYS || !t.answered ) && t.spell != PARALYZED ) {
            t.answered = true;
            int back = dir < ABOVE ? ( dir + 3 ) % 6 : ABOVE + BELOW - dir;
            if ( t.wide() )
                back = u.cell == strikeTo( t, ABOVE ) ? ABOVE : u.cell == strikeTo( t, BELOW ) ? BELOW : back;
            pause();
            swing( at, who, t.breed().can & REACHES ? behind( t, back ) : -1, s );
        }
        if ( u.breed().can & TWICE && u.many > 0 && t.many > 0 && u.spell != PARALYZED ) {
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
        if ( Beat * const b = s.add( Beat::HURT, who, at ) )
            b->hit[b->n++] = { static_cast<int8_t>( at ), r.killed > 0, _unit[at].many };
        s.add( Beat::REST, who );
    }

    void Battle::act( const int who, const Action & wish, Script & s )
    {
        Action a = can( who, wish ) ? wish : Action{};
        if ( a.what != Action::MOVE && a.what != Action::STRIKE )
            a.to = -1;
        Unit & u = _unit[who];
        if ( a.to >= 0 ) {
            if ( Beat * const b = s.add( u.breed().can & FLIES ? Beat::FLY : Beat::WALK, who ) )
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
        else if ( a.what == Action::FLEE )
            _fled = u.side;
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
        while ( s.dist[goal] > _unit[who].breed().speed )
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
            const int to = u.breed().can & FLIES ? landing( who, at ) : besideAt( who, at, s );
            if ( to < 0 || ( !( u.breed().can & FLIES ) && s.dist[to] > u.breed().speed ) )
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
            if ( s.dist[to] > _unit[who].breed().speed )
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
        return {};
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
            Few & f = t.shots > 0 ? shooters : t.breed().can & FLIES ? flyers : others;
            f.who[f.n++] = static_cast<int8_t>( i );
            if ( touch( who, i ) )
                near.who[near.n++] = static_cast<int8_t>( i );
        }
        sort( near, ghost );
        const bool flies = u.breed().can & FLIES;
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
