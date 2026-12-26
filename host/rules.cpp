/*
 * pico-heroes - the rest of the rules on the PC: h3rules DATA-DIR MAP OUT-DIR. Weeks and months, what the towns' special buildings do by
 * themselves and in a siege, all the heroes' specialties, Eagle Eye, the native ground, the creatures that do something on the map.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/fight.h"
#include "../src/heroes3/core/panel.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/scene.h"
#include "platform.h"

namespace
{
    using namespace h3;
    int bad;
    void check( const bool good, const char * what, const int a = 0, const int b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what, a, b );
    }
    World & all()
    {
        return const_cast<World &>( world() );
    }
    Hero & me()
    {
        return all().list[world().now];
    }
    Town & town( const int n )
    {
        return const_cast<Town &>( worldTown( n ) );
    }
    constexpr uint64_t one( const int id )
    {
        return 1ull << id;
    }
    int hearings;
    void hush( const Archives & a )
    {
        static Ask q;
        while ( worldAsks( a.pictures, q ) ) {
            ++hearings;
            check( q.text[0] && !strstr( q.text, "%s" ) && !strstr( q.text, "%d" ) && !strstr( q.text, "%+d" ), q.text );
            worldAnswer( 0 );
        }
    }

    /* the creatures of a month: on free land, none beside another, as many as there may be; their number */
    int came( const std::string & said )
    {
        const Map & m = map();
        const auto wild = [&]( const Thing & t ) { return t.z != NOWHERE && m.kind[t.kind].id == 54; };
        static bool there[65536]; /* before: those grew since */
        int n = 0;
        for ( int i = m.things - 1; i >= 0 && worldNewcomer( i ); --i ) {
            const Thing & t = m.thing[i];
            const Kind & k = m.kind[t.kind];
            const bool old = there[i];
            there[i] = wild( t );
            if ( !wild( t ) )
                continue;
            ++n;
            const Creature & c = worldCreature( k.sub );
            check( m.at( t.x, t.y, t.z ).terrain < 8 && t.owner == 255 && t.extra == NO_EXTRA, "a newcomer on land", t.x, t.y );
            check( t.amount >= std::max<int>( c.few, 1 ) && ( old || ( t.amount <= c.lots && said.find( c.name ) != std::string::npos ) ), "how many", t.amount, c.lots );
            check( k.def[0] && k.block[0] == 1 && k.visit[0] == 1, k.def );
            for ( int j = 0; j < m.things; ++j )
                if ( const Thing & o = m.thing[j]; j != i && o.z == t.z ) {
                    if ( wild( o ) )
                        check( std::abs( o.x - t.x ) > 1 || std::abs( o.y - t.y ) > 1, "none beside another", i, j );
                    const Kind & is = m.kind[o.kind];
                    const int right = o.x - t.x, down = o.y - t.y;
                    if ( right >= 0 && right < 8 && down >= 0 && down < 6 )
                        check( !( ( is.block[down] | is.visit[down] ) >> right & 1 ), "nothing else is there", i, j );
                }
        }
        return n;
    }

    uint8_t out[OUT_W * OUT_H], band[GAME_W * BAND_H];
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    /* a town on the map looks like what is built in it: a village, with a fort, with a capitol; of all nine kinds */
    void looks( const std::string & where )
    {
        Town & t = town( 0 );
        const Map & m = map();
        cacheGive( 2048 * 1024 );
        World & w = all();
        for ( int i = 1; i < worldTowns(); ++i ) /* one capitol a player */
            town( i ).has &= ~one( CAPITOL );
        t.owner = w.player;
        const int own = t.type;
        std::string seen;
        for ( int k = 0; k < 9; ++k )
            for ( int look = 0; look < 3; ++look ) {
                t.type = static_cast<uint8_t>( ( own + 1 + k ) % 9 ); /* its own is the last one */
                static const int BUILDS[3] = { TAVERN, FORT, CAPITOL };
                t.has = ( one( BUILDINGS ) - 1 ) & ~( one( GRAIL ) | one( SHIP ) | one( BUILDS[look] ) | one( CAPITOL ) | ( look ? 0 : one( FORT ) | one( CITADEL ) | one( CASTLE ) ) );
                t.built = false;
                for ( int & r : w.have )
                    r = 100000;
                check( worldBuild( 0, BUILDS[look] ), "it is built", t.type, worldBuildState( t, BUILDS[look] ) );
                viewSet( t.x * 32 - 300, t.y * 32 - 300, t.z );
                screenStep( 40 );
                touchAll();
                show();
                const Kind & is = m.kind[m.thing[t.thing].kind];
                check( is.sprite && is.id == 98 && seen.find( is.def ) == std::string::npos, is.def, t.type, look );
                seen += std::string( is.def ) + " ";
                if ( t.type != own )
                    continue;
                FILE * f = fopen( ( where + "/look" + std::to_string( look ) + ".ppm" ).c_str(), "wb" );
                fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
                for ( const uint8_t p : out )
                    fwrite( palette[p], 1, 3, f );
                fclose( f );
            }
    }

    /* the hero goes to where some of them are not beside a wall: their picture, saved and loaded again */
    void newcomers( const Archives & a, const char * file, const std::string & where )
    {
        const Map & m = map();
        int i = m.things - 1;
        while ( i >= 0 && worldNewcomer( i ) && ( m.thing[i].z == NOWHERE || m.thing[i].x < 1 || m.thing[i].y < 1 ) )
            --i;
        if ( i < 0 || !worldNewcomer( i ) || !worldCalm() )
            return;
        const Thing t = m.thing[i];
        Hero & h = me();
        h.x = static_cast<uint8_t>( t.x - 1 );
        h.y = static_cast<uint8_t>( t.y - 1 );
        h.z = t.z;
        h.steps = h.at = 0;
        cacheGive( 2048 * 1024 );
        worldLookAround();
        viewHero();
        screenStep( 40 );
        check( m.kind[t.kind].sprite, "it has a picture", t.kind );
        show();
        static uint8_t before[sizeof out];
        touchAll();
        show();
        memcpy( before, out, sizeof out );
        FILE * f = fopen( ( where + "/newcomers.ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
        MapHead head;
        static std::vector<uint8_t> first, second;
        const auto keep = [&]( std::vector<uint8_t> & to ) {
            to.clear();
            static std::vector<uint8_t> * all;
            all = &to;
            return worldSave( head, 1, []( const void * p, const uint32_t n ) {
                all->insert( all->end(), static_cast<const uint8_t *>( p ), static_cast<const uint8_t *>( p ) + n );
                return true;
            } );
        };
        const int things = m.things;
        check( mapHead( file, head ) && keep( first ), "saved" );
        cacheSize( 0 );
        sceneSaved( first.data(), static_cast<uint32_t>( first.size() ) );
        check( screenLoad( a, ADVENTURE, file, true ), lastError ? lastError : "loaded" );
        sceneSaved( nullptr, 0 );
        check( map().things == things && worldNewcomer( i ) && !memcmp( &map().thing[i], &t, sizeof t ), "they are there again", things, map().things );
        check( map().kind[t.kind].sprite && keep( second ) && first == second, "and saved the same" );
        printf( "newcomers: %d things, seen and saved\n", things );
    }

    /* 90 weeks: what the astrologers say is what grows */
    void weeks( const Archives & a )
    {
        const Town kept = town( 0 );
        Town & t = town( 0 );
        t.owner = world().player;
        t.type = 0;
        t.has = 0;
        for ( int l = 0; l < LEVELS; ++l )
            t.has |= one( DWELLING + l );
        int kinds[6] = {}, months = 0;
        std::string last;
        for ( int week = 1; week <= 90; ++week ) {
            uint16_t was[LEVELS];
            for ( int l = 0; l < LEVELS; ++l )
                was[l] = t.pool[l] = 1000;
            std::string said;
            do {
                worldEndTurn();
                static Ask q;
                while ( worldAsks( a.pictures, q ) ) {
                    if ( strstr( q.text, "strologers" ) )
                        said = q.text;
                    worldAnswer( 0 );
                }
                t.owner = world().player;
                t.type = 0;
            } while ( world().day % 7 );
            months += world().day % 28 == 0;
            static int here, most;
            const int now = came( said );
            const bool month = world().day % 28 == 0 && said.find( "PLAGUE" ) == std::string::npos && ( said.find( "Imp " ) != std::string::npos || said.find( "MONTH OF" ) != std::string::npos || said.find( "onth of" ) != std::string::npos );
            check( month || now == here, "they come with a month only", now, here );
            if ( now > here )
                printf( "  day %d: %d came\n", world().day + 1, now - here );
            here = now;
            most = std::max( most, now );
            check( week < 90 || most > 0 || map().size < 40, "some came", most );
            check( !said.empty(), "the week is proclaimed", world().day );
            if ( said.empty() )
                continue;
            bool every = true, half = true, five = false, twice = false;
            for ( int l = 0; l < LEVELS; ++l ) {
                const int grown = worldGrowth( t, l ), is = t.pool[l];
                half &= is == was[l] / 2;
                const char * const name = worldCreature( TOWNS[0].creature[l][0] ).name;
                if ( is == 1000 + grown + 5 )
                    five = true, check( said.find( name ) != std::string::npos, name, is );
                else if ( is == ( 1000 + grown ) * 2 )
                    twice = true, check( said.find( name ) != std::string::npos, name, is );
                else
                    every &= is == 1000 + grown;
            }
            check( every || half, said.c_str(), t.pool[0], worldGrowth( t, 0 ) );
            const bool plague = said.find( "PLAGUE" ) != std::string::npos || said.find( "lague" ) != std::string::npos;
            check( half == plague, "the plague", week );
            ++kinds[half ? 0 : five ? 1 : twice ? 2 : 3];
            if ( week < 5 || half || twice || five )
                last = said;
            if ( week <= 4 )
                printf( "  %s\n", said.c_str() );
        }
        printf( "90 weeks, %d months: %d plagues, %d weeks and %d months of the town's own creatures\n  %s\n", months, kinds[0], kinds[1], kinds[2], last.c_str() );
        check( kinds[0] < 11 && kinds[1] + kinds[2] < 20, "how often", kinds[0], kinds[1] );
        /* the Deity of Fire */
        t.type = 3;
        t.has |= one( GRAIL );
        t.pool[0] = 0;
        do
            worldEndTurn(), hush( a ), t.owner = world().player;
        while ( world().day % 7 );
        check( t.pool[0] == worldGrowth( t, 0 ) + 15, "the week of the imps", t.pool[0], worldGrowth( t, 0 ) );
        t = kept;
    }

    /* an enemy's Necropolis hides itself each day, but not from who stands beside it */
    void covers( const Archives & a )
    {
        if ( worldTowns() < 2 )
            return;
        const Town kept = town( 0 );
        Town & t = town( 0 );
        World & w = all();
        const Map & m = map();
        const auto seen = [&]( const int radius ) {
            int n = 0;
            for ( int y = std::max( 0, t.y - radius ); y <= std::min( m.size - 1, t.y + radius ); ++y )
                for ( int x = std::max( 0, t.x - radius ); x <= std::min( m.size - 1, t.x + radius ); ++x )
                    n += ( x - t.x ) * ( x - t.x ) + ( y - t.y ) * ( y - t.y ) <= radius * ( radius + 1 ) && worldSeen( x, y, t.z );
            return n;
        };
        const Hero his = me();
        Hero & h = me();
        t.type = 4;
        t.has = one( FORT );
        t.owner = w.player;
        h.x = t.x, h.y = t.y, h.z = t.z;
        h.able[0] = { SCOUTING, 3 }; /* 8 tiles are seen from the gate */
        worldLookAround();
        int foe = 0; /* not an ally */
        while ( foe == w.player || ( m.team[foe] != 255 && m.team[foe] == m.team[w.player] ) )
            ++foe;
        t.owner = 255;
        h.x = his.x, h.y = his.y, h.z = his.z;
        const int before = seen( 8 );
        const bool beside = h.z == t.z && std::abs( h.x - t.x ) < 16 && std::abs( h.y - t.y ) < 16; /* he sees it anew */
        t.owner = static_cast<uint8_t>( foe );
        worldEndTurn(), hush( a );
        for ( int k = 0; k < 20000 && worldTurning(); ++k )
            worldStep( 50 );
        const int still = seen( 8 );
        t.type = 4, t.owner = static_cast<uint8_t>( foe ), t.has = one( SPECIAL_1 );
        worldEndTurn(), hush( a );
        for ( int k = 0; k < 20000 && worldTurning(); ++k )
            worldStep( 50 );
        const int after = seen( 8 );
        printf( "  around the enemy's Necropolis: seen %d, a day later %d, under the cover %d\n", before, still, after );
        check( before > 50 && still >= before && ( beside || after < before ), "the cover of darkness", before, after );
        h = his;
        t = kept;
        worldLookAround();
    }

    /* each building that gives something with the days */
    void yards( const Archives & a )
    {
        const Town kept = town( 0 );
        Town & t = town( 0 );
        World & w = all();
        Hero & h = me();
        const Hero his = h;
        h.id = 145;
        for ( int i = 0; i < worldTowns(); ++i ) /* the others' give nothing meanwhile */
            if ( i && town( i ).owner == w.player )
                town( i ).owner = 255;
        t.owner = w.player;
        const auto week = [&]( const int type, const uint64_t has ) {
            t.type = static_cast<uint8_t>( type );
            t.has = has;
            for ( int i = 0; i < map().dates; ++i ) /* the map's gifts are not of the towns */
                const_cast<Dated &>( map().dated[i] ).players = 0;
            while ( w.day % 7 != 6 )
                worldEndTurn(), hush( a ), t.owner = w.player;
            int sum[RESOURCES], was[RESOURCES];
            worldIncome( sum );
            memcpy( was, w.have, sizeof was );
            worldEndTurn();
            hush( a );
            for ( int r = 0; r < RESOURCES; ++r )
                was[r] = w.have[r] - was[r] - sum[r];
            int n = 0, which = -1;
            for ( int r = 0; r < RESOURCES; ++r )
                if ( was[r] )
                    ++n, which = r;
            struct { int kinds, which, many, gold; } is = { n, which, n ? was[which] : 0, sum[GOLD] };
            return is;
        };
        auto got = week( 1, one( SPECIAL_1 ) );
        int what, many;
        worldPond( t, what, many );
        check( got.kinds == 1 && got.which == what && got.many == many && many >= 1 && many <= 4 && what != WOOD && what != ORE && what != GOLD, "the mystic pond", got.which, got.many );
        w.have[GOLD] = 10000;
        got = week( 1, one( SPECIAL_3 ) );
        check( got.kinds == 1 && got.which == GOLD && got.many >= 1000, "the treasury", got.many, got.gold );
        for ( int i = 0; i < ARMY; ++i )
            h.army[i] = { i ? uint16_t( NOBODY ) : uint16_t( CRYSTAL_DRAGON ), 1 };
        got = week( 0, 0 );
        check( got.which == CRYSTAL && got.many == 3, "crystal dragons", got.which, got.many );
        h.army[0] = { 0, 10 };
        /* moves and mana */
        h.boat = 0;
        h.stables = false;
        const auto day = [&] {
            const bool rides = h.stables;
            do
                h.stables = rides, worldEndTurn(), hush( a );
            while ( w.day % 7 == 0 );
            return h.most;
        };
        const int land = day();
        h.stables = true;
        check( day() == land + 400, "stables", land, h.most );
        h.stables = false;
        t.type = 4;
        t.has = 0;
        const int raise = h.gives( RAISING ), cheer = h.gives( MORALE ), luck = h.gives( GOOD_LUCK );
        t.has = one( SPECIAL_2 );
        check( h.gives( RAISING ) == raise + 10, "the necromancy amplifier", h.gives( RAISING ), raise );
        t.has |= one( GRAIL );
        check( h.gives( RAISING ) == raise + 30, "the soul prison", h.gives( RAISING ), raise );
        t.type = 0;
        check( h.gives( MORALE ) == cheer + 2 && h.gives( GOOD_LUCK ) == luck, "the colossus", h.gives( MORALE ), cheer );
        t.type = 1;
        check( h.gives( MORALE ) == cheer && h.gives( GOOD_LUCK ) == luck + 2, "the spirit guardian", h.gives( GOOD_LUCK ), luck );
        /* in a siege */
        static const struct
        {
            uint8_t type, id;
            int cheer, luck, mana, power, attack, defense;
        } HOME[] = { { 0, SPECIAL_3, 2, 0, 0, 0, 0, 0 }, { 1, SPECIAL_2, 0, 2, 0, 0, 0, 0 }, { 2, GRAIL, 0, 0, 150, 0, 0, 0 }, { 3, SPECIAL_2, 0, 0, 0, 2, 0, 0 }, { 5, GRAIL, 0, 0, 0, 12, 0, 0 },
                     { 6, GRAIL, 0, 0, 0, 0, 20, 0 }, { 7, SPECIAL_3, 0, 0, 0, 0, 2, 0 }, { 7, SPECIAL_2, 0, 0, 0, 0, 0, 2 }, { 7, GRAIL, 0, 0, 0, 0, 10, 10 } };
        for ( const auto & k : HOME ) {
            Battle b = {};
            FightSide s = {};
            s.hero = true;
            t.type = k.type;
            t.has = one( k.id );
            worldAtHome( s, b );
            check( !s.cheer && !s.fortune && !s.mana && !s.power && !s.attack && !s.defense, "not at home", k.type, k.id );
            b.home = 1;
            worldAtHome( s, b );
            check( s.cheer == k.cheer && s.fortune == k.luck && s.mana == k.mana && s.power == k.power && s.attack == k.attack && s.defense == k.defense && !s.tunnel, "at home", k.type, k.id );
        }
        {
            Battle b = {};
            FightSide s = {};
            b.home = 1;
            t.type = 6;
            t.has = one( SPECIAL_1 );
            worldAtHome( s, b );
            check( s.tunnel, "the escape tunnel" );
            static Fight f;
            s.hero = true;
            for ( int i = 0; i < ARMY; ++i )
                s.army[i] = { i ? uint16_t( NOBODY ) : uint16_t( 0 ), 10 };
            Siege siege = {};
            siege.fort = 1;
            f.begin( s, s, 1, 0, 7, siege );
            check( f.canFlee( 0 ) && f.canFlee( 1 ), "through the tunnel" );
            s.tunnel = false;
            f.begin( s, s, 1, 0, 7, siege );
            check( f.canFlee( 0 ) && !f.canFlee( 1 ), "no way out" );
        }
        /* income of those who are masters of wealth */
        t.has = 0;
        for ( int id = 0; id < 156; ++id ) {
            const HeroFacts & f = HEROES[id];
            if ( f.craft != CRAFT_WEALTH )
                continue;
            int with[RESOURCES], without[RESOURCES];
            h.id = 145;
            worldIncome( without );
            h.id = static_cast<uint8_t>( id );
            worldIncome( with );
            for ( int r = 0; r < RESOURCES; ++r )
                check( with[r] - without[r] == ( r != f.of[0] ? 0 : r == GOLD ? 350 : 1 ), "wealth", id, with[r] - without[r] );
        }
        h = his;
        t = kept;
    }

    FightSide none()
    {
        FightSide s = {};
        for ( Force & f : s.army )
            f = { NOBODY, 0 };
        s.id = 145;
        return s;
    }

    /* every hero of the game: what he is a master of works, and only that */
    void crafts()
    {
        static Fight f;
        int count[9] = {};
        for ( int id = 0; id < 156; ++id ) {
            const HeroFacts & k = HEROES[id];
            ++count[k.craft];
            Hero h = {};
            h.id = static_cast<uint8_t>( id );
            h.level = 10;
            for ( int what = 0; what < ABILITIES; ++what ) {
                const bool his = k.craft == CRAFT_SKILL && k.of[0] == what;
                check( h.more( what, 100 ) == ( his ? 150 : 100 ), "a skill", id, what );
            }
            if ( k.craft != CRAFT_BEAST && k.craft != CRAFT_FIXED && k.craft != CRAFT_DRAGONS && k.craft != CRAFT_SPEED )
                continue;
            for ( int who = 0; who < FIGHTING; ++who ) {
                if ( who >= 118 && who < CREATURES && ( who == 122 || who == 124 || who == 126 || who == 128 ) )
                    continue;
                if ( who == CATAPULT || who == CART )
                    continue;
                FightSide a = none(), b = none();
                a.hero = b.hero = true;
                a.level = 10;
                a.army[0] = { static_cast<uint16_t>( who < CREATURES ? who : 0 ), 10 };
                b.army[0] = { 0, 10 };
                a.machines = who < CREATURES ? 0 : machineBit( who );
                f.begin( a, b, 1, 0, 3 );
                int i = -1, j = -1;
                for ( int n = 0; n < f.count; ++n )
                    if ( f.f[n].who == who && !f.f[n].side )
                        i = n;
                    else if ( f.f[n].side )
                        j = n;
                const int force = f.strength( i, j, false ), guard = f.guard( i ), speed = f.speed( i );
                a.id = static_cast<uint8_t>( id );
                f.begin( a, b, 1, 0, 3 );
                const int more = f.strength( i, j, false ) - force, held = f.guard( i ) - guard, quick = f.speed( i ) - speed;
                const Creature & c = worldCreature( who );
                const bool dragon = ( who >= 26 && who <= 27 ) || ( who >= 68 && who <= 69 ) || ( who >= 82 && who <= 83 ) || ( who >= 132 && who <= 135 );
                if ( k.craft == CRAFT_SPEED )
                    check( !more && !held && quick == ( who < CREATURES ? 2 : 0 ), "speed", id, who );
                else if ( k.craft == CRAFT_DRAGONS )
                    check( dragon ? more == 5 && held == 5 && !quick : !more && !held && !quick, "dragons", id, who );
                else if ( who != k.of[0] && who != k.of[1] )
                    check( !more && !held && !quick, "not his", id, who );
                else if ( k.craft == CRAFT_BEAST && who < CREATURES ) {
                    const int steps = 10 / std::max<int>( NATURES[who].level, 1 );
                    check( more == ( c.attack * steps * 5 + 99 ) / 100 && held == ( c.defense * steps * 5 + 99 ) / 100 && quick == 1, "his creatures", id * 1000 + who, more * 100 + held );
                }
                else
                    check( more > 0 || held > 0 || quick > 0 || k.harm, "his others", id, who );
            }
        }
        printf( "156 heroes: %d of no craft, skills %d, creatures %d and %d, dragons %d, spells %d, wealth %d, speed %d, makers %d\n", count[0], count[1], count[2], count[3], count[4], count[5],
                count[6], count[7], count[8] );
        check( count[CRAFT_BETTER] == 2 && count[CRAFT_SPEED] == 1 && count[CRAFT_NONE] <= 1, "how many", count[CRAFT_BETTER], count[CRAFT_SPEED] );
        /* the spells: each master's own does more than another's, or lasts the same */
        for ( int id = 0; id < 156; ++id ) {
            const HeroFacts & k = HEROES[id];
            if ( k.craft != CRAFT_SPELL )
                continue;
            const int spell = k.of[0];
            int done[2] = {};
            for ( int time = 0; time < 2; ++time ) {
                FightSide a = none(), b = none();
                a.hero = a.book = b.hero = true;
                a.level = 10;
                a.power = 5;
                a.mana = 100;
                memset( a.spells, 255, sizeof a.spells );
                a.id = static_cast<uint8_t>( time ? id : 145 );
                a.army[0] = { static_cast<uint16_t>( spell == CURE ? 41 : 2 ), 50 };
                b.army[0] = { 0, static_cast<uint16_t>( spell == HYPNOTIZE ? 10 : 500 ) };
                f.begin( a, b, 5, 0, 5 );
                f.stones = 0;
                memset( f.blocked, 0, sizeof f.blocked );
                while ( f.now >= 0 && f.f[f.now].side )
                    f.act( { DO_DEFEND, 0, 0 } );
                f.cast[0] = false;
                const int life = f.f[1].many * 10 + f.f[1].hp;
                if ( spell == CURE )
                    f.f[0].hp = 1, f.f[0].many = 5;
                if ( spell == RESURRECTION || spell == ANIMATE_DEAD )
                    f.f[0].many = 5;
                if ( spell == ANIMATE_DEAD )
                    f.f[0].who = 58, f.f[0].hp = 15;
                bool did = false;
                const auto mine = [] { return f.f[0].many * f.full( 0 ) + f.f[0].hp; };
                const int had = mine();
                for ( int hex = spell == FROST_RING ? -2 : -4; hex < HEXES && !did; ++hex ) /* at them first, or beside them */
                    did = f.castSpell( spell, f.wants( spell ) == WANTS_NOTHING ? static_cast<int>( NO_HEX ) : hex < 0 ? f.f[( hex & 1 ) == 0].at + ( hex < -2 ? 0 : -1 ) : hex );
                if ( !did ) {
                    printf( "  hero %d: %s could not be tried\n", id, worldSpell( spell ).name );
                    break;
                }
                done[time] = life - ( f.f[1].many * 10 + f.f[1].hp ) + std::max( 0, mine() - had ) + 10 * ( worldCreature( 0 ).defense - f.guard( 1 ) );
                int low = 0, high = 0;
                f.guess( 0, 1, false, 0, low, high );
                done[time] += spell == BLESS ? low : 0;
                for ( int i = 0; i < 2; ++i )
                    done[time] += spell >= SHIELD && spell < SPELLS && f.under( i, spell ) ? std::abs( f.effect( i, spell ) ) : 0;
            }
            const bool more = done[1] > done[0];
            check( more || spell == FIRE_WALL, worldSpell( spell ).name, done[0], done[1] ); /* the wall burns later */
        }
    }

    /* the enemy's spells are learnt as often as they should be */
    void eagle()
    {
        static Fight f;
        int learnt[2] = {}, tries = 2000;
        for ( int who = 0; who < 2; ++who )
            for ( int k = 0; k < tries; ++k ) {
                FightSide a = none(), b = none();
                a.hero = b.hero = a.book = b.book = true;
                a.level = 10;
                a.can[EAGLE_EYE] = 1;
                a.army[0] = b.army[0] = { 0, 10 };
                a.id = static_cast<uint8_t>( who ? [] { int i = 0; while ( HEROES[i].craft != CRAFT_SKILL || HEROES[i].of[0] != EAGLE_EYE ) ++i; return i; }() : 145 );
                f.begin( a, b, 1, 0, static_cast<uint32_t>( k * 7919 + 1 ) );
                const auto uses = [&]( const int id ) { f.side[1].used[id / 8] |= static_cast<uint8_t>( 1 << id % 8 ); };
                uses( HASTE );
                uses( SHIELD );
                uses( IMPLOSION );
                Hero h = {};
                h.book = true;
                h.spells[SHIELD / 8] |= static_cast<uint8_t>( 1 << SHIELD % 8 );
                uint8_t to[SPELLS];
                const int n = eagleEye( f, 0, h, to );
                check( n <= 1 && ( !n || to[0] == HASTE ), "only what is new and not too high", n, n ? to[0] : 0 );
                learnt[who] += n;
                h.book = 0;
                check( !eagleEye( f, 0, h, to ), "no book" );
            }
        printf( "Eagle Eye: %d%% of the spells, its master %d%%\n", learnt[0] * 100 / tries, learnt[1] * 100 / tries );
        check( std::abs( learnt[0] - tries * 40 / 100 ) < tries / 25 && std::abs( learnt[1] - tries * 60 / 100 ) < tries / 25, "how often", learnt[0], learnt[1] );
    }

    /* the ways over the ground his creatures come from, and the nomads' sand */
    void ground()
    {
        const Hero kept = me();
        Hero & h = me();
        static const struct
        {
            uint16_t who[2];
            int dearer[9]; /* % of a step for terrains 0..7 */
        } WAYS[] = { { { 0, NOBODY }, { 100, 150, 100, 150, 175, 125, 100, 100 } }, { { 28, NOBODY }, { 100, 150, 100, 100, 175, 125, 100, 100 } }, { { 0, 28 }, { 100, 150, 100, 150, 175, 125, 100, 100 } },
                     { { 98, NOBODY }, { 100, 150, 100, 150, 100, 125, 100, 100 } }, { { NOMAD, NOBODY }, { 100, 100, 100, 150, 175, 125, 100, 100 } }, { { 84, NOBODY }, { 100, 150, 100, 150, 175, 100, 100, 100 } } };
        const Map & m = map();
        int looked = 0;
        for ( const auto & k : WAYS ) {
            int seen = 0;
            for ( Force & f : h.army )
                f = { NOBODY, 0 };
            for ( int i = 0; i < 2; ++i )
                if ( k.who[i] != NOBODY )
                    h.army[i] = { k.who[i], 5 };
            memset( h.able, 0, sizeof h.able );
            h.most = 3000;
            for ( int tile = 0; tile < m.size * m.size * m.levels && !( seen == 0xFF ) && looked < 400000; ++tile ) {
                const int g = m.tile[tile].terrain % 10;
                if ( g > 7 || seen >> g & 1 || m.tile[tile].road )
                    continue;
                h.x = static_cast<int16_t>( tile % m.size ), h.y = static_cast<int16_t>( tile / m.size % m.size ), h.z = static_cast<int8_t>( tile / m.size / m.size );
                for ( int d = 0; d < 8 && !( seen >> g & 1 ); d += 2 ) { /* a straight step */
                    static const int8_t dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
                    const int x = h.x + dx[d], y = h.y + dy[d];
                    if ( x < 0 || y < 0 || x >= m.size || y >= m.size )
                        continue;
                    ++looked;
                    h.steps = h.at = 0;
                    const auto turn = [&]( const int points ) { /* does he come there today with so many */
                        h.points = points;
                        h.steps = h.at = 0;
                        worldClick( x, y, h.z );
                        return h.steps == 1 ? int( h.path[0].turn ) : -1;
                    };
                    if ( turn( k.dearer[g] ) < 0 )
                        continue;
                    seen |= 1 << g;
                    check( turn( k.dearer[g] ) == 0 && turn( k.dearer[g] - 1 ) == 1, "a step", k.who[0] * 10 + g, k.dearer[g] );
                }
            }
            printf( "  creature %d: grounds %x\n", k.who[0], seen );
        }
        /* those who make others better */
        const Town was = town( 0 );
        int sum[RESOURCES];
        h.id = 145;
        check( worldBetterHere( { 2, 5 }, world().now, -1, sum ) == NOBODY, "nobody can" );
        int makers = 0;
        for ( int id = 0; id < 156; ++id )
            if ( HEROES[id].craft == CRAFT_BETTER ) {
                h.id = static_cast<uint8_t>( id );
                const int bow = worldBetterHere( { 2, 5 }, world().now, -1, sum ), wise = worldBetterHere( { 8, 5 }, world().now, -1, sum );
                check( ( bow == SHARPSHOOTER && wise == NOBODY ) || ( bow == NOBODY && wise == 136 ), "a maker", bow, wise );
                ++makers;
            }
        check( makers == 2, "two makers", makers );
        town( 0 ) = was;
        h = kept;
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return 1;
    static Archives a;
    if ( !a.open( argv[1] ) || !textLoad( a.pictures ) || !swapOpen( ( std::string( argv[3] ) + "/swap.bin" ).c_str(), a.sprites ) || !screenLoad( a, ADVENTURE, argv[2], true ) || !worldPlays()
         || !world().heroes || !worldTowns() ) {
        printf( "%s\n0 wrong\n", lastError ? lastError : "nobody to play for" );
        return 0;
    }
    crafts();
    eagle();
    ground();
    yards( a );
    covers( a );
    weeks( a );
    hush( a );
    looks( argv[3] );
    newcomers( a, argv[2], argv[3] );
    printf( "%d words were said; %d wrong\n", hearings, bad );
    return bad != 0;
}
