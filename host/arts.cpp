/*
 * pico-heroes3 - artifacts on the PC: h3arts DATA-DIR MAP OUT-DIR. The table, wearing and taking off at random, the combined
 * ones, what they do on the map and in battles, those that lie on the map, the two screens.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../src/heroes3/core/ask.h"
#include "../src/heroes3/core/doll.h"
#include "../src/heroes3/core/fight.h"
#include "../src/heroes3/core/hero.h"
#include "../src/heroes3/core/meet.h"
#include "hear.h"
#include "hold.h"
#include "platform.h"
#include "wild.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], before[sizeof out], band[GAME_W * BAND_H];
    std::string where;
    int bad;
    uint32_t r = 1;
    int roll( const int m )
    {
        return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m;
    }
    void check( const bool good, const char * what, const int a = 0, const int b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what, a, b );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const char * name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void same( const char * what )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        for ( size_t i = 0; i < sizeof out; ++i )
            if ( out[i] != before[i] )
                return check( false, what, static_cast<int>( i % OUT_W ), static_cast<int>( i / OUT_W ) );
    }
    World & all()
    {
        return const_cast<World &>( world() );
    }
    void strip( Hero & h )
    {
        memset( h.worn, 0, sizeof h.worn );
        memset( h.pack, 0, sizeof h.pack );
        h.packed = 0;
    }

    /* the artifacts of a hero, a combined one as its parts */
    std::multiset<int> has( const Hero & h )
    {
        std::multiset<int> to;
        const auto add = [&]( const uint16_t a ) {
            const ArtSet * const s = artSet( artNumber( a ) );
            for ( int i = 0; s && i < s->parts; ++i )
                to.insert( s->part[i] );
            if ( !s && artNumber( a ) )
                to.insert( a );
        };
        for ( const uint16_t a : h.worn )
            add( a );
        for ( int i = 0; i < h.packed; ++i )
            add( h.pack[i] );
        return to;
    }
    void right( const Hero & h )
    {
        for ( int i = 0; i < WORN; ++i ) {
            const uint16_t a = h.worn[i];
            if ( a & ART_LOCK )
                check( ( a & 31 ) < WORN && artSet( h.worn[a & 31] ), "a lock without its artifact", i, a );
            else if ( a )
                check( artPlaces( artNumber( a ) ) >> i & 1, "worn at a wrong place", a, i );
            if ( const ArtSet * const s = artSet( artNumber( a ) ) ) {
                int locks = 0;
                for ( const uint16_t b : h.worn )
                    locks += b == ( ART_LOCK | i );
                check( locks == s->parts - 1, "how many places it takes", a, locks );
            }
        }
        for ( int i = 0; i < PACK; ++i )
            check( ( i < h.packed ) == ( h.pack[i] != 0 ) && !( h.pack[i] & ART_LOCK ), "the pack", i, h.pack[i] );
    }

    void table()
    {
        std::map<char, int> grades;
        for ( int i = 7; i < ARTS; ++i ) {
            char name[40], about[600];
            worldArt( static_cast<uint16_t>( i ), name, sizeof name, about, sizeof about );
            check( name[0] && about[0], "no name or text", i );
            check( artPlaces( i ), "it is worn nowhere", i );
            ++grades[artClass( i )];
            check( strchr( "STNJR", artClass( i ) ), "its class", i, artClass( i ) );
        }
        for ( const auto & g : grades )
            printf( "%c %d  ", g.first, g.second );
        puts( "" );
        char name[40], about[600];
        worldArt( ART_SCROLL + FIREBALL, name, sizeof name, about, sizeof about );
        printf( "%s: %s\n", name, about );
    }

    void moves( Hero & a, Hero & b )
    {
        strip( a );
        strip( b );
        for ( int i = 0; i < 45; ++i )
            check( artGive( i & 1 ? a : b, static_cast<uint16_t>( roll( 5 ) ? 7 + roll( ARTS - 7 ) : ART_SCROLL + roll( SPELLS ) ) ), "no room", i );
        std::multiset<int> had = has( a ), more = has( b );
        had.insert( more.begin(), more.end() );
        int did = 0, joined = 0;
        for ( int n = 0; n < 20000; ++n ) {
            Hero &from = roll( 2 ) ? a : b, &to = roll( 2 ) ? a : b;
            const auto place = [&]( const Hero & h ) { return roll( 2 ) ? roll( WORN ) : PACK_PLACE + roll( h.packed + 1 ); };
            const int at = place( to );
            did += artMove( from, place( from ), to, at );
            if ( const int whole = artWhole( to, at ); whole && artJoin( to, whole ) )
                ++joined;
            if ( !roll( 50 ) )
                artSplit( to, place( to ) );
            right( a );
            right( b );
            if ( !( n % 100 ) ) {
                std::multiset<int> now = has( a );
                more = has( b );
                now.insert( more.begin(), more.end() );
                check( now == had, "some are lost, or new", static_cast<int>( now.size() ), static_cast<int>( had.size() ) );
            }
        }
        printf( "%d of 20000 moves done, %d joined\n", did, joined );
    }

    void whole( Hero & h )
    {
        for ( int id = 129; id < ARTS; ++id ) {
            const ArtSet * const s = artSet( id );
            strip( h );
            int sum = 0;
            for ( int i = 0; i < s->parts; ++i ) {
                check( artGive( h, s->part[i] ), "a part", id, i );
                sum += artGives( s->part[i], SKILL );
            }
            check( !h.packed, "all the parts can be worn at once", id, h.packed );
            int at = 0;
            while ( h.worn[at] != s->part[0] )
                ++at;
            check( artWhole( h, at ) == id, "the parts make it", id, artWhole( h, at ) );
            check( artJoin( h, id ), "it is assembled", id );
            check( h.gives( SKILL ) == artGives( id, SKILL ) && h.gives( SKILL ) >= sum, "the skills of it", id, h.gives( SKILL ) );
            right( h );
            for ( at = 0; at < WORN && h.worn[at] != id; )
                ++at;
            check( artSplit( h, at ) && !h.packed && h.gives( SKILL ) == sum, "it is taken apart", id );
            right( h );
        }
        strip( h );
    }

    FightSide wild( const int who, const int many )
    {
        FightSide s = {};
        for ( Force & f : s.army )
            f = { NOBODY, 0 };
        fightSplit( who, many, 1.2, s.army );
        return s;
    }

    /* what each does in a battle, against the same hero without it */
    void numbers( Hero & h )
    {
        const auto begin = [&]( const std::vector<int> & arts, const int mine, const int theirs ) {
            strip( h );
            for ( const int a : arts )
                check( artGive( h, static_cast<uint16_t>( a ) ), "it is worn", a );
            h.book = true;
            h.mana = 500;
            h.machines = 0; /* some heroes begin with one: it would be a stack of its own */
            FightSide s = fightSide( h );
            for ( Force & f : s.army )
                f = { NOBODY, 0 };
            s.army[0] = { static_cast<uint16_t>( mine ), 20 };
            static Fight f;
            f.begin( s, wild( theirs, 100 ), 2, false, 77 );
            return f;
        };
        memset( h.skill, 2, sizeof h.skill );
        memset( h.able, 0, sizeof h.able );
        memset( h.spells, 0, sizeof h.spells );
        h.able[0] = { ARCHERY, 1 };
        h.spells[FIREBALL / 8] |= 1 << FIREBALL % 8;
        h.spells[IMPLOSION / 8] |= 1 << IMPLOSION % 8;
        const Fight none = begin( {}, 18, 0 );
        check( begin( { 97, 99, 69 }, 18, 0 ).speed( 0 ) == none.speed( 0 ) + 4, "speed" );
        check( begin( { 94, 95, 96 }, 18, 0 ).full( 0 ) == none.full( 0 ) + 4, "life" );
        check( begin( { 131 }, 18, 0 ).full( 0 ) == none.full( 0 ) * 5 / 4 + 4, "the elixir of life", begin( { 131 }, 18, 0 ).full( 0 ), none.full( 0 ) );
        check( begin( { 49, 50, 51 }, 18, 0 ).spirits( 0 ) == std::min( 3, none.spirits( 0 ) + 3 ), "morale" );
        check( begin( { 49, 50, 84 }, 18, 0 ).spirits( 0 ) == 0, "no morale" );
        check( begin( { 82 }, 18, 0 ).spellDamage( FIREBALL, 1, 0, 1 ) == none.spellDamage( FIREBALL, 1, 0, 1 ), "the orb of water does nothing to fire" );
        check( begin( { 81 }, 18, 0 ).spellDamage( FIREBALL, 1, 0, 1 ) == none.spellDamage( FIREBALL, 1, 0, 1 ) * 3 / 2, "the orb of fire" );
        check( !none.cannot( IMPLOSION ), "implosion can be cast" );
        check( begin( { 83 }, 18, 0 ).cannot( IMPLOSION ) != 0, "the recanter's cloak" );
        check( begin( { 126 }, 18, 0 ).cannot( FIREBALL ) != 0, "the orb of inhibition" );
        check( !begin( { 125 }, 18, 0 ).canFlee() && none.canFlee(), "the shackles of war" );
        check( none.cannot( METEORS ) && !begin( { 89 }, 18, 0 ).cannot( METEORS ), "the tome of earth" );
        check( none.cannot( LIGHTNING ) && !begin( { ART_SCROLL + LIGHTNING }, 18, 0 ).cannot( LIGHTNING ), "a scroll" );
        check( !begin( { 135 }, 18, 0 ).cannot( TITANS_BOLT ) && begin( { 135 }, 18, 0 ).grade( 0, TITANS_BOLT ) == 3, "titan's thunder" );
        const Fight shots = begin( { 60, 61, 62 }, 18, 0 ), bow = begin( { 137 }, 18, 0 );
        int a, b, c, d;
        none.guess( 0, 1, true, 0, a, b );
        shots.guess( 0, 1, true, 0, c, d );
        check( d > b * 11 / 10 && d < b * 7 / 5, "arrows and bow", d, b );
        check( none.farAway( 0, 1 ) && !bow.farAway( 0, 1 ) && bow.fed( 0 ) && !none.fed( 0 ), "the sharpshooter's bow" );
        check( begin( { 127 }, 27, 0 ).guard( 0 ) == begin( {}, 27, 0 ).guard( 0 ) + 5 && begin( { 127 }, 18, 0 ).guard( 0 ) == none.guard( 0 ), "dragon blood" );
        const Fight blessed = begin( { 129 }, 18, 0 ), damned = begin( { 132 }, 18, 0 );
        check( blessed.under( 0, PRAYER ) && !blessed.under( 1, PRAYER ), "the alliance's prayer" );
        for ( const int id : { SLOW, CURSE, WEAKNESS, MISFORTUNE } )
            check( damned.under( 1, id ) && !damned.under( 0, id ), "the armor of the damned", id );
        Force mixed[ARMY] = { { 1, 9 }, { 15, 9 }, { 29, 9 }, { 85, 9 }, { NOBODY, 0 }, { NOBODY, 0 }, { NOBODY, 0 } };
        check( armyMorale( mixed ) == -2 && armyMorale( mixed, true ) == 1, "good company", armyMorale( mixed ), armyMorale( mixed, true ) );
        /* each, played to the end */
        for ( int id = 7; id < ARTS; ++id ) {
            int mine, theirs;
            do /* some of the numbers are nobody's */
                mine = roll( CREATURES ), theirs = roll( CREATURES );
            while ( !worldCreature( mine ).hp || !worldCreature( theirs ).hp );
            Fight f = begin( { id }, mine, theirs );
            int n = 0;
            for ( ; f.now >= 0 && n < 4000; ++n ) {
                f.tells = 0;
                if ( f.arranging )
                    f.act( { DO_START, 0, 0 } );
                else if ( !f.act( f.think() ) ) {
                    check( false, "an order is refused", id );
                    break;
                }
                for ( int i = 0; i < f.count; ++i )
                    check( f.f[i].hp <= f.full( i ), "more life than there is", id, f.f[i].hp );
            }
            check( f.winner >= 0, "the battle ends", id, mine * 1000 + theirs );
            if ( f.winner < 0 )
                printf( "round %d: %d x %u hp %d, speed %d; %d of %d\n", f.round, f.f[0].who, f.f[0].many, f.full( 0 ), f.speed( 0 ), f.f[1].who, f.f[1].many );
        }
    }

    void onMap( Hero & h )
    {
        const auto wear = [&]( const std::vector<int> & arts ) {
            strip( h );
            for ( const int a : arts )
                artGive( h, static_cast<uint16_t>( a ) );
        };
        int plain[RESOURCES], rich[RESOURCES];
        wear( {} );
        worldIncome( plain );
        wear( { 115, 109 } );
        worldIncome( rich );
        check( rich[GOLD] == plain[GOLD] + 1000 && rich[CRYSTAL] == plain[CRYSTAL] + 1, "what the endless ones bring", rich[GOLD], plain[GOLD] );
        memset( h.skill, 1, sizeof h.skill );
        h.skill[3] = 5;
        wear( { 21 } );
        check( h.value( 3 ) == 8 && worldManaMost( h ) >= 80, "knowledge and spell points", h.value( 3 ), worldManaMost( h ) );
        wear( { 30, 24 } );
        check( h.value( 2 ) == 9 && h.value( 3 ) == 13, "the titan's ones take away too", h.value( 2 ), h.value( 3 ) );
        h.skill[3] = 1;
        wear( { 30 } );
        check( h.value( 3 ) == 1, "not less than one", h.value( 3 ) );
        h.skill[3] = 9;
        h.mana = 0;
        wear( {} );
        worldEndTurn();
        const int slow = h.most, few = h.mana;
        h.mana = 0;
        wear( { 98, 70, 73, 75 } );
        worldEndTurn();
        check( h.most == slow + 900, "boots and gloves", h.most, slow );
        check( h.mana == few + 4 || h.mana == worldManaMost( h ), "charm and orb", h.mana, few );
        wear( { 138 } );
        h.mana = 0;
        worldEndTurn();
        check( h.mana == worldManaMost( h ), "the wizard's well", h.mana );
        for ( int i = 0; i < worldTowns(); ++i ) {
            Town & t = const_cast<Town &>( worldTown( i ) );
            if ( t.owner != world().player )
                continue;
            t.has |= 1ull << ( DWELLING + 1 );
            const uint8_t x = h.x, y = h.y, z = h.z;
            h.x = t.x, h.y = t.y, h.z = t.z;
            wear( {} );
            const int n = worldGrowth( t, 1 );
            wear( { 118 } );
            check( worldGrowth( t, 1 ) == n + 5, "the legs of legion", worldGrowth( t, 1 ), n );
            wear( { 133 } );
            check( worldGrowth( t, 1 ) > n + 7, "the statue of legion", worldGrowth( t, 1 ), n );
            h.x = x, h.y = y, h.z = z;
            break;
        }
        strip( h );
    }

    /* all that lie there are taken, those that are guarded are fought for */
    void lying( const Archives & a )
    {
        hearAll( a.pictures );
        Hero & h = all().list[0];
        const Hero kept = h;
        int taken = 0, scrolls = 0, fights = 0, talks = 0, resources = 0;
        for ( int i = 0; i < map().things; ++i ) {
            const Thing t = map().thing[i];
            const uint8_t id = map().kind[t.kind].id;
            if ( t.z == NOWHERE || ( id != 5 && id != 93 && id != 79 ) )
                continue;
            check( id != 5 || ( map().kind[t.kind].sub >= 7 && map().kind[t.kind].sub < ARTS ) || map().kind[t.kind].sub == 2, "what it is", map().kind[t.kind].sub );
            /* he is put beside it */
            strip( h );
            h.walking = false;
            h.steps = h.at = 0;
            bool went = false;
            for ( int d = 0; d < 9 && !went; ++d ) {
                const int x = t.x + d % 3 - 1, y = t.y + d / 3 - 1;
                if ( d == 4 || x < 0 || y < 0 || x >= map().size || y >= map().size )
                    continue;
                h.x = static_cast<uint8_t>( x ), h.y = static_cast<uint8_t>( y ), h.z = t.z;
                h.points = h.most = 3000;
                worldLookAround();
                worldClick( t.x, t.y, t.z );
                if ( h.steps != 1 )
                    continue;
                worldClick( t.x, t.y, t.z );
                for ( int n = 0; n < 50; ++n )
                    worldStep( 30 );
                went = true;
            }
            if ( !went )
                continue;
            static Ask q;
            bool fought = false;
            for ( int n = 0; n < 4; ++n ) {
                if ( worldAsks( a.pictures, q ) ) {
                    ++talks;
                    check( q.text[0], "what is said", i, q.options );
                    if ( talks < 4 || ( q.refusal && fights < 2 ) ) {
                        check( askOpen( a, q ), "the window" );
                        show();
                        save( ( q.refusal ? "guards" : "found" + std::to_string( talks ) ).c_str() );
                        askClose();
                    }
                    worldAnswer( 0 );
                }
                if ( const Battle * const b = worldBattle() ) {
                    int many = 0;
                    for ( const Force & f : b->army[1] )
                        many += f.who < CREATURES ? f.many : 0;
                    check( many > 0, "nobody guards it", i );
                    fought = true;
                    static Force none[ARMY], mine[ARMY];
                    for ( Force & f : none )
                        f = { NOBODY, 0 };
                    memcpy( mine, h.army, sizeof mine );
                    worldFought( BATTLE_WON, mine, none, 10 );
                }
            }
            fights += fought;
            if ( map().thing[i].z != NOWHERE )
                continue; /* a creature near it was fought */
            if ( id == 79 )
                ++resources;
            else {
                int n = h.packed;
                for ( const uint16_t w : h.worn )
                    n += artNumber( w ) != 0;
                check( n >= 1, "he has not got it", i, id );
                ++( id == 93 ? scrolls : taken );
            }
        }
        h = kept;
        printf( "%d artifacts taken, %d scrolls, %d resources, %d fought for, %d windows\n", taken, scrolls, resources, fights, talks );
    }

    void screens( const Archives & a )
    {
        World & w = all();
        Hero & h = w.list[0];
        strip( h );
        for ( const int id : { 129, 7, 60, 100, 13, 14, 15, 16, 17, 47, 46, 120 } )
            artGive( h, static_cast<uint16_t>( id ) );
        artGive( h, ART_SCROLL + FIREBALL );
        touchAll(); /* the panel does not know of these */
        show();
        const uint32_t free = wordless();
        const auto click = [&]( const auto mouse, const int x, const int y ) {
            mouse( x, y, true, true );
            mouse( x, y, false, false );
        };
        check( heroOpen( a, 0 ), "the hero's screen" );
        show();
        save( "hero" );
        const auto has0 = has( h );
        for ( int n = 0; n < 400; ++n ) {
            const int x = 64 + 314 + roll( 280 ), y = 20 + roll( 400 );
            click( heroMouse, x, y );
            static Ask said;
            if ( dollSays( said ) ) {
                const bool yes = said.refusal && roll( 2 );
                bad += asks( a, out, "hero", said, yes, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
                if ( said.refusal )
                    dollAnswer( yes );
            }
            check( has( h ) == has0, "some are lost on the screen", n );
            right( h );
            if ( !( n % 40 ) )
                same( "the hero's screen drawn anew" ), bad += hold( a, out, "hero", 12, [&]( const int x, const int y, h3::Tip & t ) { return heroTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
        }
        heroClose();
        check( wordless() == free, "the memory after it", static_cast<int>( free ), static_cast<int>( memoryNow ) );
        const bool two = w.heroes > 1;
        if ( !two ) {
            w.list[1] = h;
            strip( w.list[1] );
            ++w.heroes;
        }
        check( meetOpen( a, 0, 1 ), "the meeting" );
        show();
        save( "meet0" );
        auto both = has( w.list[0] ), second = has( w.list[1] );
        both.insert( second.begin(), second.end() );
        for ( int n = 0; n < 600; ++n ) {
            const int x = 40 + roll( 720 ), y = 170 + roll( 390 );
            click( meetMouse, x, y );
            static Ask said;
            if ( dollSays( said ) ) {
                const bool yes = said.refusal && roll( 2 );
                bad += asks( a, out, "meet", said, yes, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
                if ( said.refusal )
                    dollAnswer( yes );
            }
            right( w.list[0] );
            right( w.list[1] );
            if ( !( n % 60 ) )
                same( "the meeting drawn anew" ), bad += hold( a, out, "meet", 12, [&]( const int x, const int y, h3::Tip & t ) { return meetTip( x, y, t ); }, [] { show(); }, []( const std::string & s ) { save( s.c_str() ); } );
        }
        auto now = has( w.list[0] );
        second = has( w.list[1] );
        now.insert( second.begin(), second.end() );
        check( now == both, "some are lost in the meeting" );
        dollDrop();
        touchAll();
        show();
        save( "meet" );
        meetClose();
        if ( !two )
            --w.heroes;
        check( wordless() == free, "the memory after the meeting", static_cast<int>( free ), static_cast<int>( memoryNow ) );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return puts( "h3arts DATA-DIR FILE.h3m OUT-DIR" ), 2;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    static Archives a;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures ) || !screenLoad( a, ADVENTURE, argv[2], true )
         || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    savages();
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    static Hero x, y;
    x = y = world().list[0];
    table();
    moves( x, y );
    whole( x );
    numbers( x );
    const Hero kept = world().list[0];
    onMap( all().list[0] );
    all().list[0] = kept;
    lying( a );
    screens( a );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
