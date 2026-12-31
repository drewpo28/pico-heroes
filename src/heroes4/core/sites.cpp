/*
 * pico-heroes - see h4.h: places on the map that need more than a word: creatures' lairs with their hoards, veins where a mine can be built, a shipyard,
 * a sanctuary an army hides in, a coliseum where one hero fights alone; who is hired in a dwelling or a tavern on the map (deal.cpp has the windows).
 * The numbers of the lairs are the game's own table.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"
#include "save.h"
#include "table.h"
#include "sound.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        constexpr int LAIRS = 24, KINDS_OF = 3, SHARES = MATERIALS + 1 /* the artifacts */, QUIET = 28, GROWN = 35, FINE = 256;
        constexpr int SHELTER = 200; /* gold a day */
        constexpr int PAGE = 0x2000; /* a parchment among a lamp's wishes: A_PARCHMENT has no room in Say::of */
        constexpr uint16_t IN_BAND = 0x8000; /* as in events.cpp */
        const uint8_t PRICE[MATERIALS] = { 1, 125, 125, 250, 250, 250, 250 };
        /* what an artifact counts in a hoard, the cheap ones first; as in the table: parchments, scrolls, potions, items, treasures, minor and major ones */
        enum Sort : uint8_t { SHEET, ROLL, POTION_, ITEM_, TREASURE_, MINOR_, MAJOR_, SORTS };
        const struct
        {
            uint8_t sort, level;
            uint16_t worth;
        } BOOTY[] = { { SHEET, 1, 250 }, { SHEET, 2, 450 }, { POTION_, 0, 500 }, { ITEM_, 0, 500 }, { ROLL, 1, 500 }, { SHEET, 3, 800 }, { ROLL, 2, 900 }, { SHEET, 4, 1500 }, { ROLL, 3, 1600 }, { TREASURE_, 0, 2000 }, { SHEET, 5, 2500 },
                      { ROLL, 4, 3000 }, { MINOR_, 0, 4000 }, { ROLL, 5, 5000 }, { MAJOR_, 0, 8000 } };
        constexpr int BOOTIES = sizeof BOOTY / sizeof *BOOTY;

        /* a mine is built over a vein: its picture, and for how much */
        const struct
        {
            const char *vein, *mine, *file;
            uint16_t gold;
            uint8_t wood, ore;
        } VEIN[MATERIALS] = { { "gold_vein", "gold_mine", "gold", 15000, 20, 20 },
                              { "logging_camp", "sawmill", "sawmill", 2500, 0, 0 },
                              { "ore_deposit", "ore_pit", "ore pit", 2500, 0, 0 },
                              { "crystal_vein", "crystal_mine", "crystal", 4000, 10, 0 },
                              { "sulfur_vein", "sulfur_mine", "sulfur", 4000, 10, 0 },
                              { "cinnabar_deposit", "alchemists_lab", "alchemists lab", 5000, 0, 0 },
                              { "gem_vein", "gem_mine", "gem", 4000, 10, 0 } };
        const uint8_t DAILY[MATERIALS] = { 0, 2, 2, 1, 1, 1, 1 };

        uint32_t hashed( const char * const s )
        {
            return Store::hash( s, static_cast<uint32_t>( strlen( s ) ) );
        }
    }

    struct Lair /* a line of the table */
    {
        uint32_t word, worth; /* of all who are there at the start, in gold */
        uint16_t who[KINDS_OF], many[KINDS_OF], daily[KINDS_OF]; /* 256: one */
        uint8_t first[SHARES], later[SHARES], most[SORTS], all;  /* shares of the hoard at the start, and of what comes to it */
    };
    struct Hoard
    {
        uint32_t worth;
        uint8_t rest[KINDS_OF], days; /* parts of a creature; so long nobody comes back */
    };
    struct World::Sites
    {
        Lair lair[LAIRS];
        int lairs;
        Hoard * hoard;
        uint32_t hoards;
        Spot buried[COLOURS];
        uint8_t laid[COLOURS]; /* 1: it is there, 2: it was found */
        Stack foes[STACKS]; /* of the coliseum */
        uint16_t champion;  /* who fights there */
        void grow( const World & w, Hoard & h, const Lair & l, Band & b, int days ) const;
    };

    bool World::sited()
    {
        _sites = static_cast<Sites *>( bigAlloc( sizeof( Sites ) ) );
        if ( !_sites )
            return false;
        memset( static_cast<void *>( _sites ), 0, sizeof( Sites ) );
        _sites->champion = NONE;
        for ( Table t( *_store, "table.creature_banks" ); t.row() && _sites->lairs < LAIRS; ) {
            Lair & l = _sites->lair[_sites->lairs];
            l = {};
            const Word word = t.cell( 0 );
            if ( !word.n )
                continue;
            l.word = Store::hash( word.s, word.n );
            uint32_t worth = 0;
            int n = 0;
            for ( int i = 0; i < KINDS_OF; ++i ) {
                const Word who = t.cell( 3 + i * 3 ), daily = t.cell( 2 + i * 3 );
                l.who[i] = NONE;
                for ( int c = 0; c < _creatures && who.n; ++c )
                    if ( who.is( _creature[c].word ) )
                        l.who[i] = static_cast<uint16_t>( c );
                if ( l.who[i] == NONE )
                    continue;
                ++n;
                l.many[i] = static_cast<uint16_t>( t.number( 1 + i * 3 ) );
                /* so many creatures, with a point */
                uint32_t whole = 0, part = 0, by = 1;
                bool behind = false;
                for ( uint32_t k = 0; k < daily.n; ++k )
                    if ( daily.s[k] == '.' )
                        behind = true;
                    else if ( daily.s[k] >= '0' && daily.s[k] <= '9' ) {
                        if ( !behind )
                            whole = whole * 10 + daily.s[k] - '0';
                        else if ( by < 10000 )
                            part = part * 10 + daily.s[k] - '0', by *= 10;
                    }
                l.daily[i] = static_cast<uint16_t>( whole * FINE + part * FINE / by );
                worth += _creature[l.who[i]].experience * l.many[i];
            }
            if ( !n )
                continue; /* the table's head */
            l.worth = worth * 3 + 1000;
            for ( int i = 0; i < SHARES; ++i ) {
                l.first[i] = static_cast<uint8_t>( t.number( 10 + i ) );
                l.later[i] = static_cast<uint8_t>( t.number( 18 + i ) );
            }
            for ( int i = 0; i < SORTS; ++i )
                l.most[i] = static_cast<uint8_t>( t.number( 26 + i ) );
            l.all = static_cast<uint8_t>( t.number( 33 ) );
            ++_sites->lairs;
        }
        return true;
    }
    void World::unsited()
    {
        if ( _sites )
            bigFree( _sites->hoard );
        bigFree( _sites );
        _sites = nullptr;
    }

    void World::Sites::grow( const World & w, Hoard & h, const Lair & l, Band & b, const int days ) const
    {
        for ( int i = 0; i < KINDS_OF; ++i ) {
            if ( l.who[i] == NONE )
                continue;
            const int all = h.rest[i] + l.daily[i] * days * w.setup.hard() / 100, more_ = all / FINE;
            h.rest[i] = static_cast<uint8_t>( all % FINE );
            if ( !more_ )
                continue;
            w.into( b.stack, l.who[i], more_ );
            h.worth += w._creature[l.who[i]].experience * more_ * 3u;
        }
    }

    /* at the start: what such a place has. false: it is no place of this file */
    bool World::sets( const uint32_t i )
    {
        Place & p = _map->place[i];
        State & s = _state[i];
        Thing & t = _map->thing[p.thing];
        const auto keeps = [&]() {
            Band b = {};
            for ( Stack & k : b.stack )
                k = { NONE, 0 };
            p.band = static_cast<uint16_t>( _map->bands );
            return more( _map->band, _map->bands, b );
        };
        switch ( KIND[p.kind].is ) {
        case IS_LAIR: {
            const Lair * const l = std::find_if( _sites->lair, _sites->lair + _sites->lairs, [&]( const Lair & x ) { return x.word == p.sort; } );
            if ( l == _sites->lair + _sites->lairs || !keeps() )
                return true;
            Hoard h = {};
            h.worth = l->worth;
            Band & b = _map->band[p.band];
            for ( int k = 0; k < KINDS_OF; ++k )
                if ( l->who[k] != NONE )
                    into( b.stack, l->who[k], l->many[k] );
            _sites->grow( *this, h, *l, b, static_cast<int>( chance( GROWN + 1 ) ) );
            s.what[1] = static_cast<uint16_t>( _sites->hoards );
            s.what[2] = static_cast<uint16_t>( l - _sites->lair );
            p.guarded = more( _sites->hoard, _sites->hoards, h );
            return true;
        }
        case IS_VEIN:
            for ( int k = 0; k < MATERIALS; ++k )
                if ( p.sort == hashed( VEIN[k].vein ) ) {
                    s.kind = static_cast<uint8_t>( k );
                    s.many = k ? DAILY[k] : 1000;
                    /* the picture is unpacked with those of the map: it cannot be added later */
                    char file[40];
                    snprintf( file, sizeof file, "mine.%s", VEIN[k].file );
                    Thing mine = t;
                    mine.model = NONE;
                    picture( mine, file );
                    s.what[1] = mine.model;
                }
            return true;
        case IS_REFUGE:
        case IS_HAVEN:
            keeps();
            t.owner = NOBODY;
            return true;
        default:
            return false;
        }
    }

    /* ---- every morning ---- */
    void World::nights( const uint32_t i )
    {
        Place & p = _map->place[i];
        State & s = _state[i];
        Thing & t = _map->thing[p.thing];
        if ( t.kind == GONE )
            return;
        switch ( KIND[p.kind].is ) {
        case IS_LAIR: {
            if ( s.what[1] == NONE || s.what[1] >= _sites->hoards )
                return;
            Hoard & h = _sites->hoard[s.what[1]];
            if ( h.days ) {
                --h.days;
                return;
            }
            Band & b = _map->band[p.band];
            _sites->grow( *this, h, _sites->lair[s.what[2]], b, 1 );
            p.guarded = std::any_of( b.stack, b.stack + STACKS, []( const Stack & k ) { return k.what != NONE; } );
            return;
        }
        case IS_REFUGE:
        case IS_HAVEN: {
            const uint8_t who = t.owner;
            const bool paid = who < PLAYERS && s.many >> who & 1;
            s.many = 0;
            if ( who >= PLAYERS )
                return;
            Stack( &in )[STACKS] = _map->band[p.band].stack;
            s.what[1] = NONE; /* it has rested */
            if ( !paid && funds[who][GOLD] < SHELTER )
                emerges( i );
            else {
                if ( !paid )
                    gain( who, GOLD, -SHELTER );
                for ( Stack & k : in )
                    if ( k.what != NONE && k.what & HERO )
                        wakes( k.what & ~HERO, who, in );
            }
            return;
        }
        case IS_INN:
            s.left -= s.left > 0;
            return;
        default:
            return;
        }
    }

    /* ---- the hoard of a lair whose creatures were beaten ---- */
    void World::plunders()
    {
        const State & s = _state[_at];
        char list[400] = "";
        if ( s.what[1] == NONE || s.what[1] >= _sites->hoards )
            return tells( "empty" );
        Hoard & h = _sites->hoard[s.what[1]];
        const Lair & l = _sites->lair[s.what[2]];
        h.days = QUIET;
        const auto sum = []( const uint8_t ( &of )[SHARES], const int to ) {
            int n = 0;
            for ( int i = 0; i < to; ++i )
                n += of[i];
            return n;
        };
        const auto drawn = [&]( const int i ) { /* an artifact of that line */
            const uint8_t sort = BOOTY[i].sort;
            if ( sort != SHEET && sort != ROLL )
                return relic( sort == POTION_ ? 8 : sort - ITEM_ );
            const int spell = oneOf( static_cast<int>( chance( 5 ) ), BOOTY[i].level );
            return spell >= 0 ? ( sort == ROLL ? A_SCROLL : A_PARCHMENT ) | spell : int{ NONE };
        };
        if ( l.word == hashed( "magic_lamp" ) ) {
            /* one wish, as its words say: all that the lamp holds in one material, or its best artifact. How much the original offers is not known: a guess.
               Say has eight icons: seven materials leave room for one artifact of the layer's two */
            tells( "defeat" );
            say->kind = Say::CHOOSES;
            say->layout = Say::LAMP;
            say->rows = say->icons = 0;
            for ( int k = 0; k < MATERIALS; ++k ) {
                int32_t many = static_cast<int32_t>( h.worth / PRICE[k] );
                many -= k == GOLD ? many % 250 : 0;
                if ( many <= 0 )
                    continue;
                iconOf( k, many );
                if ( char * const space = strchr( say->icon[say->icons - 1].words, ' ' ) )
                    *space = 0;
                say->of[say->rows++] = static_cast<int16_t>( k );
            }
            for ( int i = BOOTIES - 1; i >= 0 && say->icons < static_cast<int>( sizeof say->icon / sizeof *say->icon ); --i ) {
                if ( !l.most[BOOTY[i].sort] || BOOTY[i].worth > h.worth )
                    continue;
                const int is = drawn( i );
                if ( is == NONE || is < 0 )
                    continue;
                char name[56];
                nameOf( is, false, name, sizeof name );
                pictureOf( is, name );
                say->of[say->rows++] = static_cast<int16_t>( MATERIALS + ( is & A_PARCHMENT ? PAGE | ( is & 0xFF ) : is ) );
                break;
            }
            return;
        }
        int64_t first = l.worth, later = h.worth - l.worth;
        uint8_t n[BOOTIES] = {};
        int things = 0;
        if ( l.all ) { /* a part of it in artifacts: as many of each sort as it has room for */
            const int a = sum( l.first, SHARES ), b = sum( l.later, MATERIALS ) + l.later[MATERIALS];
            int32_t rest = static_cast<int32_t>( ( a ? first * l.first[MATERIALS] / a : 0 ) + ( b ? later * l.later[MATERIALS] / b : 0 ) );
            const int32_t meant = rest;
            for ( bool some = true; some && rest > 0; ) {
                some = false;
                int32_t open = 0;
                for ( int i = 0; i < BOOTIES; ++i )
                    open += l.most[BOOTY[i].sort] > n[i] ? BOOTY[i].worth : 0;
                for ( int i = BOOTIES - 1; i >= 0; --i )
                    if ( const int room = l.most[BOOTY[i].sort] - n[i]; room > 0 ) {
                        const int more_ = static_cast<int>( std::min<int32_t>( rest / open, room ) );
                        open -= BOOTY[i].worth;
                        if ( more_ <= 0 )
                            continue;
                        n[i] = static_cast<uint8_t>( n[i] + more_ );
                        rest -= more_ * BOOTY[i].worth;
                        things += more_;
                        some = true;
                    }
            }
            /* too many: the cheapest stay away, and with a rest one more, as in the original */
            for ( int i = 0, over = things > l.all ? things - l.all : things == l.all && rest > 0; i < BOOTIES && over > 0; ++i ) {
                const int less = std::min<int>( over, n[i] );
                n[i] = static_cast<uint8_t>( n[i] - less );
                rest += less * BOOTY[i].worth;
                things -= less;
                over -= less;
            }
            const int64_t used = meant - rest, part = h.worth ? used * first / h.worth : 0;
            first -= part;
            later -= used - part;
        }
        /* the rest in what there is of it, from the gems down to the gold, which takes what was too little for one of the others */
        int32_t amount[MATERIALS] = {};
        int a = sum( l.first, MATERIALS ), b = sum( l.later, MATERIALS );
        for ( int k = MATERIALS - 1; k >= 0 && first + later > 0; --k ) {
            const int64_t is = ( ( a ? first * l.first[k] / a : 0 ) + ( b ? later * l.later[k] / b : 0 ) ) / PRICE[k];
            amount[k] = static_cast<int32_t>( std::max<int64_t>( is, 0 ) );
            const int64_t used = int64_t{ amount[k] } * PRICE[k], part = used * first / ( first + later );
            first -= part;
            later -= used - part;
            a -= l.first[k];
            b -= l.later[k];
        }
        amount[GOLD] -= amount[GOLD] % 250;

        tells( "defeat" );
        int all = things, done = 0;
        for ( const int32_t k : amount )
            all += k > 0;
        size_t at = 0;
        const auto lists = [&]( const char * const what ) {
            const bool last = ++done == all;
            const int k = snprintf( list + at, sizeof list - at, "%s%s%s%s", done == 1 ? "" : last ? " " : ", ", done > 1 && last ? _word[kept::AND] : "", done > 1 && last ? " " : "", what );
            at = std::min( sizeof list - 1, at + static_cast<size_t>( std::max( k, 0 ) ) );
        };
        for ( int k = 0; k < MATERIALS; ++k )
            if ( amount[k] > 0 ) {
                char s_[40];
                snprintf( s_, sizeof s_, "%ld %s", static_cast<long>( amount[k] ), _word[k] );
                lists( s_ );
                iconOf( k, amount[k] );
                gain( me, k, amount[k] );
            }
        for ( int i = 0; i < BOOTIES; ++i )
            for ( ; n[i]; --n[i] ) {
                const int is = drawn( i );
                if ( is == NONE || is < 0 )
                    continue;
                char name[72];
                nameOf( is, true, name, sizeof name );
                give( is );
                lists( name );
            }
        put( "%reward_list", list );
    }

    /* the wish of a lamp: what plunders() offered */
    void World::wished( const int what )
    {
        const State & s = _state[_at];
        if ( what < 0 || s.what[1] == NONE || s.what[1] >= _sites->hoards )
            return;
        if ( what >= MATERIALS ) {
            const int is = what - MATERIALS;
            return hand( is & PAGE ? A_PARCHMENT | ( is & 0xFF ) : is, static_cast<uint16_t>( chosen ) );
        }
        int32_t many = static_cast<int32_t>( _sites->hoard[s.what[1]].worth / PRICE[what] );
        gain( me, what, many - ( what == GOLD ? many % 250 : 0 ) );
    }

    /* ---- visits ---- */
    int32_t World::hoards( const uint32_t place ) const
    {
        const State & s = _state[place];
        return s.what[1] < _sites->hoards ? static_cast<int32_t>( _sites->hoard[s.what[1]].worth ) : 0;
    }

    /* the place is one of this file; false: it is not */
    bool World::calledOn()
    {
        const Place & p = _map->place[_at];
        Thing & t = _map->thing[p.thing];
        State & s = _state[_at];
        Army & a = _army[chosen];
        uint16_t who[STACKS];
        const int heroes = heroesOf( a, who );
        const Is is = KIND[p.kind].is;
        switch ( is ) {
        case IS_LAIR:
            s.kind = static_cast<uint8_t>( s.kind | 1 << me );
            if ( p.guarded )
                warns( "Initial" );
            else if ( _beaten[0] )
                plunders();
            else
                tells( "empty" );
            return true;
        case IS_VEIN: {
            const auto & v = VEIN[s.kind];
            const int32_t cost[3] = { v.gold, v.wood, v.ore };
            char list[80] = "";
            size_t n = 0;
            for ( int k = 0; k < 3; ++k )
                if ( const int32_t less = cost[k] - funds[me][k]; less > 0 )
                    n += static_cast<size_t>( snprintf( list + n, sizeof list - n, "%s%ld %s", n ? ", " : "", static_cast<long>( less ), _word[k] ) );
            tells( n ? "insufficient.materials" : "Initial" );
            put( "%material_list", list );
            for ( int k = 0; k < 3; ++k )
                if ( cost[k] )
                    iconOf( k, cost[k] );
            say->kind = n ? Say::TELLS : Say::ASKS;
            return true;
        }
        case IS_DREAM: { /* each one teaches 500 more than the one before it */
            uint16_t anew[STACKS];
            int n = 0;
            bool dead = false;
            for ( const Stack & k : a.stack )
                dead = dead || ( k.what != NONE && k.what & HERO && _deeds[k.what & ~HERO].dead );
            for ( int i = 0; i < heroes; ++i )
                if ( !visited( who[i], true ) )
                    anew[n++] = who[i];
            tells( !heroes ? ( dead ? "dead_heroes" : "no_heroes" ) : !n ? "visited" : n == 1 ? "one_hero" : "several_heroes" );
            speaksOf( anew, n );
            put( "%experience", "500" );
            for ( int i = 0; i < n; ++i ) {
                Deeds & d = _deeds[anew[i]];
                d.dreams = static_cast<uint8_t>( std::min( d.dreams + 1, 250 ) );
                learn( anew[i], d.dreams * 500u );
            }
            return true;
        }
        case IS_CAMP: {
            uint16_t anew[STACKS];
            int n = 0;
            for ( int i = 0; i < heroes; ++i )
                if ( !visited( who[i], true ) )
                    anew[n++] = who[i];
            tells( !heroes ? "no_heroes" : !n ? "visited" : n == 1 ? "one_hero" : "several_heroes" );
            speaksOf( anew, n );
            for ( int i = 0; i < n; ++i ) {
                _deeds[anew[i]].speed = static_cast<int8_t>( std::min( _deeds[anew[i]].speed + 1, 120 ) );
                iconOf( "speed", 1, kept::QUICK, _map->hero[anew[i]].name );
            }
            return true;
        }
        case IS_LIGHT:
        case IS_YARD:
            if ( is == IS_LIGHT && t.owner != me && friends( t.owner, me ) ) {
                tells( "refused_ally" );
                return true;
            }
            if ( !friends( t.owner, me ) ) {
                if ( !heroes ) {
                    tells( "no_heroes" );
                    return true;
                }
                t.owner = static_cast<uint8_t>( me );
                owned( t );
                if ( is == IS_LIGHT )
                    tells( "Initial" );
                if ( me >= PLAYERS )
                    return true;
            }
            else if ( is == IS_LIGHT )
                tells( "Empty" );
            if ( is == IS_YARD ) {
                Spot at{};
                const bool room = shipBy( t, at ), poor = funds[me][GOLD] < SHIP_GOLD || funds[me][WOOD] < SHIP_WOOD;
                tells( !room ? "full" : poor ? "Denied" : "Initial" );
                char list[60];
                snprintf( list, sizeof list, "%ld %s %s %ld %s", static_cast<long>( SHIP_GOLD ), _word[GOLD], _word[kept::AND], static_cast<long>( SHIP_WOOD ), _word[WOOD] );
                put( "%material_list", list );
                if ( room ) {
                    iconOf( GOLD, SHIP_GOLD );
                    iconOf( WOOD, SHIP_WOOD );
                }
                say->kind = room && !poor ? Say::ASKS : Say::TELLS;
            }
            return true;
        case IS_REFUGE:
        case IS_HAVEN: {
            for ( const Stack & k : a.stack )
                if ( k.what != NONE && k.what & HERO )
                    _deeds[k.what & ~HERO].dead = false;
            const bool full = t.owner < PLAYERS, paid = s.many >> me & 1;
            tells( full ? "Denied" : paid ? "paid" : "Initial" );
            say->kind = !full && ( paid || funds[me][GOLD] >= SHELTER ) ? Say::ASKS : Say::TELLS;
            say->layout = Say::REFUGE; /* the game's own window, with a door */
            phrase( "sanctuary_entry.misc", say->row[0], sizeof say->row[0] );
            return true;
        }
        case IS_GAME: { /* the coliseum: who fights */
            uint16_t anew[STACKS];
            int n = 0;
            const bool any = std::any_of( a.stack, a.stack + STACKS, []( const Stack & k ) { return k.what != NONE && k.what & HERO; } );
            for ( int i = 0; i < heroes; ++i )
                if ( !visited( who[i], false ) )
                    anew[n++] = who[i];
            tells( !any ? "No hero" : !heroes ? "dead_heroes" : !n ? "Visited" : "Initial" );
            if ( !n )
                return true;
            say->kind = Say::CHOOSES;
            say->layout = Say::ARENA; /* the game's own window: the prize, and who may fight for it */
            char prize[24];
            phrase( "plus_1_level.tree_of_knowledge", prize, sizeof prize );
            icon( Say::STAT, hashed( "experience" ), prize );
            for ( int i = 0; i < n; ++i ) {
                say->of[i] = static_cast<int16_t>( anew[i] );
                namesOf( anew + i, 1, say->row[i], sizeof say->row[i] );
                face( anew[i], say->row[i] );
                ++say->rows;
            }
            return true;
        }
        case IS_INN:
            if ( s.left )
                tells( "empty" );
            else if ( !roomFor( SITE | _at, HERO ) )
                tells( "denied" );
            else {
                tells( "Help" );
                say->kind = Say::HIRES;
                say->of[0] = static_cast<int16_t>( _at );
                say->of[1] = 1;
            }
            return true;
        case IS_ORACLE: {
            const int colour = coloured( static_cast<uint32_t>( _at ) );
            const bool been = s.kind >> me & 1;
            if ( colour >= COLOURS || !needed( colour ) )
                return true;
            s.kind = static_cast<uint8_t>( s.kind | 1 << me );
            if ( !_sites->laid[colour] && looked( me, colour ) >= needed( colour ) )
                buries( static_cast<uint32_t>( _at ), colour );
            tells( _sites->laid[colour] == 2 ? "completed" : been ? "Empty" : "Initial" );
            if ( !been && _sites->laid[colour] != 2 && me == eye )
                puzzle = colour;
            return true;
        }
        case IS_MARKET:
            tells( "Help" );
            say->kind = Say::TRADES;
            say->of[0] = 2;
            return true;
        case IS_SMITH:
        case IS_SHELF: {
            uint16_t has[WARES];
            char list[400] = "";
            wares( _at, has );
            for ( const uint16_t w : has )
                if ( w != NONE ) {
                    const size_t n = strlen( list );
                    snprintf( list + n, sizeof list - n, "%s", n ? ", " : "" );
                    nameOf( w, true, list + strlen( list ), static_cast<uint32_t>( sizeof list - strlen( list ) ) );
                }
            tells( "Help" );
            put( "%artifact_list", list );
            say->kind = Say::SELLS;
            say->of[0] = static_cast<int16_t>( _at );
            return true;
        }
        default:
            return false;
        }
    }

    /* a dwelling that is the player's now */
    void World::recruits()
    {
        const State & s = _state[_at];
        if ( s.what[0] == NONE )
            return;
        const Creature & c = _creature[s.what[0]];
        if ( !s.many )
            tells( "Empty" );
        else if ( !roomFor( SITE | _at, s.what[0] ) ) {
            say->kind = Say::TELLS;
            phrase( "no_room.dwelling", say->text, sizeof say->text );
        }
        else {
            tells( "help_visited" );
            say->kind = Say::HIRES;
            say->of[0] = static_cast<int16_t>( _at );
            say->of[1] = 0;
        }
        put( "%creature_name", c.name );
        put( "%Creature_name", c.name );
        put( "%creatures", c.name );
    }

    /* the player has said yes, or whom: of is the row's, -1 */
    bool World::settlesOn( const int choice, const int of )
    {
        Place & p = _map->place[_at];
        Thing & t = _map->thing[p.thing];
        State & s = _state[_at];
        const Is is = KIND[p.kind].is;
        switch ( is ) {
        case IS_VEIN: {
            const auto & v = VEIN[s.kind];
            if ( choice < 1 || funds[me][GOLD] < v.gold || funds[me][WOOD] < v.wood || funds[me][ORE] < v.ore )
                return true;
            gain( me, GOLD, -v.gold );
            gain( me, WOOD, -v.wood );
            gain( me, ORE, -v.ore );
            tells( "paid" );
            iconOf( s.kind, s.many, true );
            p.kind = kindOf( { "mine", 4 } );
            p.sort = hashed( v.mine );
            t.owner = static_cast<uint8_t>( me );
            looks( t, s.what[1] );
            owned( t );
            return true;
        }
        case IS_YARD: {
            Spot at{};
            if ( choice > 0 && funds[me][GOLD] >= SHIP_GOLD && funds[me][WOOD] >= SHIP_WOOD && shipBy( t, at ) ) {
                const Stack & first = _army[chosen].stack[leader( _army[chosen] )];
                launches( at, first.what & HERO ? alignmentOf( first.what & ~HERO ) : _creature[first.what].alignment );
            }
            return true;
        }
        case IS_REFUGE:
        case IS_HAVEN: {
            if ( t.owner == me ) { /* it is left */
                if ( choice > 0 && !emerges( static_cast<uint32_t>( _at ) ) )
                    tells( "help_full" );
                return true;
            }
            Army & a = _army[chosen];
            if ( choice < 1 || t.owner < PLAYERS || ( !( s.many >> me & 1 ) && funds[me][GOLD] < SHELTER ) )
                return true;
            if ( !( s.many >> me & 1 ) )
                gain( me, GOLD, -SHELTER );
            s.many = static_cast<uint16_t>( s.many | 1 << me );
            s.what[1] = static_cast<uint16_t>( std::clamp<int32_t>( a.left, 0, 32000 ) ); /* today it goes no further than it could */
            s.kind = a.boat;
            t.owner = static_cast<uint8_t>( me );
            memcpy( _map->band[p.band].stack, a.stack, sizeof a.stack );
            vanish( chosen, OF_BAND | p.band );
            flags();
            _fog.begin();
            watch();
            ++changes;
            return true;
        }
        case IS_GAME:
            if ( of >= 0 ) {
                const Creature * c = nullptr;
                const char * const foe = p.sort == hashed( "magic" ) ? "faerie dragon" : "black dragon";
                for ( Stack & k : _sites->foes )
                    k = { NONE, 0 };
                for ( int i = 0; i < _creatures; ++i )
                    if ( !strcasecmp( _creature[i].word, foe ) ) {
                        c = _creature + i;
                        const int worth = ( _deeds[of].level + 1 ) * 100, n = std::max<int>( 1, ( worth * 2 + c->experience ) / ( c->experience * 2 ) * ( me == eye ? setup.hard() : 100 ) / 100 );
                        _sites->foes[p.sort == hashed( "magic" ) ? 3 : 4] = { static_cast<uint16_t>( i ), static_cast<uint16_t>( n ) };
                    }
                if ( !c )
                    return true;
                _sites->champion = static_cast<uint16_t>( of );
                _against = A_GAME;
            }
            return true;
        default:
            return false;
        }
    }

    /* the coliseum's fight is over */
    void World::played( const bool won )
    {
        Table texts( *_store, _mute ? "" : "table.adventure object" );
        _table = &texts;
        const uint16_t hero = _sites->champion;
        nameOf( _map->thing[_map->place[_at].thing], say->title, sizeof say->title );
        tells( won ? "Victory" : "Loss" );
        speaksOf( &hero, 1 );
        char list[60];
        listOf( _sites->foes, true, list, sizeof list );
        put( "%the_creatures", list );
        if ( won ) {
            visited( hero, true );
            learn( hero, h4::needs( earned( hero ) + 1 ) - _deeds[hero].experience );
        }
        _sites->champion = NONE;
        _table = nullptr;
    }
    Stack ( &World::gladiators() )[STACKS]
    {
        return _sites->foes;
    }
    int World::champion() const
    {
        return _sites ? _sites->champion : int( NONE );
    }

    /* the names of some heroes and how one speaks of them, put into the text */
    void World::speaksOf( const uint16_t * const who, const int n )
    {
        char names[160];
        namesOf( who, n, names, sizeof names );
        const bool man = n && _map->hero[who[0]].man == 1;
        for ( const char * const word : { "%hero_name", "%hero_names", "%Hero_name", "%Hero_names" } )
            put( word, names );
        for ( char * const s : { say->text, say->left, say->right } )
            speaks( s, s == say->text ? sizeof say->text : s == say->left ? sizeof say->left : sizeof say->right, man );
    }

    /* ---- hiring and trade ---- */
    const Stack ( &World::hirersOf( const int town ) const )[STACKS]
    {
        return !( town & SITE ) ? _town[town].stack : _convoys && _convoys->town >= 0 ? _convoys->load : _army[chosen].stack;
    }
    void World::joined()
    {
        reshape( chosen );
        _army[chosen].left = std::min<int32_t>( _army[chosen].left, mostOf( _army[chosen], _army[chosen].boat != 255 ) );
        stand( chosen );
        _fog.begin();
        watch();
        ++changes;
    }
    void World::rate( const int from, const int to, const int dear, int & gives, int & gets )
    {
        gets = PRICE[from];
        gives = PRICE[to] * dear;
        for ( int k = 2; k <= gets; ++k )
            while ( !( gets % k ) && !( gives % k ) )
                gets /= k, gives /= k;
        if ( to == GOLD ) { /* by ones */
            gets /= gives;
            gives = 1;
        }
    }
    bool World::trade( const int from, const int to, const int dear, const int times )
    {
        int gives = 0, gets = 0;
        if ( from == to || times < 1 )
            return false;
        rate( from, to, dear, gives, gets );
        if ( int64_t{ gives } * times > funds[me][from] )
            return false;
        gain( me, from, -gives * times );
        gain( me, to, gets * times );
        return true;
    }

    bool World::shares( const int player ) const
    {
        return player >= 0 && player < PLAYERS && player != me && plays( player ) && friends( player, me );
    }
    bool World::share( const int player, const int material, const int32_t n )
    {
        if ( n < 1 || material < 0 || material >= MATERIALS || !shares( player ) || n > funds[me][material] )
            return false;
        gain( me, material, -n );
        gain( player, material, n );
        return true;
    }

    /* ---- the oracles: who has seen enough of one colour knows where something is buried ---- */
    int World::coloured( const uint32_t place ) const
    {
        static const char * const NAME[COLOURS] = { "gold", "red", "blue", "white", "black", "green", "purple", "orange", "yellow", "brown", "silver", "bronze" };
        int i = 0;
        while ( i < COLOURS && _map->place[place].sort != hashed( NAME[i] ) )
            ++i;
        return i;
    }
    int World::needed( const int colour ) const
    {
        int n = 0;
        for ( uint32_t i = 0; i < _map->places; ++i )
            n += KIND[_map->place[i].kind].is == IS_ORACLE && coloured( i ) == colour;
        return std::min<int>( n, std::max<int>( _map->riches->needed[colour], 1 ) );
    }
    int World::looked( const int player, const int colour ) const
    {
        int n = 0;
        for ( uint32_t i = 0; i < _map->places; ++i )
            n += KIND[_map->place[i].kind].is == IS_ORACLE && _state[i].kind >> player & 1 && coloured( i ) == colour;
        return n;
    }
    int World::seen( const int colour ) const
    {
        return eye < PLAYERS ? looked( eye, colour ) : 0;
    }
    const Spot * World::buried( const int colour ) const
    {
        return colour >= 0 && _sites->laid[colour] == 1 && seen( colour ) >= needed( colour ) ? _sites->buried + colour : nullptr;
    }
    /* near a marker of its colour, or near the last oracle: in half of the way that is allowed, as in the original */
    void World::buries( const uint32_t place, const int colour )
    {
        const Riches & r = *_map->riches;
        const Thing & last = _map->thing[_map->place[place].thing];
        Spot to = _army[chosen].at;
        uint32_t n = 0;
        const auto around = [&]( const Thing & t, const int rows, const int columns, const int radius ) {
            const int far = ( radius * 2 + 1 ) / 4;
            for ( int y = -far; y < rows + far; ++y )
                for ( int x = -far; x < columns + far; ++x ) {
                    const Spot s{ static_cast<int16_t>( t.row + y ), static_cast<int16_t>( t.column + x ), t.level, false };
                    const Cell * const c = _map->cell( s.row, s.column, s.level );
                    if ( !c || ( c->ground & 31 ) == LAVA || y * y + x * x > radius * radius || !_ways.there( s ) || _ways.sea( s ) || _ways.blocked( s ) || _ways.enters( s ) || _ways.held( s ) != Ways::FREE )
                        continue;
                    if ( !chance( ++n ) )
                        to = s;
                }
        };
        bool some = false;
        for ( uint32_t i = 0; i < r.marks; ++i )
            if ( r.mark[i].colour == colour ) {
                around( _map->thing[r.mark[i].thing], 1, 1, r.mark[i].radius );
                some = true;
            }
        const Head * const h = _view->headOf( last );
        if ( !some )
            around( last, h ? h->rows : 1, h ? h->columns : 1, 4 );
        to.up = false;
        _sites->buried[colour] = to;
        _sites->laid[colour] = 1;
    }
    void World::dig()
    {
        static const char * const USUAL[COLOURS] = { "grail", "flaming_arrow", "archmages_spellbook", "supreme_crown_of_the_magi", "neeners_invulnerable_cloak", "hawkins_bow_of_speed", "sword_of_the_gods", "greater_ring_of_vulnerability",
                                                     "staads_scarab_of_summoning", "minotaurs_battleax", "adamantine_armor", "adamantine_shield" };
        _at = -1;
        say->kind = Say::NOTHING;
        say->icons = say->rows = 0;
        say->poor = false;
        say->title[0] = say->text[0] = say->left[0] = say->right[0] = 0;
        if ( chosen < 0 || _walks || _against != PEACE )
            return;
        Army & a = _army[chosen];
        say->kind = Say::TELLS;
        say->x = static_cast<int16_t>( _map->x( a.at.row, a.at.column ) );
        say->y = static_cast<int16_t>( _map->y( a.at.row, a.at.column ) );
        say->level = a.at.level;
        const auto says = [this]( const char * const key ) { phrase( key, say->text, sizeof say->text ); };
        if ( a.at.up )
            return says( "dig_on_bridge.dialog" );
        if ( a.left < mostOf( a, a.boat != 255 ) )
            return says( "dig_denied.dialog" );
        a.left = 0;
        ++changes;
        if ( me == eye )
            sound( "miscellaneous.dig" );
        says( "dig_failed.dialog" );
        for ( int c = 0; c < COLOURS; ++c ) {
            if ( _sites->laid[c] != 1 || !_sites->buried[c].is( a.at ) )
                continue;
            says( "dig_success.dialog" );
            _sites->laid[c] = 2;
            const Riches & r = *_map->riches;
            for ( uint32_t i = 0; i < r.rewards; ++i ) {
                const Riches::Reward & is = r.reward[i];
                if ( is.colour != c )
                    continue;
                if ( is.material < MATERIALS ) {
                    const int32_t n = static_cast<int32_t>( std::min<uint32_t>( is.many, 99999999 ) );
                    gain( me, is.material, n );
                    iconOf( is.material, n );
                    continue;
                }
                int what = is.material == 255 ? relicNumbered( is.what, is.spell ) : -1;
                for ( int k = 0; is.material == 254 && k < _relics; ++k )
                    if ( _relic[k].word == hashed( USUAL[c] ) )
                        what = k;
                for ( uint32_t k = 0; what >= 0 && k < std::min<uint32_t>( is.many, 20 ); ++k )
                    give( what );
            }
        }
    }

    /* ---- who is in a sanctuary comes out ---- */
    bool World::sheltered( const Thing & t ) const
    {
        const Place * const p = _map->placeOf( t );
        return p && ( KIND[p->kind].is == IS_REFUGE || KIND[p->kind].is == IS_HAVEN ) && t.owner < PLAYERS;
    }
    /* the person points at one of its own: whether it shall be left */
    bool World::knocks( const Thing & t )
    {
        if ( !sheltered( t ) || t.owner != me || _against != PEACE )
            return false;
        _at = static_cast<int>( _map->placeOf( t ) - _map->place );
        Table texts( *_store, "table.adventure object" );
        _table = &texts;
        nameOf( t, say->title, sizeof say->title );
        say->icons = say->rows = 0;
        say->poor = false;
        say->x = static_cast<int16_t>( _map->x( t.row, t.column ) );
        say->y = static_cast<int16_t>( _map->y( t.row, t.column ) );
        say->level = t.level;
        tells( "exit" );
        say->kind = Say::ASKS;
        _table = nullptr;
        return true;
    }
    bool World::emerges( const uint32_t place )
    {
        Place & p = _map->place[place];
        Thing & t = _map->thing[p.thing];
        State & s = _state[place];
        Spot to{};
        const bool sea = s.kind != 255;
        if ( t.owner >= PLAYERS || !exitOf( t, sea, to ) )
            return false;
        const int i = newArmy();
        if ( i < 0 )
            return false;
        Army & a = _army[i];
        Stack( &in )[STACKS] = _map->band[p.band].stack;
        memcpy( a.stack, in, sizeof in );
        for ( Stack & k : in )
            k = { NONE, 0 };
        for ( uint32_t k = 0; k < _gifts; ++k )
            if ( _gift[k].of == ( OF_BAND | p.band ) )
                _gift[k].of = static_cast<uint16_t>( i );
        a.at = to;
        a.owner = t.owner;
        a.boat = s.kind;
        a.facing = 3;
        a.there = true;
        a.left = s.what[1] != NONE ? s.what[1] : mostOf( a, sea );
        a.figure = static_cast<int16_t>( figure( a ) );
        s.what[1] = NONE;
        t.owner = NOBODY;
        _ways.hold( to, heldBy( a ) );
        _ways.guard( to.level );
        stand( i );
        if ( a.owner == me )
            choose( i );
        flags();
        _fog.begin();
        watch();
        ++changes;
        return true;
    }

    /* ---- a thing gets another picture, one that its map knows ---- */
    void World::looks( Thing & t, const uint16_t model )
    {
        if ( model == NONE )
            return;
        const Head * const h = _view->headOf( t );
        const Thing was = t;
        notes( t, 3 );
        _view->wears( t, model );
        if ( h )
            _ways.renew( was, *h, *_view );
        if ( const Head * const is = _view->headOf( t ) )
            _ways.renew( t, *is, *_view );
        ++owns;
    }

    bool World::passSites( Ark & a )
    {
        a.one( _sites->buried );
        a.one( _sites->laid );
        return a.grown( tag( "HOAR" ), _sites->hoard, _sites->hoards, 60000 );
    }
}
