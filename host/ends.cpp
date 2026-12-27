/*
 * pico-heroes - the end of a game on the PC: h3ends DATA-DIR MAP OUT-DIR. The map's own victory and defeat are made to
 * happen by what they ask for, the usual ones by taking all from the enemies and from the player, a week without a town,
 * another player's hero is fought, a saved game keeps it all. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/fight.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/scene.h"
#include "platform.h"
#include "wild.h"

using namespace h3;

namespace
{
    int bad;
    void check( const bool good, const char * what, const int a = 0, const int b = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%d, %d)\n", what, a, b );
    }
    const Archives * a;
    const char * file;
    Map m;
    World & all()
    {
        return const_cast<World &>( world() );
    }
    Town & town( const int i )
    {
        return const_cast<Town &>( worldTown( i ) );
    }

    std::string words;
    void hear()
    {
        static Ask q;
        words.clear();
        for ( int n = 0; n < 30 && worldAsks( a->pictures, q ); ++n ) {
            check( !strchr( q.text, '%' ) || strstr( q.text, "% " ), "holes in the text" );
            words += std::string( q.text ) + "\n";
            worldAnswer( std::max( q.options - 1, 0 ) );
        }
    }
    void quiet() /* nothing waits */
    {
        for ( int n = 0; n < 20; ++n ) {
            Stall s;
            worldBattle();
            worldStall( s );
            worldPostLeave();
            worldEntered();
            worldMet();
            while ( const Rise * const r = worldRise() )
                worldRose( r->choices ? 0 : -1 );
            hear();
        }
    }
    void begin()
    {
        m.drop();
        m = Map();
        check( m.load( file ) && worldStart( m, a->pictures, 7 ), "the map" );
        quiet();
    }
    bool enemy( const int p )
    {
        const int own = world().player;
        return p < 8 && p != own && ( m.team[p] == 255 || m.team[p] != m.team[own] );
    }
    Ending judge( const char * what, const bool tells = true )
    {
        const bool heard = worldJudge();
        const Ending early = worldEnding();
        check( !heard || early == GOES_ON, "it ends before it is told" );
        hear();
        const Ending e = worldEnding();
        bool has[8] = {}; /* who is out has nothing: neither his mines nor his dwellings */
        for ( int i = 0; i < worldTowns(); ++i )
            if ( town( i ).owner < 8 )
                has[town( i ).owner] = true;
        for ( int i = 0; i < m.things; ++i )
            if ( const Thing & t = m.thing[i]; t.z != NOWHERE && t.owner < 8 && ( m.kind[t.kind].id == 34 || m.kind[t.kind].id == 70 ) )
                has[t.owner] = true;
        for ( int i = 0; i < m.things && heard; ++i )
            if ( const Thing & t = m.thing[i]; t.z != NOWHERE && enemy( t.owner ) && !has[t.owner] )
                check( false, "it belongs to one who is out", m.kind[t.kind].id, t.owner );
        if ( e && tells )
            printf( "  %s: %s: %s", what, e == WON ? "won" : "lost", words.c_str() );
        check( !e || heard, "it is told" );
        return e;
    }

    void change() /* something on the map changed */
    {
        worldSelect( world().now );
        ++all().day;
    }
    void takeTowns( const int from ) /* -1: all the enemies' */
    {
        for ( int i = 0; i < worldTowns(); ++i )
            if ( from < 0 ? enemy( town( i ).owner ) : town( i ).owner == from )
                town( i ).owner = m.thing[town( i ).thing].owner = from == world().player ? 255 : world().player;
        change();
    }
    Map fresh; /* as the file has it */
    int nearest( const uint8_t * at, const int one, const int other )
    {
        int best = -1, far = 1 << 30;
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = fresh.thing[i];
            const int id = m.kind[m.thing[i].kind].id, d = std::abs( t.x - 2 * ( id == 98 ) - at[0] ) + std::abs( t.y - at[1] );
            if ( ( id == one || id == other ) && t.z == at[2] && d < far )
                far = d, best = i;
        }
        check( best >= 0 && far <= 3, "the thing the map means", best, far );
        return best;
    }
    int townNear( const uint8_t * at )
    {
        const int i = nearest( at, 98, 98 );
        for ( int n = 0; n < worldTowns(); ++n )
            if ( town( n ).thing == i )
                return n;
        return 0;
    }

    /* what the map wants, done; false: it is so already */
    void special()
    {
        Hero & h = all().list[0];
        switch ( m.win ) {
        case WIN_ART:
            check( artGive( h, m.winWhat ), "room for it" );
            break;
        case WIN_ARMY:
            h.army[6] = { m.winWhat, static_cast<uint16_t>( m.winMany - 1 ) };
            check( judge( "one too few" ) == GOES_ON, "one too few" );
            ++h.army[6].many;
            break;
        case WIN_GOODS:
            all().have[m.winWhat] = static_cast<int>( m.winMany ) - 1;
            check( judge( "one too few" ) == GOES_ON, "one too few" );
            ++all().have[m.winWhat];
            break;
        case WIN_CITY:
        case WIN_GRAIL: {
            Town & t = town( m.win == WIN_GRAIL && m.winAt[2] > 2 ? 0 : townNear( m.winAt ) );
            t.has = ~0ull;
            t.owner = 255;
            check( judge( "not his" ) == GOES_ON, "somebody else's" );
            t.owner = m.thing[t.thing].owner = world().player;
            break;
        }
        case WIN_TOWN: {
            Town & t = town( townNear( m.winAt ) );
            t.owner = m.thing[t.thing].owner = world().player;
            break;
        }
        case WIN_HERO:
            m.thing[nearest( m.winAt, 34, 70 )].z = NOWHERE;
            break;
        case WIN_BEAST:
            m.thing[nearest( m.winAt, 54, 54 )].z = NOWHERE;
            break;
        case WIN_DWELLINGS:
        case WIN_MINES: {
            int last = -1;
            for ( int i = 0; i < m.things; ++i )
                if ( const int id = m.kind[m.thing[i].kind].id; m.win == WIN_MINES ? id == 53 : id == 17 || id == 20 )
                    m.thing[last = i].owner = world().player;
            check( last >= 0, "there are some" );
            m.thing[last].owner = 255;
            change();
            check( judge( "but one" ) == GOES_ON, "all but one" );
            m.thing[last].owner = world().player;
            break;
        }
        case WIN_BRING: {
            check( artGive( h, m.winWhat ), "room for it" );
            check( judge( "not there" ) == GOES_ON, "it is not brought yet" );
            const Town & t = town( townNear( m.winAt ) );
            h.x = t.x;
            h.y = t.y;
            h.z = t.z;
            break;
        }
        }
        change();
    }

    std::vector<uint8_t> kept;
    void reload()
    {
        MapHead head = {};
        kept.clear();
        check( worldSave( head, 1, []( const void * p, const uint32_t n ) {
                   kept.insert( kept.end(), static_cast<const uint8_t *>( p ), static_cast<const uint8_t *>( p ) + n );
                   return true;
               } ),
               "it is saved" );
        m.drop();
        m = Map();
        check( m.load( file ) && worldStart( m, a->pictures, 99 ), "the map" );
        check( worldLoad( kept.data(), static_cast<uint32_t>( kept.size() ) ), lastError ? lastError : "it is loaded" );
    }

    void fightHeroes()
    {
        int n = 0;
        for ( int i = 0; i < m.things && n < 12; ++i ) {
            const Thing t = m.thing[i];
            if ( ( m.kind[t.kind].id != 34 && m.kind[t.kind].id != 70 ) || t.z == NOWHERE || !enemy( t.owner ) )
                continue;
            int x = -1, y = -1;
            for ( int r = 0; r < 6; ++r )
                for ( int c = 0; c < 8; ++c )
                    if ( m.kind[t.kind].visit[r] >> c & 1 )
                        x = t.x - c, y = t.y - r;
            bool was = false;
            for ( int pass = 0; pass < 2; ++pass ) {
                Hero & h = all().list[world().now];
                h.x = static_cast<uint8_t>( x );
                h.y = static_cast<uint8_t>( y + 1 );
                h.z = t.z;
                h.points = h.most = 2000;
                h.steps = h.at = 0;
                h.walking = false;
                worldLookAround();
                worldClick( x, y, t.z );
                if ( h.steps != 1 )
                    break;
                worldGo();
                for ( int s = 0; s < 60 && all().list[world().now].walking; ++s )
                    worldStep( 50 );
                const Battle * b = worldBattle();
                if ( b && !b->hero ) /* wild ones beside him first */
                    break;
                check( b && b->hero && b->hero->army[0].who == b->army[1][0].who, "he fights", i );
                if ( !b )
                    break;
                check( !was || b->army[1][0].many == 1, "who is left of his army", i, b->army[1][0].many );
                FightSide s[2] = { fightSide( h ), fightSide( *b->hero ) };
                memcpy( s[1].army, b->army[1], sizeof s[1].army );
                s[1].book = false;
                Fight f;
                f.begin( s[0], s[1], b->ground, b->field, b->seed, b->siege, b->around );
                int first = 0;
                while ( first < ARMY - 1 && b->army[1][first].who == NOBODY )
                    ++first;
                printf( "  %s, level %d, %d %d %d %d, %u %s\n", b->name, b->hero->level, b->hero->skill[0], b->hero->skill[1], b->hero->skill[2], b->hero->skill[3], b->army[1][first].many,
                        worldCreature( b->army[1][first].who ).plural );
                Force mine[ARMY], left[ARMY];
                memcpy( mine, h.army, sizeof mine );
                memcpy( left, b->army[1], sizeof left );
                if ( !pass && world().heroes < 2 )
                    continue; /* there is nobody to lose */
                if ( !pass ) { /* lost: who is left waits */
                    left[0] = { 0, 1 };
                    was = true;
                    const int heroes = world().heroes;
                    worldFought( BATTLE_LOST, mine, left, 0 );
                    check( world().heroes == heroes - 1, "he is gone" );
                    quiet();
                    ++n;
                    continue;
                }
                for ( Force & o : left )
                    o = { NOBODY, 0 };
                worldFought( BATTLE_WON, mine, left, 100 );
                check( m.thing[i].z == NOWHERE, "he leaves the map", i );
                quiet();
                if ( !words.empty() )
                    printf( "    %s", words.c_str() );
            }
            ++n;
        }
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3ends DATA-DIR MAP OUT-DIR\n" ), 1;
    static Archives archives;
    a = &archives;
    file = argv[2];
    if ( !archives.open( argv[1] ) || !swapOpen( ( std::string( argv[3] ) + "/swap.bin" ).c_str(), archives.sprites ) || !textLoad( archives.pictures )
         || !screenLoad( archives, ADVENTURE, argv[2], true ) )
        return printf( "%s\n", lastError ), 1;
    savages();
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    check( fresh.load( file ), "the map" );
    begin();
    const int player = world().player;
    printf( "win %d, loss %d, player %d, %d heroes, usual %d\n", m.win, m.loss, player, world().heroes, m.alsoUsual );
    check( judge( "at once" ) == GOES_ON, "it is over at the beginning" );
    reload();
    check( judge( "loaded" ) == GOES_ON, "it is over when loaded" );
    const auto result = [&] { const Result r = worldResult(); printf( "    %d days, %d, %d points: %s\n", r.days, r.base, r.points, r.rank ); };

    if ( m.win != 255 ) {
        special();
        check( judge( "the map's own" ) == WON, "the map's own victory", m.win );
        result();
        check( !worldCalm(), "it is not saved any more" );
    }
    /* all the towns of the enemies: their heroes give up in a week */
    begin();
    bool enemies = false, heroes = false;
    for ( int i = 0; i < worldTowns(); ++i )
        enemies |= enemy( town( i ).owner );
    for ( int i = 0; i < m.things; ++i )
        heroes |= ( m.kind[m.thing[i].kind].id == 34 || m.kind[m.thing[i].kind].id == 70 ) && m.thing[i].z != NOWHERE && enemy( m.thing[i].owner );
    takeTowns( -1 );
    Ending e = judge( "all their towns" );
    if ( m.win == 255 && !heroes )
        check( e == ( enemies ? WON : GOES_ON ), "all their towns", e, enemies );
    int days = 0;
    for ( ; days < 8 && !e; ++days ) {
        worldEndTurn();
        if ( days == 3 ) {
            quiet();
            reload();
        }
        quiet();
        for ( int i = 0; i < worldTowns(); ++i )
            check( !enemy( town( i ).owner ), "they get nothing back" );
        e = judge( "a week without towns" );
    }
    if ( m.win == 255 && heroes && ( m.loss != LOSS_TIME || m.lossDays > 10 ) )
        check( e == WON && days == 7, "a week without towns", e, days );
    result();

    /* the player without anything */
    begin();
    while ( world().heroes && world().now < MOST_HEROES ) {
        all().now = 0;
        const int was = world().heroes;
        takeTowns( player );
        town( 0 ).owner = static_cast<uint8_t>( player ); /* the last one cannot be dismissed */
        if ( !worldTowns() || !worldDismiss( 0 ) || world().heroes == was )
            break;
    }
    takeTowns( player );
    if ( !world().heroes ) {
        check( judge( "nothing left" ) == LOST, "nothing left" );
        check( words.find( "banished" ) != std::string::npos || m.loss != 255, "how it is told" );
    }

    /* a week without a town */
    begin();
    takeTowns( player );
    e = judge( "no town", false );
    for ( days = 0; days < 9 && !e; ++days ) {
        const bool any = worldTowns() > 0;
        worldEndTurn();
        hear();
        check( !any || days >= 6 || words.find( days < 5 ? std::to_string( 6 - days ) + " days left" : "last day" ) != std::string::npos, "the days are told", days );
        if ( days == 2 )
            reload();
        quiet();
        e = judge( "a week without a town" );
    }
    check( ( e == LOST && days == 7 ) || m.loss != 255 || m.win != 255, "a week without a town", e, days );

    if ( m.loss == LOSS_TIME ) {
        begin();
        for ( int i = 0; i < worldTowns() && days >= 0; ++i ) /* he has one */
            if ( !enemy( town( i ).owner ) && ( m.win != WIN_TOWN || i != townNear( m.winAt ) ) )
                town( i ).owner = static_cast<uint8_t>( player ), days = -1;
        all().day = m.lossDays - 1;
        check( judge( "the last day" ) == GOES_ON, "the last day" );
        ++all().day;
        check( judge( "time" ) == LOST, "time" );
    }
    if ( m.loss == LOSS_TOWN ) {
        begin();
        Town & t = town( townNear( m.lossAt ) );
        check( t.owner == player, "it is his", t.owner );
        t.owner = 255;
        change();
        check( judge( "the town" ) == LOST, "the town is lost" );
    }
    if ( m.loss == LOSS_HERO ) {
        begin();
        reload();
        const Extra & x = m.extra[m.thing[nearest( m.lossAt, 34, 70 )].extra];
        int who = -1;
        for ( int i = 0; i < world().heroes; ++i )
            if ( world().list[i].id == x.hero )
                who = i;
        check( who >= 0, "the hero is his", x.hero );
        for ( int i = 0; i < worldTowns(); ++i ) /* he has something else, but for what is a victory */
            if ( m.win != WIN_TOWN || i != townNear( m.winAt ) ) {
                town( i ).owner = static_cast<uint8_t>( player );
                break;
            }
        worldSelect( who );
        check( worldDismiss( who ), "he goes" );
        change();
        check( judge( "the hero" ) == LOST, "the hero is lost" );
    }
    begin();
    fightHeroes();
    m.drop();
    printf( "%d wrong\n", bad );
    return bad != 0;
}
