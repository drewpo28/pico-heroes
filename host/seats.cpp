/*
 * pico-heroes3 - what is chosen before a game, and several persons at one board: h3seats DATA-DIR MAPS-DIR MAP OUT-DIR [DAYS [PERSONS]].
 * The settings come true; each person finds his things as he left them; saved and loaded whenever the board changes hands, the
 * game is the same; they fight one another, and the computer them. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/battle.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/scene.h"
#include "platform.h"
#include "ways.h"
#include "zlib.h"

using namespace h3;

namespace
{
    Archives a;
    Ways ways;
    std::string file;
    MapHead head;
    Seats seats;
    Setup setup;
    int bad, handed, duels, defended, wonDuels, choices, mornings;
    uint32_t luck = 12345;
    int dice( const int n )
    {
        luck = luck * 1664525 + 1013904223;
        return static_cast<int>( ( luck >> 8 ) % static_cast<uint32_t>( n ) );
    }
    void check( const bool good, const char * what, const long x = 0, const long y = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: day %d, player %d: %s (%ld, %ld) %s\n", world().day + 1, world().player, what, x, y, lastError ? lastError : "" );
    }

    void choose( const int persons )
    {
        setup = setupUsual( seats, static_cast<uint8_t>( persons ), nullptr );
        for ( int i = 0; i < 8; ++i )
            snprintf( setup.name[i], sizeof setup.name[i], "Person %d", i + 1 );
        const int most = setupPersons( setup );
        for ( int n = 0; n < 200; ++n ) {
            const int p = dice( 8 ), part = dice( 4 );
            if ( !( head.players >> p & 1 ) )
                continue;
            if ( part == 3 )
                setupTake( setup, seats, p );
            else
                setupNext( setup, seats, p, static_cast<SetupPart>( part ), dice( 2 ) ? 1 : -1 );
            ++choices;
            check( setupPersons( setup ) == most, "as many persons", setupPersons( setup ), most );
            for ( int i = 0; i < 8; ++i ) {
                if ( !( head.players >> i & 1 ) )
                    continue;
                const Seat & s = seats.of[i];
                check( setup.who[i] ? s.human : s.computer || !most || head.humans == head.players, "one who may play him", i );
                check( setup.town[i] == ANYONE || s.towns >> setup.town[i] & 1, "a town he may have", i, setup.town[i] );
                check( setup.bonus[i] < BONUSES, "a bonus", setup.bonus[i] );
                for ( int k = 0; k < i; ++k )
                    check( setup.hero[i] >= 156 || setup.hero[i] != setup.hero[k] || s.hero < 156 || seats.of[k].hero < 156, "a hero for one only", setup.hero[i] );
            }
        }
    }
    /* there and back again */
    void rounds()
    {
        for ( int p = 0; p < 8; ++p )
            for ( const SetupPart part : { SETUP_TOWN, SETUP_BONUS } ) {
                if ( !( head.players >> p & 1 ) || !setupMay( setup, seats, p, part ) )
                    continue;
                Setup s = setup;
                const uint8_t * const at = part == SETUP_TOWN ? s.town : s.bonus;
                const uint8_t was = at[p];
                int n = 0;
                do
                    setupNext( s, seats, p, part, 1 );
                while ( at[p] != was && ++n < 20 );
                check( n < 20, "round it goes", p, part );
                setupNext( s, seats, p, part, 1 );
                setupNext( s, seats, p, part, -1 );
                check( at[p] == was, "there and back", p, part );
            }
    }

    std::vector<uint8_t> saved;
    std::vector<uint8_t> keep()
    {
        saved.clear();
        check( worldSave( head, 7, []( const void * p, const uint32_t n ) {
                   saved.insert( saved.end(), static_cast<const uint8_t *>( p ), static_cast<const uint8_t *>( p ) + n );
                   return true;
               } ),
               "it is saved" );
        return saved;
    }
    bool load( const std::vector<uint8_t> * from )
    {
        cacheSize( 0 );
        Setup s = setup;
        int first = NO_PLAYER;
        if ( from )
            check( saveSetup( from->data(), static_cast<uint32_t>( from->size() ), s, first ) && !memcmp( &s, &setup, sizeof s ), "the settings are in the file", first );
        worldSetup( &s, first );
        sceneSaved( from ? from->data() : nullptr, from ? static_cast<uint32_t>( from->size() ) : 0 );
        const bool ok = screenLoad( a, ADVENTURE, file.c_str(), true );
        sceneSaved( nullptr, 0 );
        if ( ok )
            cacheGive( 2048 * 1024 );
        return ok;
    }

    void settle()
    {
        static Ask q;
        static Stall stall;
        for ( int i = 0; !worldCalm() && i < 300; ++i ) {
            if ( worldAsks( a.pictures, q ) )
                worldAnswer( 0 );
            worldStall( stall );
            worldEntered();
            worldMet();
            if ( const Rise * const n = worldRise() )
                worldRose( n->choices ? 0 : -1 );
            if ( worldTurning() || worldEnding() != GOES_ON )
                return;
        }
    }
    void order()
    {
        std::vector<int> at;
        static Stranger s[STRANGERS];
        for ( int i = 0; i < world().heroes; ++i )
            if ( const Hero & h = world().list[i]; h.z != NOWHERE )
                at.push_back( ( h.z * 256 + h.y ) * 256 + h.x );
        for ( int i = 0, n = worldStrangers( s ); i < n; ++i ) {
            check( s[i].owner != world().player, "a stranger is none of his", s[i].owner );
            at.push_back( ( s[i].z * 256 + s[i].y ) * 256 + s[i].x );
        }
        std::sort( at.begin(), at.end() );
        check( std::adjacent_find( at.begin(), at.end() ) == at.end(), "one on a tile" );
        std::vector<int> who;
        for ( int i = 0; i < world().heroes; ++i )
            who.push_back( world().list[i].id );
        for ( int i = 0; i < OFFERS; ++i )
            if ( world().offered[i] )
                who.push_back( world().offer[i].id );
        std::sort( who.begin(), who.end() );
        check( std::adjacent_find( who.begin(), who.end() ) == who.end(), "each hero is there once" );
        for ( int i = 0; i < map().things; ++i )
            if ( const Thing & t = map().thing[i]; t.z != NOWHERE && ( map().kind[t.kind].id == 34 || map().kind[t.kind].id == 70 ) )
                check( t.owner != world().player, "his heroes are no things now", i );
    }

    /* how each of them left the board */
    struct Left
    {
        bool is;
        int gold, heroes, fights;
        uint8_t id[MOST_HEROES], offers[OFFERS];
        int day;
    } left[8];
    int fightsOf[8];
    void leave()
    {
        const World & w = world();
        Left & l = left[w.player];
        l = { true, w.have[GOLD], w.heroes, fightsOf[w.player], {}, {}, w.day };
        for ( int i = 0; i < w.heroes; ++i )
            l.id[i] = w.list[i].id;
        for ( int i = 0; i < OFFERS; ++i )
            l.offers[i] = w.offered[i] ? w.offer[i].id : 255;
    }
    void back()
    {
        const World & w = world();
        const Left & l = left[w.player];
        if ( !l.is || l.fights != fightsOf[w.player] )
            return;
        check( w.day == l.day + 1, "it is the next day", w.day, l.day );
        check( w.heroes == l.heroes, "his heroes are there", w.heroes, l.heroes );
        for ( int i = 0; i < l.heroes; ++i ) {
            bool any = false;
            for ( int k = 0; k < w.heroes; ++k )
                any |= w.list[k].id == l.id[i];
            check( any, "this one too", l.id[i] );
        }
        for ( int i = 0; i < w.heroes; ++i )
            check( w.list[i].points == w.list[i].most && w.list[i].most > 0, "they are rested", w.list[i].points, w.list[i].most );
        for ( int i = 0; i < OFFERS && w.day % 7; ++i )
            check( ( w.offered[i] ? w.offer[i].id : 255 ) == l.offers[i], "the tavern is the same", l.offers[i] );
        int taken = 0; /* what the map takes from him */
        for ( int i = 0; i < map().dates; ++i )
            taken += std::min( map().dated[i].goods[GOLD], 0 );
        check( w.have[GOLD] >= l.gold + taken, "he is not poorer", w.have[GOLD], l.gold );
    }

    uint8_t out[OUT_W * OUT_H], band[GAME_W * BAND_H];
    std::string where;
    int shown, sides[2];
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const char * name )
    {
        show();
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    /* two persons fight on the screen: each commands his own */
    bool onScreen( const Battle & b )
    {
        if ( !b.both || shown > 2 || !battleOpen( a, b ) )
            return false;
        ++shown;
        const char * text;
        for ( int i = 0, orders = 0; battleFight().winner < 0 && i < 200000; ++i ) {
            battleStep( 40 );
            if ( !battleWaits() )
                continue;
            const Fight & f = battleFight();
            const int by = f.aiming() ? 0 : f.team( f.now );
            check( battleSide() == by, "he commands whose stack it is", battleSide(), by );
            ++sides[by];
            if ( orders == 3 ) {
                static uint8_t before[sizeof out];
                show();
                memcpy( before, out, sizeof out );
                touchAll();
                show();
                check( !memcmp( before, out, sizeof out ), "the picture of the battle" );
                save( "duel" );
            }
            battleKey( ++orders < 12 ? 'd' : 'a' );
            battleSays( text );
        }
        for ( int i = 0; i < 100; ++i )
            battleStep( 40 );
        battleMouse( 580, 540, true, true );
        battleMouse( 580, 540, false, false );
        Outcome how = BATTLE_LOST, theirHow = BATTLE_LOST;
        static Force mine[ARMY], theirs[ARMY];
        int experience = 0;
        const int won = battleFight().winner, attacker = b.left->id;
        const bool done = battleDone( how, theirHow, mine, theirs, experience );
        check( done && how == BATTLE_WON && battleSide() == won, "the result is the winner's", how, won );
        const uint8_t * learnt;
        const int spells = battleLearnt( learnt );
        wonDuels += won == 0;
        ++duels;
        worldSide( battleSide() );
        worldMana( battleMana(), battleMana( true ), learnt, spells );
        worldMachines( battleMachines() );
        battleClose();
        worldFought( how, mine, theirs, experience, theirHow );
        bool stays = false;
        for ( int i = 0; i < world().heroes; ++i )
            stays |= world().list[i].id == attacker;
        check( stays == ( won == 0 ), "who won stays", won, attacker );
        return true;
    }

    void fight( const Battle & b, const bool turning )
    {
        static Fight f;
        const int defender = map().thing[b.thing].owner;
        const bool mine = b.mine;
        check( b.both == ( !turning && mine ), "both are at the board", b.both, mine );
        check( !mine || world().player == defender, "the one who is attacked sits there", world().player, defender );
        if ( mine )
            ++fightsOf[defender];
        if ( onScreen( b ) )
            return;
        FightSide s[2] = { fightSide( b.left ? *b.left : world().hero() ), b.hero ? fightSide( *b.hero ) : FightSide{} };
        worldAtHome( s[1], b );
        for ( int i = 0; i < 2; ++i )
            memcpy( s[i].army, b.army[i], sizeof s[i].army );
        f.begin( s[0], s[1], b.ground, b.field, b.seed, b.siege, b.around );
        const int runs = b.hero && !b.siege.fort ? dice( 6 ) : 9;
        for ( int i = 0; f.winner < 0 && i < 5000; ++i ) {
            f.tells = 0;
            if ( i == 6 && runs < 2 )
                f.flee( runs );
            else
                f.act( f.think() );
        }
        check( f.winner >= 0, "the battle ends" );
        Force army[2][ARMY];
        for ( int i = 0; i < 2; ++i )
            f.remains( i, army[i] );
        const int me = b.both ? std::max( f.winner, 0 ) : mine;
        duels += b.both;
        wonDuels += b.both && f.winner == 0;
        defended += mine && !b.both;
        worldSide( me );
        worldMana( f.side[me].mana, f.side[!me].mana );
        worldMachines( 0 );
        const Outcome lost = f.sold ? BATTLE_SOLD : f.fled ? BATTLE_FLED : BATTLE_LOST;
        worldFought( f.winner == me ? BATTLE_WON : lost, army[me], army[!me], 100, f.winner == me ? lost : BATTLE_WON );
    }
    void fights()
    {
        for ( int i = 0; i < 30; ++i ) {
            const Battle * const b = worldBattle();
            if ( !b )
                return;
            const int who = world().player;
            const bool both = b->both, turning = worldTurning();
            const int attacker = both ? b->left->owner : -1;
            fight( *b, turning );
            check( turning || world().player == ( both ? attacker : who ), "the board is his again", world().player, attacker );
            if ( turning )
                return;
            settle();
        }
    }

    /* to somebody else's town or hero, by magic: he stands beside it */
    void raid()
    {
        const Map & m = map();
        Hero & h = const_cast<Hero &>( world().hero() );
        if ( h.z == NOWHERE || h.boat || worldEnding() != GOES_ON )
            return;
        for ( int n = 0, i = dice( m.things ); n < m.things; ++n, i = ( i + 1 ) % m.things ) {
            const Thing t = m.thing[i];
            const Kind & k = m.kind[t.kind];
            if ( t.z == NOWHERE || t.owner > 7 || t.owner == world().player || !( k.id == 34 || k.id == 70 || k.id == 98 ) || !setup.who[t.owner] )
                continue;
            for ( int r = 0; r < 6; ++r )
                for ( int c = 0; c < 8; ++c )
                    if ( k.visit[r] >> c & 1 ) {
                        const int x = t.x - c, y = t.y - r;
                        if ( y + 2 >= m.size || x < 1 || m.at( x, y + 1, t.z ).terrain >= 8 || m.at( x, y, t.z ).terrain >= 8 )
                            return;
                        const uint8_t was[3] = { h.x, h.y, h.z };
                        h.x = static_cast<uint8_t>( x );
                        h.y = static_cast<uint8_t>( y + 1 );
                        h.z = t.z;
                        for ( int j = 0; j < m.things; ++j ) /* somebody is there already */
                            if ( const Thing & o = m.thing[j]; o.z == t.z && ( m.kind[o.kind].id == 34 || m.kind[o.kind].id == 70 ) && std::abs( o.x - x ) < 3 && std::abs( o.y - y - 1 ) < 3 && j != i ) {
                                memcpy( &h.x, was, 3 );
                                return;
                            }
                        for ( int j = 0; j < world().heroes; ++j )
                            if ( &world().list[j] != &h && world().list[j].x == h.x && world().list[j].y == h.y && world().list[j].z == h.z ) {
                                memcpy( &h.x, was, 3 );
                                return;
                            }
                        h.steps = h.at = 0;
                        h.points = h.most;
                        worldLookAround();
                        worldClick( x, y, t.z );
                        worldGo();
                        for ( int j = 0; j < 200 && world().hero().walking; ++j )
                            worldStep( 50 );
                        fights();
                        settle();
                        return;
                    }
        }
    }

    /* the others' last turn once more: the map is turned back and comes to where it was, the game is as before */
    int replays, replayed, pastFrames, turnedBack;
    void replay()
    {
        const int who = world().player;
        if ( !worldPast() )
            return check( !worldReplay(), "nothing to show" ), void();
        const std::vector<uint8_t> before = keep();
        Map & m = const_cast<Map &>( map() );
        const std::vector<Thing> things( m.thing, m.thing + m.things );
        static Stranger s[STRANGERS], now[STRANGERS];
        const int all = worldStrangers( now ), x = viewX(), y = viewY(), z = viewZ();
        const bool cut = !dice( 4 );
        ++replays;
        check( worldReplay() && worldReplaying() && !worldPast(), "the show begins" );
        int back = 0;
        for ( int i = 0; i < m.things; ++i )
            back += things[i].z != m.thing[i].z || things[i].owner != m.thing[i].owner;
        turnedBack += back;
        int frames = 0, walks = 0, lastId = -1;
        for ( ; worldReplaying() && frames < 100000; ++frames ) {
            screenStep( 40 );
            if ( !worldReplaying() )
                break;
            int walking = 0;
            for ( int i = 0, n = worldStrangers( s ); i < n; ++i ) {
                check( s[i].owner != who && worldSeen( s[i].x, s[i].y, s[i].z ), "only others, and where he sees", s[i].owner );
                walking += s[i].walking;
                if ( s[i].walking && s[i].id != lastId )
                    ++walks, lastId = s[i].id;
            }
            check( walking < 2, "one walks at a time", walking );
            const Hero * const h = worldMover();
            check( !h || ( h->z == viewZ() && h->x * 32 + 32 > viewX() && h->x * 32 < viewX() + 594 && h->y * 32 + 32 > viewY() && h->y * 32 < viewY() + 546 ), "the view is with him" );
            if ( frames % 41 == 5 ) {
                static uint8_t kept[sizeof out];
                show();
                memcpy( kept, out, sizeof out );
                touchAll();
                show();
                check( !memcmp( kept, out, sizeof out ), "the picture of the show", frames );
            }
            if ( replays < 6 && frames == 20 )
                save( ( "replay" + std::to_string( replays ) ).c_str() );
            if ( cut && frames == 30 )
                worldReplayEnd();
        }
        replayed += walks;
        pastFrames = std::max( pastFrames, frames );
        screenStep( 1 );
        check( !worldReplaying() && !worldMover(), "it is over", frames );
        check( viewX() == x && viewY() == y && viewZ() == z, "the view is where it was", viewX() - x, viewY() - y );
        for ( int i = 0; i < m.things; ++i )
            check( !memcmp( &things[i], m.thing + i, sizeof( Thing ) ), "a thing is as it was", i );
        check( worldStrangers( s ) == all, "they stand where they are" );
        for ( int i = 0; i < all; ++i )
            check( s[i].x == now[i].x && s[i].y == now[i].y && s[i].z == now[i].z && s[i].id == now[i].id && !s[i].walking, "one of them", i );
        check( keep() == before, "the game is as before" );
        check( worldPast(), "it may be seen again" );
    }

    /* on every other map the persons know all of it: else there is little to see of each other */
    bool sees;
    void uncover( std::vector<uint8_t> & all )
    {
        for ( size_t i = 0; i + 12 < all.size(); ++i )
            if ( uint32_t n; !memcmp( &all[i], "SEEN", 4 ) && all[i + 4] == 1 && !all[i + 5] ) {
                memcpy( &n, &all[i + 8], 4 );
                std::fill( all.begin() + static_cast<long>( i ) + 12, all.begin() + static_cast<long>( i + 12 + n ), 0xFF );
                const uint32_t sum = crc32( crc32( 0, nullptr, 0 ), all.data(), static_cast<uInt>( all.size() - 4 ) );
                memcpy( &all[all.size() - 4], &sum, 4 );
                return;
            }
    }
    /* his heroes go somewhere */
    void walks()
    {
        int list[WANDERING];
        for ( int i = 0, n = worldWanderers( list ); i < n; ++i )
            for ( int k = 0; k < 6 && i < worldWanderers( list ) && worldEnding() == GOES_ON; ++k ) {
                worldSelect( list[i] );
                const Hero & h = world().hero();
                const int x = h.x + dice( 13 ) - 6, y = h.y + dice( 13 ) - 6;
                if ( x < 0 || y < 0 || x >= map().size || y >= map().size || h.z == NOWHERE )
                    continue;
                worldClick( x, y, h.z );
                worldGo();
                for ( int j = 0; j < 400 && world().now < MOST_HEROES && world().hero().walking; ++j )
                    worldStep( 50 );
                fights();
                settle();
            }
    }

    int given[8][8][RESOURCES], gifts, told; /* to whom, from whom */
    bool turn( const bool raids )
    {
        settle();
        if ( worldEnding() != GOES_ON )
            return false;
        if ( raids && world().day > 1 && dice( 2 ) )
            raid();
        settle();
        if ( sees )
            walks();
        worldJudge();
        settle();
        for ( int i = 0; i < 8 && !worldCalm() && worldEnding() == GOES_ON; ++i ) /* an answer may have begun a battle */
            fights(), settle();
        if ( worldEnding() != GOES_ON )
            return false;
        order();
        const bool out = worldLeaves();
        const int who = world().player;
        leave();
        left[who].is = !out;
        const int day = world().day;
        uint8_t to[8];
        for ( int i = 0, n = worldOthers( to ); i < n; ++i ) { /* a gift for each of them */
            const int p = to[i], what = dice( RESOURCES ), sum = 1 + dice( 9 ), had = world().have[what];
            check( p != who, "not for himself" );
            if ( had < sum ) {
                check( !worldGive( what, p, sum ), "he has not so much", had, sum );
                continue;
            }
            check( worldGive( what, p, sum ) && world().have[what] == had - sum, "a gift", what, sum );
            if ( setup.who[p] )
                given[p][who][what] += sum, ++gifts;
        }
        left[who].gold = world().have[GOLD];
        ways.give();
        worldEndTurn();
        for ( int i = 0; worldTurning(); ++i ) {
            if ( i > 400000 )
                return check( false, "the turn never ends" ), false;
            worldStep( 1000 );
            fights();
        }
        const bool gives = worldHanded();
        check( gives || !worldSeveral(), "the board is handed on" );
        check( world().day == day || world().day == day + 1, "a day at most", world().day, day );
        if ( gives ) {
            ++handed;
            check( setup.who[world().player] && ( who != world().player || worldSeveral() ), "to another person", who, world().player );
            std::vector<uint8_t> now = keep();
            const int player = world().player;
            if ( sees )
                uncover( now );
            worldPastHold( true );
            check( load( &now ), "it is loaded" );
            worldPastHold( false );
            check( world().player == player, "for the same one", world().player, player );
            check( keep() == now, "and saved again the same" );
            mornings += worldMorning();
            static Ask q;
            int ( &g )[8][RESOURCES] = given[player];
            for ( int i = 0; i < 40 && worldAsks( a.pictures, q ); ++i ) { /* each of them is told, with the sums */
                for ( int p = 0; p < 8 && strstr( q.text, "sends you a gift" ); ++p ) {
                    const char * const name = worldPersonName( p )[0] ? worldPersonName( p ) : worldColour( p );
                    if ( strncmp( q.text, name, strlen( name ) ) || q.text[strlen( name )] != ' ' || !std::any_of( g[p], g[p] + RESOURCES, []( const int n ) { return n; } ) )
                        continue;
                    int n = 0;
                    for ( const int r : g[p] )
                        if ( r ) {
                            char s[16];
                            snprintf( s, sizeof s, "%+d", r );
                            check( n < q.options && !strcmp( q.option[n], s ), "what he sent", p, r );
                            ++n;
                        }
                    check( n == q.options, "and nothing more", n, q.options );
                    memset( g[p], 0, sizeof g[p] );
                    ++told;
                    break;
                }
                worldAnswer( 0 );
            }
            for ( const auto & from : g )
                for ( const int r : from )
                    check( !r, "a gift nobody told of", player, r );
        }
        ways.check();
        order();
        back();
        replay();
        return true;
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 5 )
        return printf( "h3seats DATA-DIR MAPS-DIR MAP OUT-DIR [DAYS [PERSONS]]\n" ), 1;
    where = argv[4];
    file = std::string( argv[2] ) + "/" + argv[3];
    const int days = argc > 5 ? atoi( argv[5] ) : 14, persons = argc > 6 ? atoi( argv[6] ) : 3;
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    if ( !a.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), a.sprites ) || !textLoad( a.pictures ) || !mapHead( file.c_str(), head ) || !mapSeats( file.c_str(), seats ) )
        return printf( "%s\n", lastError ), 1;
    snprintf( head.file, sizeof head.file, "%s", argv[3] );
    for ( const char c : std::string( argv[3] ) )
        luck = luck * 31 + static_cast<uint8_t>( c );
    for ( int p = 0; p < 8; ++p ) {
        const Seat & s = seats.of[p];
        check( ( s.human || s.computer ) == ( head.players >> p & 1 ) && s.human == ( head.humans >> p & 1 ), "who may play him", p );
        check( !( s.human || s.computer ) || s.towns, "he may have some town", p );
        check( !s.mainTown || ( s.at[0] < head.size && s.at[1] < head.size && s.at[2] < head.levels ), "his main town is on the map", s.at[0], s.at[1] );
    }
    sees = luck & 1;
    choose( persons );
    rounds();
    worldDifficulty( 1 );
    worldRivals( true );
    if ( !load( nullptr ) )
        return printf( "%s\n", lastError ), 1;
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    check( setup.who[world().player], "a person is at the board", world().player );
    static Map plain;
    check( plain.load( file.c_str() ), "the map as it was" );
    for ( int i = 0; i < worldTowns(); ++i ) /* what the map leaves to chance */
        if ( const Town & t = worldTown( i ); t.owner < 8 && plain.kind[plain.thing[t.thing].kind].id == 77 && setup.town[t.owner] != ANYONE )
            check( t.type == setup.town[t.owner], "the town he chose", t.type, setup.town[t.owner] );
    /* what "random" turned out to be */
    const Setup is = worldCame();
    int unknown = 0;
    for ( int p = 0; p < 8; ++p ) {
        if ( !( head.players >> p & 1 ) )
            continue;
        check( setup.town[p] == ANYONE || is.town[p] == setup.town[p], "the town chosen is told", p, is.town[p] );
        check( setup.hero[p] >= 156 || is.hero[p] == setup.hero[p], "the hero chosen is told", p, is.hero[p] );
        check( setup.bonus[p] == BONUS_ANY || is.bonus[p] == setup.bonus[p] || is.bonus[p] == BONUS_GOLD, "the bonus chosen is told", p, is.bonus[p] );
        bool has = false;
        for ( int i = 0; i < worldTowns(); ++i )
            has |= worldTown( i ).owner == p;
        if ( has )
            check( is.town[p] < TOWN_TYPES && is.bonus[p] != BONUS_ANY, "nothing is random any more", p, is.town[p] );
        for ( int i = 0; i < worldTowns(); ++i )
            if ( const Town & t = worldTown( i ); t.owner == p && plain.kind[plain.thing[t.thing].kind].id == 77 )
                check( t.type == is.town[p], "the town that came", t.type, is.town[p] );
        const Seat & s = seats.of[p];
        const bool random = setup.hero[p] == ANYONE && ( ( s.newHero && s.mainTown ) || s.anyHero );
        unknown += random && is.hero[p] >= 156;
        if ( p == world().player && random ) {
            bool any = false;
            for ( int i = 0; i < world().heroes; ++i )
                any |= world().list[i].id == is.hero[p];
            check( any, "the hero that came", is.hero[p], world().heroes );
        }
    }
    check( !unknown, "a hero is random still", unknown );
    plain.drop();
    /* the heroes that were chosen: the person's own; the others' when they come to the board */
    const auto came = [&] {
        const int p = world().player;
        if ( const Seat & s = seats.of[p]; setup.hero[p] < 144 && s.hero > 155 ) {
            bool any = false;
            for ( int i = 0; i < world().heroes; ++i )
                any |= world().list[i].id == setup.hero[p];
            check( any, "the hero he chose", setup.hero[p], world().heroes );
        }
    };
    came();
    int day = 0;
    worldMorning();
    for ( int n = 0; world().day < days && n < 8 * days; ++n ) {
        const bool first = world().day == 0;
        if ( !turn( n > 2 ) )
            break;
        if ( first && world().day == 0 && !fightsOf[world().player] )
            came();
        day = world().day;
    }
    if ( shown )
        printf( "%d duels on the screen, orders %d and %d\n", shown, sides[0], sides[1] );
    printf( "%d persons, day %d, ending %d, handed %d, mornings %d, duels %d (won %d), attacked by computers %d; %d choices\n", setupPersons( setup ), day + 1, worldEnding(), handed, mornings, duels, wonDuels, defended,
            choices );
    printf( "%d replays of %d walks, %d things turned back, the longest %d s\n", replays, replayed, turnedBack, pastFrames / 25 );
    bad += ways.bad;
    printf( "ways: %d given, %d kept, %d shut\n", ways.set, ways.kept, ways.shut );
    printf( "%d gifts, told of %d times\n%d wrong\n", gifts, told, bad );
    return bad != 0;
}
