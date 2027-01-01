/*
 * pico-heroes - see h4.h: where skills are taught: universities, schools, the library and the guild of the veterans, huts, altars, and a town's
 * seminary or university. What each of them teaches is drawn when the game begins, of what the map allows; the person sees it in a Lesson.
 *
 * The rules were learned from the reconstructed source of homm4-decomp; no code is taken from there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "skills.h"
#include "table.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    using namespace skill;
    namespace
    {
        constexpr int32_t FEE = 2000;
        const struct
        {
            const char * word;
            Class::Form form;
            bool magic;
            uint8_t skills;
        } SCHOOLS_[] = { { "magic_university", Class::UNIVERSITY, true, 4 }, { "war_college", Class::UNIVERSITY, false, 4 }, { "school_of_magic", Class::SCHOOL, true, 2 }, { "school_of_war", Class::SCHOOL, false, 2 },
                         { "library", Class::GUILD, true, 0 },               { "war_institute", Class::GUILD, false, 0 },    { "witchs_hut", Class::HUT, true, 1 },            { "beastmasters_hut", Class::HUT, false, 1 } };
        const char * const ALTAR_OF[FAMILIES] = { "tactician", "trainer", "scout", "noble", "priest", "scholar", "lich", "sorcerer", "druid" };

        constexpr uint64_t ALL = ( 1ull << SKILLS ) - 1;
        uint64_t setOf( const uint8_t ( &s )[5] )
        {
            uint64_t is = 0;
            for ( int i = 0; i < 5; ++i )
                is |= static_cast<uint64_t>( s[i] ) << i * 8;
            return is & ALL;
        }
        /* the skills of magic or the others, the families' own or those that belong to them */
        uint64_t usually( const bool magic, const bool first )
        {
            uint64_t is = 0;
            for ( int k = 0; k < SKILLS; ++k )
                if ( ( familyOf( k ) >= LIFE ) == magic && ( k < FAMILIES ) == first )
                    is |= 1ull << k;
            return is;
        }
        int schoolOf_( const uint32_t sort )
        {
            for ( int i = 0; i < static_cast<int>( sizeof SCHOOLS_ / sizeof *SCHOOLS_ ); ++i )
                if ( Store::hash( SCHOOLS_[i].word, static_cast<uint32_t>( strlen( SCHOOLS_[i].word ) ) ) == sort )
                    return i;
            return -1;
        }
    }

    /* ---- what they teach ---- */
    void World::draws( const Course * const from, const uint64_t only, const uint64_t usual, const int n, uint8_t ( &to )[4] )
    {
        uint64_t may_ = ( from ? setOf( from->may ) : usual ) & only, must = from ? setOf( from->must ) & only : 0, here = 0, used = 0;
        for ( int k = 0; k < SKILLS; ++k )
            here |= _map->mayLearn( k ) ? 1ull << k : 0;
        here &= only;
        for ( uint8_t & k : to )
            k = SKILLS;
        for ( int i = 0; i < n; ++i ) {
            uint64_t of = 0;
            for ( const uint64_t set : { must, may_ & here, may_, here, usual } )
                if ( ( of = set & ~used ) )
                    break;
            if ( !of )
                return;
            int at = static_cast<int>( chance( static_cast<uint32_t>( __builtin_popcountll( of ) ) ) ), k = 0;
            while ( !( of >> k & 1 ) || at-- )
                ++k;
            to[i] = static_cast<uint8_t>( k );
            used |= 1ull << k;
        }
    }
    void World::campus( Town & t, const Course * const from )
    {
        uint64_t may_ = 0;
        const int own[2][5] = { { LIFE, ORDER, TACTICS, TOUGHNESS, NATURE }, { LIFE, ORDER, SCOUTING, NOBILITY, DEATH } };
        for ( int k = FAMILIES; k < SKILLS && t.type < 2; ++k )
            for ( const int f : own[t.type] )
                may_ |= familyOf( k ) == f ? 1ull << k : 0;
        draws( from, may_, may_, may_ ? 4 : 0, t.course );
    }
    void World::campus( Place & p, State & s )
    {
        uint8_t of[4] = { SKILLS, SKILLS, SKILLS, SKILLS };
        if ( KIND[p.kind].is == IS_ALTAR ) {
            for ( int i = 0; i < FAMILIES; ++i )
                if ( Store::hash( ALTAR_OF[i], static_cast<uint32_t>( strlen( ALTAR_OF[i] ) ) ) == p.sort )
                    of[0] = static_cast<uint8_t>( i );
        }
        else if ( const int k = schoolOf_( p.sort ); k >= 0 )
            draws( _map->courseOf( p.thing ), ALL, usually( SCHOOLS_[k].magic, SCHOOLS_[k].form != Class::UNIVERSITY ), SCHOOLS_[k].skills, of );
        for ( int i = 0; i < 4; ++i )
            ( i < 3 ? s.what[i] : s.many ) = of[i] < SKILLS ? of[i] : NONE;
    }
    int World::courseAt( const State & s, const int i )
    {
        const uint16_t k = i < 3 ? s.what[i] : s.many;
        return k < SKILLS ? k : -1;
    }

    bool World::classOf( const int place, const int town, Class & c ) const
    {
        c = {};
        c.place = static_cast<int16_t>( place );
        c.town = static_cast<int16_t>( town );
        const auto adds = [&]( const Stack ( &s )[STACKS] ) {
            for ( const Stack & k : s )
                if ( k.what != NONE && k.what & HERO && !_deeds[k.what & ~HERO].dead )
                    c.pupil[c.pupils++] = k.what & static_cast<uint16_t>( ~HERO );
        };
        if ( town >= 0 ) {
            const Town & t = _town[town];
            c.form = Class::UNIVERSITY;
            c.price = FEE;
            for ( const uint8_t k : t.course )
                if ( k < SKILLS )
                    c.skill[c.skills++] = k;
            if ( !guests( town ) )
                adds( t.stack );
            c.inside = c.pupils;
            if ( const int army = gateOf( town ); army >= 0 && ( guests( town ) || _army[army].owner == where( t ).owner ) )
                adds( _army[army].stack );
            return c.skills > 0;
        }
        if ( place < 0 || chosen < 0 )
            return false;
        const Place & p = _map->place[place];
        if ( KIND[p.kind].is == IS_ALTAR )
            c.form = Class::ALTAR;
        else if ( const int k = KIND[p.kind].is == IS_SCHOOL ? schoolOf_( p.sort ) : -1; k >= 0 ) {
            c.form = SCHOOLS_[k].form;
            c.price = c.form == Class::HUT ? 0 : FEE;
        }
        else
            return false;
        for ( int i = 0; i < 4; ++i )
            if ( const int k = courseAt( _state[place], i ); k >= 0 )
                c.skill[c.skills++] = static_cast<uint8_t>( k );
        adds( _army[chosen].stack );
        return c.skills || c.form == Class::GUILD;
    }
    bool World::lessons( const int town, Class & c ) const
    {
        return classOf( town >= 0 ? -1 : _at, town, c );
    }
    void World::told( const Class & c, const char * const key, char * const to, const uint32_t room, const int skill ) const
    {
        World & w = const_cast<World &>( *this ); /* the table is read, and nothing else */
        Table t( *_store, "table.adventure object" );
        to[0] = 0;
        if ( c.place >= 0 ) {
            Table * const was = _table;
            w._table = &t;
            w._named = skill;
            w.words( _map->place[c.place], key, to, room );
            w._named = -1;
            w._table = was;
        }
        else /* a town says the words of the universities */
            while ( t.row() )
                if ( t.cell( 0 ).is( "school" ) && !t.cell( 1 ).n && t.cell( 3 ).is( key ) )
                    copy( to, room, t.cell( 4 ) );
    }

    /* ---- for one hero ---- */
    bool World::been( const int place, const int hero, const bool now )
    {
        const int was = _at;
        _at = place;
        const bool is = visited( hero, now );
        _at = was;
        return is;
    }
    namespace
    {
        struct Stage
        {
            uint8_t skill, to;
            bool operator==( const Stage & o ) const
            {
                return skill == o.skill && to == o.to;
            }
        };
        bool full( const uint8_t ( &has )[SKILLS], const int k )
        {
            return !has[familyOf( k )] && families( has ) >= MOST;
        }
        /* what it takes to know it so well: what is needed first, one step after another, but not what another course comes to by itself */
        void walk( const uint8_t ( &has )[SKILLS], Stage ( &c )[4], const int n, const int i, const int deep = 0 )
        {
            for ( int turn = 0; turn < 12 && deep < 4; ++turn ) {
                uint8_t need = SKILLS, well = 0;
                if ( has[c[i].skill] >= c[i].to || full( has, c[i].skill ) || !lacks( has, c[i].skill, c[i].to, need, well ) )
                    return;
                const Stage to{ need, well };
                for ( int j = 0; j < n; ++j )
                    if ( j != i && c[j] == to ) {
                        walk( has, c, n, j, deep + 1 );
                        if ( c[j] == to )
                            return;
                    }
                c[i] = to;
            }
        }
    }
    Lesson_ World::lesson( const Class & c, const int hero, const int i ) const
    {
        const uint8_t( &has )[SKILLS] = _map->hero[hero].skill;
        Lesson_ is = { Lesson_::YES, i < c.skills ? c.skill[i] : uint8_t( SKILLS ), 1, 0, 0, false };
        const bool was = c.place >= 0 && const_cast<World *>( this )->been( c.place, hero, false );
        if ( c.form == Class::UNIVERSITY ) {
            const uint16_t place = static_cast<uint16_t>( c.town >= 0 ? Diploma::OF_TOWN | c.town : c.place );
            Stage s[4] = {};
            const Diploma * mine = nullptr;
            for ( int k = 0; k < c.skills; ++k ) {
                s[k] = { c.skill[k], 1 };
                for ( uint32_t d = 0; d < _diplomas; ++d )
                    if ( const Diploma & a = _diploma[d]; a.place == place && a.hero == hero && a.course == k ) {
                        s[k] = { a.skill, a.to };
                        mine = k == i ? &a : mine;
                    }
            }
            for ( int k = 0; k < c.skills; ++k )
                ::h4::walk( has, s, c.skills, k );
            is.skill = s[i].skill;
            is.to = s[i].to;
            is.other = is.skill != c.skill[i] || is.to != 1;
            is.fit = has[is.skill] >= is.to ? ( mine && mine->skill == is.skill && mine->to == is.to ? Lesson_::LEARNT : Lesson_::KNOWS ) : full( has, is.skill ) ? Lesson_::FULL : lacks( has, is.skill, is.to, is.needs, is.well ) ? Lesson_::UNREADY : Lesson_::YES;
            return is;
        }
        if ( c.form == Class::SCHOOL || c.form == Class::HUT )
            is.fit = was && c.form == Class::SCHOOL ? Lesson_::LEARNT : has[is.skill] ? Lesson_::KNOWS : full( has, is.skill ) ? Lesson_::FULL : Lesson_::YES;
        else if ( c.form == Class::ALTAR ) {
            is.fit = full( has, is.skill ) ? Lesson_::FULL : Lesson_::KNOWS;
            for ( int k = 0; k < SKILLS && is.fit == Lesson_::KNOWS; ++k )
                if ( familyOf( k ) == is.skill && skill::ripe( has, k ) )
                    is.fit = Lesson_::YES;
        }
        else {
            const Course * const from = _map->courseOf( _map->place[c.place].thing );
            const bool magic = SCHOOLS_[std::max( schoolOf_( _map->place[c.place].sort ), 0 )].magic;
            const uint64_t may_ = from ? setOf( from->may ) | setOf( from->must ) : usually( magic, true ) | usually( magic, false );
            is.fit = was ? Lesson_::LEARNT : Lesson_::KNOWS;
            for ( int k = 0; k < SKILLS && is.fit == Lesson_::KNOWS; ++k )
                if ( has[k] && may_ >> k & 1 && skill::ripe( has, k ) )
                    is.fit = Lesson_::YES;
        }
        return is;
    }

    int World::teach( const Class & c, const int hero, const int i )
    {
        const Lesson_ is = lesson( c, hero, i );
        const int player = c.town >= 0 ? where( _town[c.town] ).owner : me;
        if ( is.fit != Lesson_::YES || player >= PLAYERS || funds[player][GOLD] < c.price )
            return -1;
        const uint8_t( &has )[SKILLS] = _map->hero[hero].skill;
        int k = is.skill;
        const auto draw = [&]( const uint64_t set, const bool anew ) { /* one of those it is ready for */
            int n = 0, one = -1;
            for ( int j = 0; j < SKILLS; ++j )
                if ( set >> j & 1 && ( anew || has[j] ) && skill::ripe( has, j ) && !chance( static_cast<uint32_t>( ++n ) ) )
                    one = j;
            return one;
        };
        if ( c.form == Class::GUILD ) {
            const Course * const from = _map->courseOf( _map->place[c.place].thing );
            const bool magic = SCHOOLS_[std::max( schoolOf_( _map->place[c.place].sort ), 0 )].magic;
            k = draw( from ? setOf( from->must ) : 0, false );
            if ( k < 0 )
                k = draw( from ? setOf( from->may ) : usually( magic, true ) | usually( magic, false ), false );
        }
        else if ( c.form == Class::ALTAR && has[k] ) {
            uint64_t all = 0, good = 0;
            for ( int j = 0; j < SKILLS; ++j )
                if ( familyOf( j ) == k )
                    all |= 1ull << j, good |= has[j] || _map->mayLearn( j ) ? 1ull << j : 0;
            const int one = draw( good, true );
            k = one >= 0 ? one : draw( all, true );
        }
        if ( k < 0 )
            return -1;
        gain( player, GOLD, -c.price );
        const int to = c.form == Class::UNIVERSITY ? is.to : has[k] + 1;
        while ( has[k] < to )
            learnSkill( hero, k, player == eye );
        if ( c.form == Class::UNIVERSITY ) {
            const Diploma d = { static_cast<uint16_t>( c.town >= 0 ? Diploma::OF_TOWN | c.town : c.place ), static_cast<uint16_t>( hero ), static_cast<uint8_t>( i ), is.skill, is.to, 0 };
            more( _diploma, _diplomas, d );
        }
        else if ( c.form == Class::ALTAR )
            take( _map->thing[_map->place[c.place].thing] );
        else if ( c.form != Class::HUT )
            been( c.place, hero, true );
        return k;
    }

    /* who chooses for himself: how many of them learn something; now: they do */
    int World::studies( const Class & c, const bool now )
    {
        int n = 0;
        int32_t purse = funds[me][GOLD];
        for ( int h = 0; h < c.pupils; ++h )
            for ( int turn = 0; turn < std::max<int>( c.skills, 1 ) && purse >= c.price; ++turn ) {
                int best = -1, is = 0;
                for ( int i = 0; i < std::max<int>( c.skills, 1 ); ++i )
                    if ( const Lesson_ l = lesson( c, c.pupil[h], i ); l.fit == Lesson_::YES && !l.other )
                        if ( const int worth = l.skill < SKILLS ? weightOf( c.pupil[h], l.skill ) : 1; worth > is )
                            best = i, is = worth;
                if ( best < 0 )
                    break;
                ++n;
                purse -= c.price;
                if ( now && teach( c, c.pupil[h], best ) < 0 )
                    break;
                if ( c.form == Class::ALTAR )
                    return n; /* only one of them */
                if ( !now || c.form != Class::UNIVERSITY )
                    break;
            }
        return n;
    }

    /* an army comes there: a Lesson, or why there is none */
    void World::enrols( const bool hasHero )
    {
        Class c;
        if ( !classOf( _at, -1, c ) )
            return;
        bool some = false, known = false;
        for ( int h = 0; h < c.pupils; ++h )
            for ( int i = 0; i < std::max<int>( c.skills, 1 ); ++i ) {
                const Lesson_::Fit fit = lesson( c, c.pupil[h], i ).fit;
                some = some || fit == Lesson_::YES;
                known = known || fit == Lesson_::KNOWS;
            }
        if ( _mute ) { /* the computer's: an altar is gone in any case */
            studies( c, true );
            if ( Thing & t = _map->thing[_map->place[_at].thing]; c.form == Class::ALTAR && t.kind < GONE )
                take( t );
            return;
        }
        if ( c.pupils && ( some || c.form == Class::UNIVERSITY ) ) {
            tells( "initial" );
            say->kind = Say::LEARNS;
            return;
        }
        const bool dead = hasHero && !c.pupils;
        static const char * const NOBODY_[] = { "help.empty", "empty", "need_hero", "no_heroes", "no_heroes" };
        if ( dead && c.form != Class::HUT && c.form != Class::ALTAR ) {
            tells( "empty" );
            phrase( "dead_heroes_ineligible.misc", say->text, sizeof say->text );
        }
        else
            tells( dead ? "dead_heroes" : !c.pupils ? NOBODY_[c.form] : c.form == Class::HUT ? known ? "already_known" : "cannot_learn" : c.form == Class::ALTAR ? "denied" : "empty" );
        if ( c.form == Class::HUT && c.pupils ) {
            char name[48];
            nameOfSkill( c.skill[0], name, sizeof name );
            icon( static_cast<Say::Set>( Say::SKILL + familyOf( c.skill[0] ) ), Store::hash( WORD[c.skill[0]], static_cast<uint32_t>( strlen( WORD[c.skill[0]] ) ) ), name );
        }
        if ( c.form == Class::ALTAR )
            say->kind = Say::ASKS;
    }
}
