/*
 * pico-heroes - see h4.h: the computer's players. One of them has its turn as a person would: by the same orders, to its own towns and
 * armies, and it knows of the map what it has seen. An army goes where the most is to be had for the way there; what a battle would bring
 * is reckoned before (reckon), and between two that no person looks at so it is decided, too.
 * As in the original it casts no spells on the map. Not yet: caravans, two of its armies that meet.
 *
 * The rules of the original were learned from the reconstructed source of homm4-decomp; no code is taken from there, and how the
 * computer decides is our own.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstring>
#include <new>

#include "battle.h"
#include "h4.h"
#include "table.h"

namespace h4
{
    namespace
    {
        constexpr int PLANS = 15; /* an army goes to so many places in a day at most */
        constexpr uint32_t A_DAY_ = 3000; /* of a caravan */
        constexpr int HOLDS = 3;  /* days to keep all the towns that players have */
        constexpr int WORTH[MATERIALS] = { 1, 90, 90, 180, 180, 180, 180 }; /* of each Material, in gold */

        int away( const int r0, const int c0, const int r1, const int c1 )
        {
            return std::max( std::abs( r0 - r1 ), std::abs( c0 - c1 ) );
        }
    }

    /* ---- a battle without a field ---- */
    struct World::Rank
    {
        int32_t hits, health, shots;
        float deals[2], stands[2], skin, pierce[2]; /* one of them: hand to hand, from far */
        uint32_t worth;
        int16_t speed, bolts, bolt; /* what a hero can cast yet, and the harm of it */
        uint8_t slot;
        bool hero, flies, answered;
        int32_t many() const
        {
            return ( hits + health - 1 ) / health;
        }
    };

    int World::ranks( const Stack ( &s )[STACKS], const bool sea, Rank ( &to )[STACKS] )
    {
        int n = 0;
        uint8_t leads[4] = {};
        for ( int i = 0; i < STACKS; ++i ) {
            if ( s[i].what == NONE || ( s[i].what & HERO && _deeds[s[i].what & ~HERO].dead ) )
                continue;
            const Fighter & f = _judge->muster( *this, s[i], sea );
            Rank & r = to[n++];
            r = {};
            r.slot = static_cast<uint8_t>( i );
            r.hero = f.hero();
            r.health = f.health;
            r.hits = f.hits();
            r.shots = f.is( SHOOTS ) ? f.is( ENDLESS ) ? 99 : f.shots : 0;
            r.flies = f.is( FLIES );
            r.speed = f.speed;
            r.worth = f.worth;
            for ( int k = 0; k < 2; ++k ) {
                r.deals[k] = static_cast<float>( f.least + f.most ) * 0.5f * f.offence[k];
                r.stands[k] = f.defence[k];
                r.pierce[k] = f.pierce[k];
            }
            r.skin = f.skin;
            r.deals[0] *= f.is( TWO_BLOWS ) ? 2 : 1;
            r.deals[1] *= f.is( TWO_SHOTS ) ? 2 : 1;
            for ( int k = 0; k < 4 && r.hero; ++k )
                leads[k] = std::max( leads[k], f.leads[k] );
            if ( r.hero && casts( s[i].what & ~HERO ) && f.casts() ) {
                r.bolts = static_cast<int16_t>( f.points / 4 );
                r.bolt = static_cast<int16_t>( 20 + 6 * f.level );
            }
        }
        for ( Rank * r = to; r < to + n; ++r )
            for ( int k = 0; k < 2 && !r->hero; ++k ) {
                r->deals[k] *= ( 1 + 0.1f * static_cast<float>( leads[Fighter::OFFENCE] ) ) * ( 1 + 0.02f * static_cast<float>( leads[Fighter::SPIRITS] ) );
                r->stands[k] *= 1 + 0.1f * static_cast<float>( leads[Fighter::DEFENCE] );
                r->speed = static_cast<int16_t>( r->speed + ( k ? leads[Fighter::TACTICS] : 0 ) );
            }
        return n;
    }

    /* who wins, -1: nobody; luck: how far one battle is from another, by 100 */
    int World::clash( Rank ( &r )[2][STACKS], const int ( &n )[2], const int walls, const int luck )
    {
        const auto over = []( const Rank & by, const Rank & to, const bool shot ) { return by.pierce[shot] > to.skin ? std::max( to.skin, 1.0f ) : by.pierce[shot]; };
        const auto lives = [&]( const int k ) { return std::any_of( r[k], r[k] + n[k], []( const Rank & x ) { return x.hits > 0; } ); };
        for ( int turn = 0; turn < 60; ++turn ) {
            for ( auto & side : r )
                for ( Rank & x : side )
                    x.answered = false;
            bool done[2][STACKS] = {};
            for ( ;; ) {
                int side = -1, who = -1;
                for ( int k = 0; k < 2; ++k )
                    for ( int i = 0; i < n[k]; ++i )
                        if ( !done[k][i] && r[k][i].hits > 0 && ( who < 0 || r[k][i].speed > r[side][who].speed ) )
                            side = k, who = i;
                if ( who < 0 )
                    break;
                done[side][who] = true;
                Rank & a = r[side][who];
                const bool shot = a.shots > 0, near = shot || a.flies || turn > ( side ? 0 : walls ), bolt = a.bolts > 0;
                if ( !near && !bolt )
                    continue;
                /* whom it harms the most */
                int whom = -1;
                float best = 0, harm = 0;
                for ( int i = 0; i < n[1 - side]; ++i ) {
                    const Rank & b = r[1 - side][i];
                    if ( b.hits <= 0 )
                        continue;
                    float h = near ? static_cast<float>( a.many() ) * a.deals[shot] * over( a, b, shot ) / b.stands[shot] : 0;
                    if ( walls && !side )
                        h /= 1 + 0.25f * static_cast<float>( walls );
                    else if ( walls )
                        h *= 1 + 0.25f * static_cast<float>( walls );
                    if ( bolt )
                        h = std::max( h, static_cast<float>( a.bolt ) );
                    const float worth = std::min( h, static_cast<float>( b.hits ) ) * static_cast<float>( b.worth ) / static_cast<float>( b.health );
                    if ( whom < 0 || worth > best )
                        best = worth, whom = i, harm = h;
                }
                if ( whom < 0 )
                    return side;
                Rank & b = r[1 - side][whom];
                const auto rolled = [&]( const float h ) { return std::max<int32_t>( 1, static_cast<int32_t>( h * static_cast<float>( luck ? 100 - luck + static_cast<int>( chance( static_cast<uint32_t>( 2 * luck + 1 ) ) ) : 100 ) / 100 ) ); };
                const bool cast = bolt && ( !near || static_cast<float>( a.bolt ) >= harm );
                const float back = cast || shot || b.answered ? 0 : static_cast<float>( b.many() ) * b.deals[0] * over( b, a, false ) / a.stands[0];
                b.hits -= rolled( harm );
                if ( cast )
                    --a.bolts;
                else if ( shot )
                    --a.shots;
                else if ( back > 0 ) {
                    a.hits -= rolled( back );
                    b.answered = true;
                }
            }
            if ( const bool one = lives( 0 ), other = lives( 1 ); !one || !other )
                return one ? 0 : other ? 1 : -1;
        }
        return 1; /* they did not come in */
    }

    /* the chosen army with so many times its strength wins, or does not any more */
    int World::outlook( const int of )
    {
        Force f;
        return of != chosen && force( of, f ) ? outlook( f ) : -1;
    }
    int World::outlook( const Force & f )
    {
        if ( chosen < 0 || friends( f.owner, _army[chosen].owner ) || !judge() )
            return -1;
        const bool sea = f.sea;
        int is = 0;
        for ( const float by : { 2.0f, 1.2f, 1 / 1.2f, 0.5f } ) {
            Rank r[2][STACKS] = {};
            const int n[2] = { ranks( _army[chosen].stack, sea, r[0] ), ranks( *f.stack, sea, r[1] ) };
            for ( Rank & x : r[0] ) {
                for ( float & d : x.deals )
                    d *= by;
                x.bolt = static_cast<int16_t>( static_cast<float>( x.bolt ) * by );
            }
            if ( clash( r, n, f.walls, 0 ) )
                break;
            ++is;
        }
        if ( _phase == MINE )
            dismiss();
        return is;
    }

    bool World::judge()
    {
        if ( !_judge )
            if ( void * const room = bigAlloc( sizeof( Battle ) ) )
                _judge = new ( room ) Battle;
        return _judge != nullptr;
    }
    void World::dismiss()
    {
        if ( _judge ) {
            _judge->~Battle();
            bigFree( _judge );
        }
        _judge = nullptr;
    }

    /* against nobody's creatures the computer's players are helped: they fight them without a person's wits */
    void World::spurs( Rank ( &r )[STACKS], const int foe ) const
    {
        static constexpr float BY[5] = { 1, 1.3f, 1.37f, 1.44f, 1.5f };
        if ( me == eye || foe < PLAYERS )
            return;
        for ( Rank & x : r ) {
            for ( float & d : x.deals )
                d *= BY[setup.level];
            x.bolt = static_cast<int16_t>( static_cast<float>( x.bolt ) * BY[setup.level] );
        }
    }

    /* the battle against() asks for, decided at once */
    bool World::reckon( Outcome & o )
    {
        Host h[2];
        Spot at;
        bool sea = false;
        if ( !judge() || !hosts( h, at, sea ) )
            return false;
        Rank r[2][STACKS] = {};
        const int n[2] = { ranks( h[0].stack, sea, r[0] ), ranks( h[1].stack, sea, r[1] ) };
        spurs( r[0], h[1].player );
        o = {};
        o.won = static_cast<int8_t>( clash( r, n, h[1].walls, 15 ) );
        o.fled = -1;
        for ( int k = 0; k < 2; ++k ) {
            std::fill( o.left[k], o.left[k] + STACKS, -1 );
            std::fill( o.points[k], o.points[k] + STACKS, static_cast<int16_t>( -1 ) );
            for ( int i = 0; i < n[k]; ++i ) {
                const Rank & x = r[k][i];
                o.left[k][x.slot] = x.hits > 0 ? x.many() : 0;
                if ( !x.hero )
                    continue;
                o.hurt[k][x.slot] = static_cast<int16_t>( x.hits > 0 ? std::min( x.health - x.hits, x.health - 1 ) : 0 );
                const int16_t had = _deeds[h[k].stack[x.slot].what & ~HERO].points;
                o.points[k][x.slot] = static_cast<int16_t>( x.bolt ? std::min<int>( had, x.bolts * 4 + had % 4 ) : had );
            }
            /* a hero who sees that it is lost may flee to a town in time */
            if ( o.won == 1 - k && h[k].player < PLAYERS && !human( h[k].player ) && ( !k || _against == AN_ARMY ) && refuge( h[k].player ) >= 0 && chance( 2 ) ) {
                bool some = false;
                for ( int i = 0; i < n[k]; ++i )
                    if ( const Rank & x = r[k][i]; x.hero ) {
                        o.left[k][x.slot] = 1;
                        o.hurt[k][x.slot] = static_cast<int16_t>( x.health - 1 );
                        some = true;
                    }
                if ( some )
                    o.fled = static_cast<int8_t>( k );
            }
        }
        return true;
    }

    /* ---- whose turn it is ---- */
    bool World::plays( const int player ) const
    {
        return player >= 0 && player < PLAYERS && _map->playing >> player & 1 && !( _outs >> player & 1 );
    }

    /* what bars the way of one is open to another */
    void World::passes()
    {
        for ( uint32_t i = 0; i < _map->places; ++i ) {
            const Place & p = _map->place[i];
            const Is is = KIND[p.kind].is;
            if ( is != IS_GATE && is != IS_GARRISON )
                continue;
            Thing & t = _map->thing[p.thing];
            opens( t, _state[i], is == IS_GATE ? hasKey( p ) : friends( t.owner, me ) );
        }
    }

    void World::seat( const int player )
    {
        me = player;
        _fog.who = player == eye ? static_cast<uint8_t>( NOBODY ) : static_cast<uint8_t>( player );
        chosen = -1;
        _steps = 0;
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there )
                _ways.hold( _army[i].at, heldBy( _army[i] ) );
        passes();
        _ways.minds = nullptr;
        _ways.fog = player < PLAYERS ? &_fog : nullptr; /* those who are nobody's know their way */
        _shies = 0;
        for ( int l = 0; l < _map->levels; ++l )
            _ways.guard( l );
        _fog.begin();
        watch();
        h3::alive();
    }

    bool World::remembers()
    {
        if ( !_been && ( _been = static_cast<uint8_t *>( bigAlloc( _map->places + 1 ) ) ) )
            memset( _been, 0, _map->places + 1 );
        if ( !_mind )
            _mind = static_cast<Mind *>( bigAlloc( _room * sizeof( Mind ) + 1 ) );
        return _been && _mind;
    }

    /* the person is ready; then rival() until it is DONE */
    void World::yield( const bool first )
    {
        if ( _walks || _phase != MINE || ending != GOES_ON )
            return;
        remembers();
        pastEnds();
        Was & w = _was[eye < PLAYERS ? eye : 0];
        w.chosen = static_cast<int16_t>( chosen );
        w.going = _steps > 0;
        if ( w.going )
            w.to = { _way[_steps - 1].row, _way[_steps - 1].column, _army[chosen].at.level, _way[_steps - 1].up != 0 };
        _turn = eye < PLAYERS && !first ? me : -1;
        _wilds = false;
        _phase = NEXT;
    }

    World::Turn World::rival( const uint32_t ms )
    {
        if ( _phase == MINE )
            return DONE;
        _mute = true;
        const Turn is = turns( ms );
        _mute = false;
        return is;
    }

    World::Turn World::turns( const uint32_t ms )
    {
        switch ( _phase ) {
        case NEXT: {
            judged();
            if ( ending != GOES_ON || !_been || !_mind || !judge() )
                return back();
            bool over = false;
            do
                if ( ++_turn == PLAYERS ) {
                    if ( !_wilds && eye < PLAYERS ) { /* those who are nobody's come last; without a person nobody would see them */
                        --_turn;
                        _wilds = true;
                        for ( _which = 0; _which < _armies && !prowls( _which ); )
                            ++_which;
                        if ( _which < _armies ) {
                            _beat = 0;
                            seat( NOBODY );
                            _phase = WILD;
                            return THINKS;
                        }
                        continue;
                    }
                    _wilds = false;
                    _turn = 0;
                    endDay();
                    holds();
                    over = true;
                }
            while ( ( !plays( _turn ) || ( _wilds && _turn == PLAYERS - 1 ) ) && !( over && eye >= PLAYERS ) && ending == GOES_ON );
            if ( ending == GOES_ON && human( _turn ) )
                looks( _turn );
            if ( ending != GOES_ON || _turn == eye || ( over && eye >= PLAYERS ) )
                return back();
            seat( _turn );
            begins( _turn );
            arrives( _turn );
            for ( int i = 0; i < _room; ++i )
                _mind[i] = { NONE, NONE, 0, false };
            _phase = TOWNS_;
            _which = 0;
            dawns();
            chosen = -1;
            _at = -1; /* what the scripts say is about no place */
            talks();
            if ( _phase == FIGHT )
                return FIGHTS;
            return THINKS;
        }
        case TOWNS_:
            while ( _which < _towns && where( _town[_which] ).owner != me )
                ++_which;
            if ( _which < _towns )
                rules( _which++ );
            else
                _phase = ARMIES;
            return THINKS;
        case ARMIES: {
            int best = -1;
            int32_t most = -1;
            for ( int i = 0; i < _armies; ++i )
                if ( const Army & a = _army[i]; a.there && a.owner == me && !a.empty() && !_mind[i].sleeps && a.left > 0 )
                    if ( const int32_t is = strength( a.stack ); is > most )
                        most = is, best = i;
            if ( best < 0 ) {
                _phase = NEXT;
                if ( day % 5 == 0 && std::any_of( _town, _town + _towns, [this]( const Town & t ) { return where( t ).owner == me && t.built >> CARAVAN & 1; } ) )
                    _phase = CARTS, _which = 0;
                return THINKS;
            }
            choose( best );
            if ( ++_mind[best].plans > PLANS || !aims() || !go( ms ) )
                _mind[best].sleeps = true;
            else {
                _phase = GOES;
                _seen = visible();
            }
            return THINKS;
        }
        case CARTS: /* one after another: each looks for its way */
            while ( _which < static_cast<int>( _map->places ) && ( KIND[_map->place[_which].kind].is != IS_DWELLING || _map->thing[_map->place[_which].thing].owner != me || !_state[_which].many ) )
                ++_which;
            if ( _which == static_cast<int>( _map->places ) )
                _phase = NEXT;
            carts( _which++ );
            return THINKS;
        case GOES: {
            const int was = chosen;
            const Event e = walk( _seen ? ms : _since + 1000000 );
            if ( _walks )
                return WALKS;
            _phase = me < PLAYERS ? ARMIES : WILD;
            _at = -1; /* not the place that was visited last */
            if ( e == MET && challenge() ) {
                if ( Sway s; me < PLAYERS && sways( s ) ) { /* who is worth more, if there is the gold */
                    const bool buys = s.any( 1 ) && funds[me][GOLD] >= 2 * s.cost && strength( s.who[1] ) > strength( s.who[0] ) + s.cost / 4;
                    if ( buys || s.any( 0 ) )
                        sway( s, buys );
                }
                talks();
            }
            else if ( e == ENTERED ) {
                const Thing * const t = thingAt( entered );
                if ( const int town = t && t->owner == me ? townOf( *t ) : -1; town >= 0 ) {
                    comes( *t );
                    talks();
                    if ( chosen == was && _phase != FIGHT )
                        drills( town );
                }
                else {
                    visit();
                    talks();
                }
            }
            else if ( acting() ) /* it stepped on something, and may still go on */
                talks();
            else if ( me < PLAYERS && ( e == MET || e == TIRED ) )
                _mind[was].sleeps = true;
            return _phase == FIGHT ? FIGHTS : THINKS;
        }
        case FIGHT: /* the person's battle is over */
            if ( _against != PEACE )
                return FIGHTS;
            _phase = me < PLAYERS ? ARMIES : WILD;
            talks();
            return _phase == FIGHT ? FIGHTS : THINKS;
        case WILD:
            return wild( ms );
        default:
            return back();
        }
    }

    World::Turn World::back()
    {
        _phase = MINE;
        dismiss();
        _against = PEACE;
        say->kind = Say::NOTHING;
        jumped = false;
        if ( eye >= PLAYERS )
            return DONE;
        seat( eye );
        pastBegins();
        begins( eye );
        arrives( eye );
        dawns();
        for ( int i = 0; i < _armies; ++i )
            stand( i );
        flags();
        ++changes;
        const auto mine = [this]( const int i ) { return i >= 0 && i < _armies && _army[i].there && _army[i].owner == me && !_army[i].empty(); };
        const Was & w = _was[eye];
        const bool same = mine( w.chosen );
        choose( same ? w.chosen : nextArmy( -1 ) );
        if ( same && w.going )
            plan( w.to );
        return DONE;
    }

    bool World::visible() const
    {
        if ( eye >= PLAYERS || habits.others == Habits::OFF )
            return false;
        const Army & a = _army[chosen];
        if ( _fog.at( a.at.row, a.at.column, a.at.level ) == Fog::SEEN )
            return true;
        for ( int i = 0; i < _today; ++i )
            if ( _fog.at( _way[i].row, _way[i].column, a.at.level ) == Fog::SEEN )
                return true;
        return false;
    }

    /* what the visit asks, until there is nothing more */
    void World::talks()
    {
        const int place = _at;
        for ( int more_ = 0; more_ < 60 && ending == GOES_ON; ++more_ ) {
            if ( _against != PEACE && heralds() ) {
                stir();
                continue;
            }
            if ( _against != PEACE ) {
                Host h[2];
                Spot at;
                bool sea = false;
                if ( !hosts( h, at, sea ) ) {
                    _against = PEACE;
                    break;
                }
                if ( human( h[1].player ) ) {
                    looks( h[1].player );
                    _phase = FIGHT;
                    return;
                }
                Outcome o;
                if ( !reckon( o ) ) {
                    _against = PEACE;
                    break;
                }
                ++tale.battles;
                tale.towns += _against == A_CASTLE && o.won == 0;
                fought( o );
                continue;
            }
            if ( busy() && say->kind < Say::ASKS ) {
                stir();
                continue;
            }
            if ( chosen < 0 || say->kind < Say::ASKS )
                break;
            const Is is = _at >= 0 ? KIND[_map->place[_at].kind].is : IS_NOTHING;
            int choice = 1;
            if ( say->kind == Say::CHEST )
                choice = funds[me][GOLD] > 5000 || day > 14;
            else if ( say->kind == Say::CHOOSES )
                choice = is == IS_PORTAL || is == IS_ONE_WAY || is == IS_FERRY ? 1 + static_cast<int>( chance( static_cast<uint32_t>( std::max<int>( say->rows, 1 ) ) ) ) : 1;
            else if ( say->kind == Say::HIRES ) {
                hires();
                choice = 0;
            }
            else if ( say->kind == Say::TRADES || say->kind == Say::SELLS || is == IS_REFUGE || is == IS_HAVEN )
                choice = 0;
            else if ( is == IS_YARD )
                choice = _sails >> me & 1;
            else if ( say->poor )
                choice = 0;
            if ( is == IS_GAME && say->kind == Say::CHOOSES )
                choice = 0; /* it is a dangerous game */
            if ( is == IS_YARD && choice )
                _sails = static_cast<uint8_t>( _sails & ~( 1 << me ) );
            answer( choice );
        }
        if ( _at < 0 )
            _at = place;
        if ( me < PLAYERS && _at >= 0 && _at < static_cast<int>( _map->places ) )
            _been[_at] = static_cast<uint8_t>( _been[_at] | 1 << me );
        if ( chosen >= 0 )
            _mind[chosen].place = static_cast<uint16_t>( _at );
        ++tale.visits;
        say->kind = Say::NOTHING;
    }

    /* at a dwelling or a tavern on the map */
    void World::hires()
    {
        const int site = SITE | _at;
        if ( !say->of[1] ) {
            hire( site, 0, payable( site, 0 ) );
            return;
        }
        Offer * const o = funds[me][GOLD] >= 3000 ? static_cast<Offer *>( bigAlloc( TRADES_ * sizeof( Offer ) ) ) : nullptr;
        if ( !o )
            return;
        offers( site, static_cast<int>( chance( 2 ) ), *reinterpret_cast<Offer( * )[TRADES_]>( o ) );
        int best = -1;
        uint32_t n = 0;
        for ( int i = 0; i < TRADES_; ++i )
            if ( o[i].name[0] && !chance( ++n ) )
                best = i;
        tale.heroes += best >= 0 && hireHero( site, o[best] );
        bigFree( o );
    }

    /* ---- how strong they are ---- */
    int32_t World::strength( const Stack ( &s )[STACKS] ) const
    {
        int64_t sum = 0;
        for ( const Stack & k : s )
            if ( k.what == NONE )
                continue;
            else if ( !( k.what & HERO ) )
                sum += static_cast<int64_t>( _creature[k.what].experience ) * k.many;
            else if ( const Deeds & d = _deeds[k.what & ~HERO]; !d.dead )
                sum += 400 + 150 * d.level;
        return static_cast<int32_t>( std::min<int64_t>( sum, 1 << 30 ) );
    }

    /* what is left of it when it goes against those; 0: it loses, or it is not worth it */
    int32_t World::gains( const Stack ( &theirs )[STACKS], const int walls, const bool sea, const int whose )
    {
        const Army & a = _army[chosen];
        const int32_t mine = strength( a.stack ), other = strength( theirs );
        if ( other > mine * 4LL )
            return 0;
        Rank r[2][STACKS] = {};
        const int n[2] = { ranks( a.stack, sea, r[0] ), ranks( theirs, sea, r[1] ) };
        spurs( r[0], whose );
        if ( !n[0] || ( n[1] && clash( r, n, walls, 0 ) != 0 ) )
            return 0;
        Stack left[STACKS];
        std::fill( left, left + STACKS, Stack{ NONE, 0 } );
        bool fallen = false;
        for ( int i = 0; i < n[0]; ++i )
            if ( r[0][i].hits > 0 )
                left[r[0][i].slot] = { a.stack[r[0][i].slot].what, static_cast<uint16_t>( std::min<int32_t>( r[0][i].many(), 65535 ) ) };
            else
                fallen = fallen || r[0][i].hero;
        const int32_t is = strength( left );
        return fallen || is < mine / 2 ? 0 : is;
    }

    /* ---- what a place is worth to the chosen army, in gold ---- */
    int32_t World::worthOf( const uint32_t i, const int heroes, const uint16_t ( &who )[STACKS] )
    {
        const Place & p = _map->place[i];
        const Thing & t = _map->thing[p.thing];
        const State & s = _state[i];
        const Is is = KIND[p.kind].is;
        const bool been = _been[i] >> me & 1;
        const auto relicOf = [this]( const uint16_t r ) {
            static const int BY[4] = { 500, 1500, 4000, 9000 };
            return r == NONE || r >= _relics ? 0 : _relic[r].level < 4 ? BY[_relic[r].level] : 400;
        };
        const auto news = [&]( const int each ) { /* for each hero who has not been there */
            int n = 0;
            const int was = _at;
            _at = static_cast<int>( i );
            for ( int k = 0; k < heroes; ++k )
                n += !visited( who[k], false );
            _at = was;
            return n * each;
        };
        switch ( is ) {
        case IS_PILE:
        case IS_ANY_PILE:
            return s.many * WORTH[s.kind];
        case IS_CAMPFIRE:
        case IS_FLOTSAM:
            return s.what[0] + s.many * WORTH[s.kind];
        case IS_TREASURE:
        case IS_CORPSE:
        case IS_SURVIVOR:
            return s.many + relicOf( s.what[0] );
        case IS_WAGON:
            return relicOf( s.what[0] ) + relicOf( s.what[1] ) + relicOf( s.what[2] );
        case IS_ARTIFACT:
        case IS_ANY_ARTIFACT:
        case IS_ANY_POTION:
            return relicOf( s.what[0] );
        case IS_GEM:
            return heroes ? 1500 : 0;
        case IS_MINE:
        case IS_OLD_MINE:
        case IS_WINDMILL:
        case IS_WEEKLY: {
            if ( friends( t.owner, me ) || !heroes )
                return 0;
            int32_t is_ = is == IS_WINDMILL || is == IS_WEEKLY ? 2000 : s.many * WORTH[s.kind] * 8;
            is_ += t.owner < PLAYERS ? is_ / 3 : 0;
            if ( !p.guarded || p.band == NONE )
                return is_;
            const int32_t mine = strength( _army[chosen].stack ), left = gains( _map->band[p.band].stack, 0, false, t.owner );
            return left ? std::max<int32_t>( 0, is_ + strength( _map->band[p.band].stack ) / 2 - ( mine - left ) ) : 0;
        }
        case IS_DWELLING:
        case IS_ANY_DWELLING:
        case IS_LAIR: {
            const bool held = p.guarded && p.band != NONE, dwelling = is != IS_LAIR;
            int32_t is_ = 0;
            if ( dwelling ) {
                if ( ( t.owner != me && friends( t.owner, me ) ) || s.what[0] == NONE || ( t.owner != me && !heroes ) )
                    return 0;
                const Creature & c = _creature[s.what[0]];
                const int n = c.cost[GOLD] ? std::min<int>( s.many, funds[me][GOLD] / c.cost[GOLD] ) : 0;
                is_ = ( roomFor( SITE | i, s.what[0] ) ? n * c.experience : 0 ) + ( t.owner != me ? c.growth * c.experience : 0 );
                if ( t.owner == me && is_ < strength( _army[chosen].stack ) / 12 )
                    return 0;
            }
            else
                is_ = held ? hoards( i ) * 2 / 3 : 0;
            if ( !held || !is_ )
                return is_;
            const int32_t mine = strength( _army[chosen].stack ), left = gains( _map->band[p.band].stack, 0, false, t.owner );
            return left ? std::max<int32_t>( 0, is_ + strength( _map->band[p.band].stack ) / 2 - ( mine - left ) ) : 0;
        }
        case IS_VEIN: /* it is there for the gold, too, that it costs */
            return funds[me][GOLD] < ( s.kind == GOLD ? 18000 : 8000 ) || funds[me][WOOD] < 24 || funds[me][ORE] < 24 ? 0 : s.many * WORTH[s.kind] * 8;
        case IS_YARD:
        case IS_LIGHT:
            return t.owner != me && friends( t.owner, me ) ? 0 : t.owner == me ? ( is == IS_YARD && _sails >> me & 1 && funds[me][GOLD] >= SHIP_GOLD && funds[me][WOOD] >= SHIP_WOOD ? 1500 : 0 ) : heroes ? 1000 : 0;
        case IS_ORACLE:
            return s.kind >> me & 1 ? 0 : 1200;
        case IS_INN:
            return !s.left && funds[me][GOLD] >= 5000 && heroes < 3 && roomFor( SITE | i, HERO ) ? 2500 : 0;
        case IS_REFUGE: /* for its dead */
        case IS_HAVEN:
            return std::any_of( _army[chosen].stack, _army[chosen].stack + STACKS, [this]( const Stack & k ) { return k.what != NONE && k.what & HERO && _deeds[k.what & ~HERO].dead; } ) ? 3000 : 0;
        case IS_GARRISON: {
            if ( friends( t.owner, me ) )
                return 0;
            if ( !p.guarded || p.band == NONE )
                return 1500;
            const int32_t mine = strength( _army[chosen].stack ), left = gains( _map->band[p.band].stack, 2, false, t.owner );
            return left ? std::max<int32_t>( 0, 1500 + strength( _map->band[p.band].stack ) / 2 - ( mine - left ) ) : 0;
        }
        case IS_DREAM:
        case IS_CAMP:
        case IS_ARENA:
        case IS_TRAINING:
        case IS_STONE:
        case IS_SPRING:
            return news( 1000 );
        case IS_TREE:
            return been || funds[me][s.kind] < ( s.kind == GOLD ? 3000 : 15 ) ? 0 : news( 2500 );
        case IS_SCHOOL:
        case IS_ALTAR:
            if ( Class c; classOf( static_cast<int>( i ), -1, c ) && c.pupils )
                return is == IS_SCHOOL && !been ? ( funds[me][GOLD] >= c.price ? 800 * heroes : 0 ) : studies( c, false ) * 2500;
            return 0;
        case IS_SHRINE:
            return heroes && !( s.kind >> me & 1 ) ? 500 : 0;
        case IS_TENT:
            return been ? 0 : 3000;
        case IS_BOX:
            return been ? 0 : 1500;
        case IS_PRISON:
            return std::any_of( _army[chosen].stack, _army[chosen].stack + STACKS, []( const Stack & k ) { return k.what == NONE; } ) ? 4000 : 0;
        case IS_HUT:
        case IS_QUEST_GUARD: { /* to hear what it is, and when that is done */
            const Quest * const q = questOf( p.thing );
            return !q || questDone( i ) ? 0 : !( s.many >> me & 1 ) ? 800 : meets( *q, chosen ) ? 3000 : 0;
        }
        case IS_GUARD:
            return hasKey( p ) ? 2500 : 0;
        case IS_TOWER:
        case IS_MAPS:
        case IS_WINDOW:
            return been ? 0 : 1200;
        case IS_PORTAL:
        case IS_ONE_WAY:
        case IS_FERRY:
        case IS_TUNNEL: /* to look around there; later only when there is nothing else, and not back and forth */
            return !been ? 1500 : _mind[chosen].place == i || _mind[chosen].plans > 3 ? 0 : 60;
        default:
            return 0;
        }
    }

    /* the nearest cell one enters it from, after a search; what the way there takes */
    uint32_t World::entryOf( const Thing & t, Spot & s ) const
    {
        const Head * const h = _view->headOf( t );
        uint32_t least = Ways::NEVER;
        for ( int r = 0; h && r < h->rows; ++r )
            for ( int c = 0; c < h->columns; ++c ) {
                const Spot k{ static_cast<int16_t>( t.row + r ), static_cast<int16_t>( t.column + c ), t.level, false };
                if ( const uint32_t cost = _ways.costTo( k ); cost < least && Ways::enters( t, *h, k ) )
                    least = cost, s = k;
            }
        return least;
    }

    /* the place that brings the most for its way; false: there is none */
    bool World::aims()
    {
        Army & a = _army[chosen];
        const int most[2] = { mostOf( a, false, true ), mostOf( a, true, true ) }, left[2] = { a.left, a.left };
        const int32_t mine = strength( a.stack );
        uint16_t who[STACKS];
        const int heroes = heroesOf( a, who );
        const bool afloat = a.boat != 255;
        grounds( chosen, !afloat );
        /* the enemies who had better not find it */
        Spot fear[8];
        int fears = 0;
        for ( int i = 0; i < _armies && fears < 8; ++i )
            if ( const Army & b = _army[i]; b.there && b.owner < PLAYERS && !friends( b.owner, me ) && b.at.level == a.at.level && strength( b.stack ) > mine + mine / 3 && !unseen( i, me ) )
                fear[fears++] = b.at;
        /* near ones first; far ones only when there is nothing near */
        for ( const uint32_t limit : { static_cast<uint32_t>( a.left + 2 * most[0] ), static_cast<uint32_t>( 0xFFFFFFFFu ) } ) {
            if ( !_ways.search( a.at, afloat, left, most, nullptr, limit ) )
                return false;
            h3::alive();
            Spot to{};
            int64_t best = 0;
            const auto offers_ = [&]( const Spot & s, const uint32_t cost, const int64_t value, const bool safe ) {
                int64_t is = value * 1000 / ( cost + 300 );
                for ( int i = 0; i < fears && !safe; ++i )
                    if ( away( s.row, s.column, fear[i].row, fear[i].column ) < 14 )
                        is /= 4;
                if ( is > best )
                    best = is, to = s;
            };
            for ( uint32_t i = 0; i < _map->places; ++i ) {
                const Thing & t = _map->thing[_map->place[i].thing];
                Spot s{};
                if ( t.kind == GONE || t.kind == A_WAY || t.level != a.at.level )
                    continue;
                if ( const uint32_t cost = entryOf( t, s ); cost != Ways::NEVER )
                    if ( const int32_t is = worthOf( i, heroes, who ); is > 0 )
                        offers_( s, cost, is, false );
            }
            h3::alive();
            for ( int i = 0; i < _towns; ++i ) {
                const Town & k = _town[i];
                const Thing & t = where( k );
                Spot s{};
                const uint32_t cost = t.level == a.at.level ? entryOf( t, s ) : Ways::NEVER;
                if ( cost == Ways::NEVER || afloat || ( t.owner != me && friends( t.owner, me ) ) )
                    continue;
                if ( t.owner != me ) {
                    if ( const int32_t rest = heroes ? gains( k.stack, t.boat & 3, false, t.owner ) : 0 )
                        offers_( s, cost, std::max<int64_t>( 0, ( t.owner < PLAYERS ? 16000 : 11000 ) + strength( k.stack ) / 2 - ( mine - rest ) ), true );
                }
                else if ( _mind[chosen].town != i ) {
                    int64_t is = strength( k.stack ) / 2;
                    for ( const Stack & d : a.stack )
                        is += d.what != NONE && d.what & HERO && _deeds[d.what & ~HERO].dead ? 1500 : 0;
                    if ( is * 6 > mine )
                        offers_( s, cost, is, true );
                }
            }
            for ( int i = 0; i < _armies; ++i ) {
                const Army & b = _army[i];
                if ( !b.there || i == chosen || friends( b.owner, me ) || b.empty() || b.at.level != a.at.level || unseen( i, me ) )
                    continue;
                const uint32_t cost = _ways.costTo( b.at );
                if ( cost == Ways::NEVER )
                    continue;
                if ( const int32_t rest = gains( b.stack, 0, _ways.sea( b.at ), b.owner ) )
                    offers_( b.at, cost, static_cast<int64_t>( strength( b.stack ) ) * ( b.owner < PLAYERS ? 2 : 1 ) - ( mine - rest ), b.owner < PLAYERS );
            }
            h3::alive();
            /* the edge of what is known */
            Spot edge{};
            uint32_t least = Ways::NEVER;
            for ( int r = 0; r < _map->size; ++r )
                for ( int c = 0; c < _map->size; ++c ) {
                    const Spot s{ static_cast<int16_t>( r ), static_cast<int16_t>( c ), a.at.level, false };
                    const uint32_t cost = _ways.costTo( s );
                    if ( cost >= least || cost < 100 || _ways.enters( s ) || _ways.held( s ) != Ways::FREE )
                        continue;
                    for ( int d = 0; d < DIRECTIONS; ++d )
                        if ( const int k = _map->index( r + ROW_BY[d], c + COLUMN_BY[d] ); k >= 0 && _fog.dark( _map->cells() * a.at.level + k ) ) {
                            least = cost, edge = s;
                            break;
                        }
                }
            if ( least != Ways::NEVER )
                offers_( edge, least, 500, false );
            if ( best > 0 ) {
                _steps = _ways.path( a.at, to, _way, WAY );
                if ( _steps )
                    return true;
            }
        }
        _sails = static_cast<uint8_t>( _sails | 1 << me ); /* it needs a ship */
        return false;
    }

    /* ---- its towns ---- */
    /* the army that has come takes along who waits there */
    void World::drills( const int town )
    {
        const int army = chosen;
        arrive( town );
        hireAll( town );
        moveAll( town, 1 );
        if ( chosen < 0 )
            chosen = army;
        _mind[army].town = static_cast<uint16_t>( town );
    }

    bool World::besieged( const int town ) const
    {
        const Thing & on = where( _town[town] );
        const int32_t inside = strength( _town[town].stack );
        for ( int i = 0; i < _armies; ++i )
            if ( const Army & b = _army[i]; b.there && b.owner < PLAYERS && !friends( b.owner, me ) && b.at.level == on.level && away( b.at.row, b.at.column, on.row, on.column ) < 16 && strength( b.stack ) > inside )
                return true;
        return false;
    }

    /* Every fifth day: whom a dwelling has and the player can pay goes to the nearest town that receives caravans, and the garrisons go where
     * the army is that moved last, when it has not come from there just now. The gold for the next building is not touched. */
    void World::carts( const int which )
    {
        constexpr int KEEPS = 2500;
        int armies = 0;
        for ( int i = 0; i < _armies; ++i )
            armies += _army[i].there && _army[i].owner == me && !_army[i].empty();
        if ( armies >= 8 || !yard() || loaded() )
            return;
        const auto takes = [this]( const int i ) { return where( _town[i] ).owner == me && _town[i].built >> CARAVAN & 1; };
        int days = 0;
        if ( which < static_cast<int>( _map->places ) ) {
            const uint32_t from = _map->place[which].thing;
            int to = -1, best = 0;
            for ( int i = 0; i < _towns; ++i )
                if ( takes( i ) && road( from, i, days ) == OPEN && ( to < 0 || days < best ) )
                    to = i, best = days;
            if ( to < 0 )
                return;
            hires( to ); /* into the caravan */
            const int c = livesIn( SITE | which, 0 ), gold = c < 0 ? 0 : std::max<int>( _creature[c].cost[GOLD], 1 );
            const int n = c < 0 ? 0 : std::min<int>( payable( SITE | which, 0 ), std::max<int>( funds[me][GOLD] - KEEPS, 0 ) / gold );
            if ( n > 0 && hire( SITE | which, 0, n ) )
                tale.carts += send( from, to, best );
            _convoys->town = -1;
            return;
        }
        if ( chosen < 0 || !_army[chosen].there || _army[chosen].owner != me || _army[chosen].boat != 255 )
            return;
        const Army & a = _army[chosen];
        const int all = mostOf( a, false ), most[2] = { all, all }, left[2] = { all, all };
        grounds( chosen );
        if ( !_ways.search( a.at, false, left, most, nullptr ) )
            return;
        int to = -1;
        uint32_t near = Ways::NEVER;
        for ( int i = 0; i < _towns; ++i )
            if ( Spot s{}; takes( i ) && where( _town[i] ).level == a.at.level )
                if ( const uint32_t cost = entryOf( where( _town[i] ), s ); cost < near )
                    near = cost, to = i;
        for ( int i = 0; i < _towns && to >= 0; ++i ) {
            if ( i == to || !takes( i ) || gateOf( i ) >= 0 || besieged( i ) || !strength( _town[i].stack ) )
                continue;
            if ( road( _town[i].thing, to, days ) != OPEN || near * 3 / 2 > static_cast<uint32_t>( days ) * A_DAY_ )
                continue;
            hireAll( i );
            moveRow( i, 0, 2 );
            tale.carts += send( _town[i].thing, to, days );
            unload( i );
        }
    }

    /* what it builds, hires and sends out in the morning */
    void World::rules( const int town )
    {
        releases( town );
        Town & t = _town[town];
        int heroes = 0, armies = 0, mine = 0;
        const auto count = [&]( const Stack ( &s )[STACKS] ) {
            int n = 0;
            for ( const Stack & k : s )
                n += k.what != NONE && k.what & HERO && !_deeds[k.what & ~HERO].dead;
            return n;
        };
        for ( int i = 0; i < _towns; ++i )
            if ( where( _town[i] ).owner == me )
                heroes += count( _town[i].stack ), ++mine;
        for ( int i = 0; i < _armies; ++i )
            if ( const Army & a = _army[i]; a.there && a.owner == me && !a.empty() )
                heroes += count( a.stack ), ++armies;
        const int most = _map->size < 90 ? 2 : _map->size < 150 ? 3 : 4;

        /* the next building */
        static const uint8_t ORDER[] = { TAVERN, TOWN_HALL, FORT, DWELLING, DWELLING + 1, DWELLING + 3, DWELLING + 2, CITY_HALL, DWELLING + 5, DWELLING + 4, GUILD, CITADEL, DWELLING + 7, DWELLING + 6, CASTLE,
                                         TREASURY, PENS, STABLES, SMITHY, TRANSFORMER, ABBEY, GROUNDS_OF_TRAINING, ACADEMY, GROVE, RAINBOW, PORTAL, CARAVAN, UNIVERSITY, LIBRARY, LIBRARY + 1, SEMINARY, AMPLIFIER, ARENA_OF_HONOR,
                                         GUILD + 1, GUILD + 2, VORTEX, GUILD + 3, GUILD + 4 };
        bool saves = false;
        if ( Spot at{}; _sails >> me & 1 && shipAt( town, at ) ) {
            if ( !( t.built >> SHIPYARD & 1 ) )
                build( town, SHIPYARD );
            else if ( buyShip( town ) )
                _sails = static_cast<uint8_t>( _sails & ~( 1 << me ) );
        }
        for ( const uint8_t b : ORDER ) {
            const May is = may( town, b );
            if ( is == MAY ) {
                tale.buildings += build( town, b );
                break;
            }
            if ( is == TODAY )
                break;
            if ( is == POOR && costOf( t.type, b )[GOLD] <= static_cast<int>( funds[me][GOLD] ) + 1500 && day % 7 < 4 ) {
                saves = true; /* soon there is enough for it */
                break;
            }
        }

        /* a hero: without one nothing is taken */
        if ( heroes < std::min( most, 1 + mine / 2 + day / 14 ) && t.built >> TAVERN & 1 && !t.tavern && funds[me][GOLD] >= 1500 )
            if ( Offer * const o = static_cast<Offer *>( bigAlloc( TRADES_ * sizeof( Offer ) ) ) ) {
                offers( town, static_cast<int>( chance( 2 ) ), *reinterpret_cast<Offer( * )[TRADES_]>( o ) );
                int best = -1;
                uint32_t n = 0;
                for ( int i = 0; i < TRADES_; ++i )
                    if ( o[i].name[0] && o[i].cost >= 0 && o[i].cost <= funds[me][GOLD] && ( best < 0 || o[i].cost < o[best].cost || ( o[i].cost == o[best].cost && !chance( ++n + 1 ) ) ) )
                        best = i;
                if ( best >= 0 && hireHero( town, o[best] ) )
                    ++tale.heroes, ++heroes;
                bigFree( o );
            }
        if ( !saves || !heroes )
            hireAll( town );
        arrive( town );

        /* who goes out: with a hero, and not while a stronger enemy is near */
        const bool danger = besieged( town );
        if ( gateOf( town ) >= 0 )
            moveAll( town, 1 );
        else if ( count( t.stack ) && !danger && armies < most + 2 )
            moveAll( town, 1 );
    }

    /* ---- the end of the game ---- */
    /* who has neither a town nor an army is out, and what was his is nobody's */
    void World::judged()
    {
        uint8_t has = 0;
        for ( int i = 0; i < _towns; ++i )
            if ( const uint8_t p = where( _town[i] ).owner; p < PLAYERS )
                has = static_cast<uint8_t>( has | 1 << p );
        for ( int i = 0; i < _armies; ++i )
            if ( const Army & a = _army[i]; a.there && a.owner < PLAYERS && strength( a.stack ) > 0 )
                has = static_cast<uint8_t>( has | 1 << a.owner );
        for ( uint32_t i = 0; i < _map->places; ++i )
            if ( const Thing & t = _map->thing[_map->place[i].thing]; sheltered( t ) )
                has = static_cast<uint8_t>( has | 1 << t.owner );
        const uint8_t gone = static_cast<uint8_t>( _map->playing & ~_outs & ~has );
        for ( int p = 0; p < PLAYERS; ++p )
            if ( gone >> p & 1 )
                falls( p );
        if ( gone )
            flags();
        ends();
    }
    void World::falls( const int p )
    {
        _outs = static_cast<uint8_t>( _outs | 1 << p );
        for ( uint8_t & f : _fallen )
            f = static_cast<uint8_t>( f | 1 << p );
        for ( uint32_t i = 0; i < _map->things; ++i )
            if ( Thing & t = _map->thing[i]; t.owner == p )
                t.owner = NOBODY;
        for ( int i = 0; i < _armies; ++i )
            if ( _army[i].there && _army[i].owner == p )
                vanish( i, -1 );
    }
    void World::ends()
    {
        const uint8_t left = static_cast<uint8_t>( _map->playing & ~_outs );
        bool some = eye >= PLAYERS;
        for ( int p = 0; p < PLAYERS; ++p )
            some = some || ( human( p ) && !( _outs >> p & 1 ) );
        if ( !some )
            ending = LOST;
        else if ( _usual ) {
            int one = eye < PLAYERS && left >> eye & 1 ? eye : 0;
            while ( one < PLAYERS - 1 && !( left >> one & 1 ) )
                ++one;
            bool all = true;
            for ( int p = 0; p < PLAYERS; ++p )
                all = all && ( !( left >> p & 1 ) || friends( p, one ) );
            if ( all ) {
                for ( int p = 0; p < PLAYERS && eye < PLAYERS && _outs >> eye & 1; ++p ) /* one who is still there sees it */
                    if ( human( p ) && left >> p & 1 )
                        looks( p );
                ending = WON;
            }
        }
    }
    int World::chief( const int player ) const
    {
        for ( int p = 0; p < PLAYERS; ++p )
            if ( human( p ) && friends( p, player ) )
                return p;
        return player;
    }
    bool World::sided( const int player ) const
    {
        return player < PLAYERS && human( chief( player ) );
    }
    void World::looks( const int player )
    {
        if ( player == eye )
            return;
        if ( _view )
            _fog.turns( eye, player, *_view );
        eye = player;
        ++changes;
        ++owns;
        if ( _view )
            for ( int i = 0; i < _armies; ++i )
                stand( i );
    }
    const char * World::colour( const int player )
    {
        static const char * const NAME[PLAYERS] = { "Red", "Blue", "Green", "Orange", "Purple", "Teal" };
        return NAME[player >= 0 && player < PLAYERS ? player : 0];
    }
    /* the only side that has towns, the first person of it; NOBODY: there are several, or none */
    int World::sole() const
    {
        int one = NOBODY;
        for ( int i = 0; i < _towns; ++i )
            if ( const uint8_t p = where( _town[i] ).owner; p < PLAYERS ) {
                if ( one != NOBODY && !friends( one, p ) )
                    return NOBODY;
                one = chief( p );
            }
        return one;
    }
    /* each morning: a person who alone has towns has to keep them for some days; the computer's players do not win like this */
    void World::holds()
    {
        const int was = _sole;
        _sole = static_cast<int8_t>( _usual && human( sole() ) ? sole() : -1 );
        _held = _sole < 0 ? 0 : _sole == was ? static_cast<uint8_t>( _held + 1 ) : 0;
        if ( _sole >= 0 && _held >= HOLDS ) {
            for ( int p = 0; p < PLAYERS; ++p )
                if ( !friends( p, _sole ) && plays( p ) )
                    falls( p );
            flags();
        }
        judged();
    }

    /* what the person is told in the morning; false: nothing */
    bool World::news( char * const to, const uint32_t room )
    {
        uint32_t at = 0;
        to[0] = 0;
        const auto tell = [&]( const char * const key, const char * const what, const char * const by ) {
            char s[300];
            phrase( key, s, sizeof s );
            const char * const hole = what ? strstr( s, what ) : nullptr;
            const int n = hole ? snprintf( to + at, room - at, "%s%.*s%s%s", at ? "\n" : "", static_cast<int>( hole - s ), s, by, hole + strlen( what ) ) : snprintf( to + at, room - at, "%s%s", at ? "\n" : "", s );
            at = std::min( room - 1, at + static_cast<uint32_t>( std::max( n, 0 ) ) );
        };
        uint8_t none = 0, &fallen = eye < PLAYERS ? _fallen[eye] : none;
        if ( eye >= PLAYERS )
            std::swap( none, _fallen[0] );
        for ( int p = 0; p < PLAYERS; ++p )
            if ( fallen >> p & 1 && ( p != eye || ending == GOES_ON ) ) {
                /* "%name (%color) has been eliminated!", and in another edition "%name (the colour: %color) ...": a person's name, or the colour alone */
                char s[300], name[32], is[32];
                phrase( "eliminated.adventure_map", s, sizeof s );
                person( p, name, sizeof name );
                colour( p, is, sizeof is );
                if ( char * const c = strstr( s, "%color" ); c && !strcmp( name, is ) ) {
                    char *a = c, *b = c + 6;
                    while ( a > s && a[-1] != '(' && a[-1] != '%' )
                        --a;
                    if ( a > s && a[-1] == '(' && *b == ')' )
                        --a, ++b; /* all that is in the brackets */
                    else
                        a = c;
                    while ( a > s && a[-1] == ' ' )
                        --a;
                    memmove( a, b, strlen( b ) + 1 );
                }
                replaced( s, sizeof s, "%color", is );
                replaced( s, sizeof s, "%name", name );
                const int n = snprintf( to + at, room - at, "%s%s", at ? "\n" : "", s );
                at = std::min( room - 1, at + static_cast<uint32_t>( std::max( n, 0 ) ) );
            }
        fallen = 0;
        if ( ending == GOES_ON && _sole >= 0 ) {
            char days[8];
            snprintf( days, sizeof days, "%d", HOLDS - _held );
            const bool last = _held == HOLDS - 1;
            if ( !friends( _sole, eye ) ) { /* another person's side has them */
                if ( plays( eye ) )
                    tell( last ? "defeat_pending_singular.adventure_map" : "defeat_pending_plural.adventure_map", "%days", days );
            }
            else
                tell( !_held ? "victory_initiated.adventure_map" : last ? "victory_pending_singular.adventure_map" : "victory_pending_plural.adventure_map", "%days", days );
        }
        return at > 0;
    }
    bool World::news( Say & s )
    {
        memset( static_cast<void *>( &s ), 0, sizeof s );
        s.kind = Say::TELLS;
        const bool some = farewell( s.text, sizeof s.text ) || news( s.text, sizeof s.text );
        if ( ending != GOES_ON )
            phrase( ending == WON ? "victorious.combat" : "defeated.combat", s.title, sizeof s.title );
        return some || ending != GOES_ON;
    }
}
