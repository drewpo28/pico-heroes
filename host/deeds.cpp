/*
 * pico-heroes - places with a fight and with a key on the PC: h3deeds DATA-DIR MAP OUT-DIR. The hero is put before each of
 * them, loses to its guards and wins; what they give is counted from what the map says. The tents, the guards of the border
 * and its gates, the seers' quests, the obelisks, the grail and its town, the dated events for sixty days, garrisons' windows
 * under random clicks. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../src/heroes3/core/ask.h"
#include "../src/heroes3/core/fight.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/stall.h"
#include "hold.h"
#include "platform.h"
#include "wild.h"

using namespace h3;

namespace
{
    uint8_t out[OUT_W * OUT_H], before[sizeof out], map0[sizeof out], band[GAME_W * BAND_H];
    std::string where;
    int bad, beaten;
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
    void save( const std::string & name )
    {
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void same( const char * what, const int n )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        if ( memcmp( out, before, sizeof out ) )
        {
            int x0 = OUT_W, x1 = 0, y0 = OUT_H, y1 = 0;
            for ( int i = 0; i < OUT_W * OUT_H; ++i )
                if ( out[i] != before[i] )
                    x0 = std::min( x0, i % OUT_W ), x1 = std::max( x1, i % OUT_W ), y0 = std::min( y0, i / OUT_W ), y1 = std::max( y1, i / OUT_W );
            check( false, what, n );
            if ( bad < 40 )
                printf( "       %d..%d, %d..%d of the picture\n", x0, x1, y0, y1 );
        }
    }
    World & all()
    {
        return const_cast<World &>( world() );
    }
    Hero & me()
    {
        return all().list[world().now];
    }
    int soldiers( const Force * a )
    {
        int n = 0;
        for ( int i = 0; i < ARMY; ++i )
            n += a[i].who == NOBODY ? 0 : a[i].many;
        return n;
    }
    int many( const Force * a, const int who )
    {
        int n = 0;
        for ( int i = 0; i < ARMY; ++i )
            n += a[i].who == who ? a[i].many : 0;
        return n;
    }
    int arts( const Hero & h )
    {
        int n = h.packed;
        for ( const uint16_t a : h.worn )
            n += a && !( a & ART_LOCK );
        return n;
    }
    int spells( const Hero & h )
    {
        int n = 0;
        for ( const uint8_t b : h.spells )
            n += __builtin_popcount( b );
        return n;
    }

    std::map<int, int> asked, met;
    size_t longest;
    Ask q;
    const Archives * a;

    void window( const int id )
    {
        touchAll();
        show();
        const size_t memory = wordless();
        memcpy( map0, out, sizeof out );
        if ( !askOpen( *a, q ) )
            return check( false, lastError ? lastError : "no window", id );
        touchAll();
        same( "the question", id );
        save( "deed" + std::to_string( id ) + "_" + std::to_string( asked[id] ) );
        for ( int i = 0; i < 40; ++i ) { /* a long text goes up and down */
            askMouse( 400 + roll( 380 ), roll( 560 ), roll( 2 ), roll( 2 ), roll( 3 ) - 1 );
            if ( i % 7 == 0 )
                askKey( "ud"[roll( 2 )] );
            same( "the question, clicked about", id );
        }
        askClose();
        check( askOpen( *a, q ), "it opens again" );
        int option = -1;
        askKey( '\r' );
        check( askDone( option ) && option == 0, "Enter", id, option );
        askClose();
        if ( q.refusal && askOpen( *a, q ) ) {
            askKey( 27 );
            check( askDone( option ) && option == q.options - 1, "the refusal", id, option );
            askClose();
        }
        check( wordless() == memory, "the question's memory", id, int( memoryNow - memory ) );
        touchAll();
        show();
        check( !memcmp( map0, out, sizeof out ), "the map after the question", id );
    }

    /* all that is said is read; the answer to a question: yes or no. How many windows there were */
    std::string saidAll;
    int hear( const int id, const bool yes = true )
    {
        saidAll.clear();
        int n = 0;
        while ( worldAsks( a->pictures, q ) ) {
            check( q.text[0] || q.options, "it says something", id );
            check( ( !strstr( q.text, "%s" ) && !strstr( q.text, "%d" ) ) || id == 26, "holes in the text", id );
            saidAll += q.text;
            longest = std::max( longest, strlen( q.text ) );
            if ( asked[id] < 3 )
                printf( "  %d: %s: %.400s [%s|%s|%s]%s\n", id, q.title, q.text, q.options > 0 ? q.option[0] : "", q.options > 1 ? q.option[1] : "", q.options > 2 ? q.option[2] : "", q.refusal ? " ?" : "" );
            if ( asked[id] < 4 || strlen( q.text ) > 900 )
                window( id );
            ++asked[id];
            ++n;
            worldAnswer( yes ? 0 : std::max( q.options - 1, 0 ) );
            if ( n > 20 )
                return check( false, "it never ends", id ), n;
        }
        return n;
    }

    void rises()
    {
        while ( const Rise * const n = worldRise() )
            worldRose( n->choices ? 0 : -1 );
    }

    void garrison( const Stall & s )
    {
        static int opened;
        const int number = opened++;
        if ( number > 3 )
            return stallOpen( *a, s ), stallClose();
        touchAll();
        show();
        const size_t memory = wordless();
        memcpy( map0, out, sizeof out );
        const Force * const post = worldPost( s.thing );
        const int sum = soldiers( post ) + soldiers( me().army );
        if ( !stallOpen( *a, s ) )
            return check( false, lastError ? lastError : "no window", s.thing );
        touchAll();
        same( "a garrison", 0 );
        save( "garrison" + std::to_string( number ) );
        for ( int i = 0; i < 300; ++i ) {
            const int x = 100 + roll( 600 ), y = 100 + roll( 330 );
            stallMouse( x, y, true, true, 0 );
            if ( i % 5 == 0 )
                same( "a garrison, held", i );
            stallMouse( x, y, false, false, 0 );
            stallMouse( x + 1, y, false, false, 0 );
            bool fine = true;
            divides( *a, fine );
            check( fine, "the window for a divided stack" );
            if ( i % 5 == 0 )
                same( "a garrison after a click", i );
            static Ask said;
            stallSays( said );
            check( soldiers( post ) + soldiers( me().army ) == sum, "nobody is lost", soldiers( post ), sum );
            check( soldiers( me().army ) > 0, "one stays with the hero" );
            if ( i == 80 )
                save( "garrison" + std::to_string( number ) + "b" );
            if ( stallDone() ) {
                stallClose();
                if ( !stallOpen( *a, s ) )
                    return check( false, "it opens again" );
                if ( worldPost( s.thing ) != post ) /* those who waited went away */
                    break;
            }
        }
        stallClose();
        check( wordless() == memory, "the garrison's memory", 0, int( memoryNow - memory ) );
        Hero & h = me();
        if ( !soldiers( h.army ) )
            h.army[0] = { 0, 10 };
    }

    /* the hero goes there from below; false: there is no way in */
    bool go( const Thing & t, const int dx = 0, const int dy = 1 )
    {
        const Kind & k = map().kind[t.kind];
        int x = -1, y = -1;
        for ( int row = 0; row < 6; ++row )
            for ( int c = 0; c < 8; ++c )
                if ( k.visit[row] >> c & 1 )
                    x = t.x - c, y = t.y - row;
        if ( x + dx < 0 || y + dy < 0 || x + dx >= map().size || y + dy >= map().size )
            return false;
        Hero & h = me();
        h.x = static_cast<uint8_t>( x + dx );
        h.y = static_cast<uint8_t>( y + dy );
        h.z = t.z;
        h.points = h.most = 2000;
        h.steps = h.at = 0;
        h.walking = false;
        worldSleep( false );
        worldLookAround();
        worldClick( x, y, t.z );
        if ( me().steps != 1 )
            return false;
        worldGo();
        for ( int s = 0; s < 60 && me().walking; ++s )
            worldStep( 50 );
        return true;
    }

    /* the guards: won, with the army as it was; what they were */
    int fights( Force * who = nullptr )
    {
        int n = 0;
        while ( const Battle * const b = worldBattle() ) {
            Force none[ARMY], left[ARMY];
            for ( Force & f : none )
                f = { NOBODY, 0 };
            check( soldiers( b->army[1] ) > 0, "whom he fights", b->thing );
            if ( who )
                memcpy( who, b->army[1], sizeof none );
            memcpy( left, me().army, sizeof left );
            worldFought( BATTLE_WON, left, none, 0 );
            ++n;
        }
        return n;
    }

    /* the game's own numbers of the banks: what the program has must be the same */
    void numbers()
    {
        uint32_t n = 0;
        char * const p = reinterpret_cast<char *>( a->pictures.load( "crbanks.txt", n ) );
        std::vector<std::vector<std::string>> rows( 1, std::vector<std::string>( 1 ) );
        for ( uint32_t i = 0; i < n; ++i )
            if ( p[i] == '\n' )
                rows.emplace_back( 1 );
            else if ( p[i] == '\t' )
                rows.back().emplace_back();
            else if ( p[i] != '\r' && p[i] != '"' )
                rows.back().back() += p[i];
        bigFree( p );
        const Map & m = map();
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Kind k = m.kind[t.kind];
            if ( t.z == NOWHERE || ( k.id != 16 && k.id != 84 && k.id != 25 ) )
                continue;
            const int first = 2 + 4 * ( k.id == 16 ? k.sub : k.id == 84 ? 9 : 10 );
            Hero & h = me();
            memset( h.pack, 0, sizeof h.pack );
            memset( h.worn, 0, sizeof h.worn );
            h.packed = 0;
            for ( int c = 1; c < ARMY; ++c )
                h.army[c] = { NOBODY, 0 };
            h.army[0] = { 0, 1000 };
            for ( int & x : all().have )
                x = 1000;
            if ( !go( t ) )
                continue;
            const Hero was = h;
            fights(); /* those who watch the place */
            hear( k.id, false );
            check( !worldBattle(), "he did not want to fight", k.id );
            if ( !go( t ) )
                continue;
            fights();
            check( hear( k.id ) > 0, "the bank asks", k.id );
            const Battle * const b = worldBattle();
            if ( !b ) {
                check( false, "no fight in a bank", k.id );
                continue;
            }
            Force who[ARMY];
            memcpy( who, b->army[1], sizeof who );
            check( b->around, "they stand around him", k.id );
            Fight f;
            FightSide s[2] = { fightSide( h ), {} };
            memcpy( s[1].army, who, sizeof who );
            f.begin( s[0], s[1], b->ground, b->field, b->seed, b->siege, b->around );
            bool used[HEXES] = {};
            for ( int g = 0; g < f.count; ++g )
                for ( const int hex : { int( f.f[g].at ), f.tail( g ) } )
                    if ( hex >= 0 && f.f[g].slot != NO_HEX ) {
                        check( hexField( hex ) && !used[hex] && !f.blocked[hex], "a place in the ring", g, hex );
                        used[hex] = true;
                    }
            /* lost once: those who are left wait */
            const int have[RESOURCES] = { world().have[0], world().have[1], world().have[2], world().have[3], world().have[4], world().have[5], world().have[6] };
            Force left[ARMY], none[ARMY];
            memcpy( left, me().army, sizeof left );
            for ( Force & e : none )
                e = { NOBODY, 0 };
            worldFought( BATTLE_WON, left, none, 0 );
            hear( k.id );
            Stall spare;
            int joined = 0;
            if ( worldStall( spare ) )
                worldPostLeave();
            int level = -1;
            for ( int l = 0; l < 4; ++l ) {
                const auto & row = rows[first + l];
                int sum = 0;
                for ( const int c : { 3, 6, 8, 10 } )
                    sum += atoi( row[c].c_str() );
                /* creatures by their row's names are not looked up: how many there are and what they had tells the level */
                bool right = sum == soldiers( who );
                for ( int res = 0; res < RESOURCES; ++res )
                    right &= world().have[res] - have[res] == atoi( row[13 + res].c_str() );
                int found = 0;
                for ( int c = 22; c < 26; ++c )
                    found += atoi( row[c].c_str() );
                right &= arts( h ) - arts( was ) == found;
                joined = soldiers( h.army ) - soldiers( was.army );
                right &= joined == atoi( row[20].c_str() );
                if ( right )
                    level = l;
            }
            check( level >= 0, "a bank as in the game's table", k.id * 10 + k.sub, soldiers( who ) );
            ++met[k.id];
            if ( go( t ) ) {
                fights();
                const int cheer = h.cheer;
                check( hear( k.id ) == 1 && !worldBattle() && ( k.id != 84 || h.cheer == cheer ), "it is empty then", k.id );
            }
        }
    }

    bool holds( const Grant & g, const Hero & was, const int * had, const int id ) /* what was given is there */
    {
        const Hero & h = me();
        bool good = true;
        const auto want = [&]( const bool right, const char * what, const int x, const int y = 0 ) {
            check( right, what, x, y );
            good &= right;
        };
        want( g.experience <= 0 || h.experience > was.experience, "experience", id, h.experience - was.experience );
        for ( int i = 0; i < 4; ++i )
            want( h.skill[i] == std::min( was.skill[i] + g.primary[i], 99 ), "a primary skill", id, i );
        for ( int i = 0; i < RESOURCES; ++i )
            want( world().have[i] == std::max( 0, had[i] + g.goods[i] ), "resources", i, world().have[i] - had[i] );
        int n = 0;
        for ( const uint16_t x : g.art )
            n += x != 0;
        want( arts( h ) == arts( was ) + n, "artifacts", id, arts( h ) - arts( was ) );
        want( h.mana == std::max( 0, was.mana + g.mana ), "mana", id, h.mana - was.mana );
        want( spells( h ) >= spells( was ), "spells", id );
        for ( const Force & f : g.army )
            if ( f.who != NOBODY )
                want( many( h.army, f.who ) + many( worldPost( 0 ) ? worldPost( 0 ) : h.army, f.who ) >= f.many, "creatures", id, f.who );
        return good;
    }

    const Deed * deedOf( const Thing & t )
    {
        const int n = t.extra == NO_EXTRA ? 0 : map().extra[t.extra].deed;
        return n ? &map().deed[n - 1] : nullptr;
    }

    void ready() /* a hero with room for everything */
    {
        Hero & h = me();
        h.cheer = h.fortune = 0;
        h.blessed = 0;
        h.mana = 10;
        h.book = true;
        memset( h.pack, 0, sizeof h.pack );
        memset( h.worn, 0, sizeof h.worn );
        memset( h.able, 0, sizeof h.able );
        h.packed = 0;
        for ( Force & f : h.army )
            f = { NOBODY, 0 };
        h.army[0] = { 0, 1000 };
        for ( int & n : all().have )
            n = 100000;
    }

    /* a guarded dwelling: he is beaten, and those in the first cells fell; the next one is told who is left and fights with them */
    void homes()
    {
        const Map & m = map();
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const int id = m.kind[t.kind].id;
            if ( t.z == NOWHERE || ( id != 17 && id != 20 ) || t.owner == world().player )
                continue;
            ready();
            hear( id );
            worldPostLeave();
            const Hero kept = me();
            if ( !go( t ) )
                continue;
            fights(); /* those who watch the place */
            hear( id );
            const Battle * const b = worldBattle();
            if ( !b || b->thing != i )
                continue;
            Force half[ARMY], who[ARMY];
            for ( Force & f : half )
                f = { NOBODY, 0 };
            half[3] = { b->army[1][0].who, 7 };
            const int now = world().now;
            worldFought( BATTLE_LOST, half, half, 0 );
            World & v = all();
            memmove( v.list + now + 1, v.list + now, sizeof( Hero ) * ( MOST_HEROES - 1 - now ) );
            v.list[now] = kept;
            ++v.heroes;
            v.now = now;
            hear( id );
            if ( !go( t ) )
                continue;
            check( worldAsks( a->pictures, q ) && strstr( q.text, worldCreature( half[3].who ).plural ) && strchr( q.text, '7' ), "who is left in the dwelling", id, half[3].who );
            worldAnswer( 0 );
            check( fights( who ) == 1 && soldiers( who ) == 7, "those left in the dwelling", id, soldiers( who ) );
            hear( id );
            ++beaten;
        }
        printf( "%d dwellings with guards who won once\n", beaten );
    }

    void deeds()
    {
        const Map & m = map();
        Stall s;
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Kind k = m.kind[t.kind];
            const int id = k.id;
            const bool mine = ( id == 53 || id == 220 ), post = id == 33 || id == 219;
            if ( t.z == NOWHERE || !( id == 6 || id == 10 || id == 26 || post || mine || id == 57 || id == 63 || id == 83 ) )
                continue;
            ready();
            hear( id );
            worldStall( s );
            worldPostLeave();
            Hero was = me();
            int had[RESOURCES];
            memcpy( had, world().have, sizeof had );
            const Deed * const d = deedOf( t );
            if ( id == 26 ) {
                if ( !d || !( d->players >> world().player & 1 ) || t.y + 1 >= m.size )
                    continue;
                Hero & h = me();
                h.x = t.x;
                h.y = static_cast<uint8_t>( t.y + 1 );
                h.z = t.z;
                h.points = h.most = 2000;
                h.steps = h.at = 0;
                worldLookAround();
                worldClick( t.x, std::max( t.y - 1, 0 ), t.z ); /* through it, if there is a way */
                if ( me().steps < 1 || me().path[0].x != t.x || me().path[0].y != t.y )
                    continue;
                worldGo();
                for ( int n = 0; n < 60 && me().walking; ++n )
                    worldStep( 50 );
                was = me();
                was.army[0] = { 0, 1000 };
                if ( me().x != t.x || me().y != t.y ) /* another place was nearer */
                    continue;
                if ( worldBattle() ) { /* a watcher: it goes on after him */
                    Force left[ARMY], none[ARMY];
                    memcpy( left, me().army, sizeof left );
                    for ( Force & f : none )
                        f = { NOBODY, 0 };
                    worldFought( BATTLE_WON, left, none, 0 );
                    if ( worldBattle() || d == nullptr )
                        continue;
                }
                if ( m.kind[t.kind].id != 26 )
                    continue;
                ready();
                worldStall( s );
                continue;
            }
            if ( !go( t ) )
                continue;
            if ( id != 33 && id != 219 )
                fights();
            ++met[id];
            if ( id == 10 ) {
                check( hear( id ) == 1, "the tent" );
                continue;
            }
            if ( id == 57 ) {
                const int n = hear( id );
                check( n && saidAll.find( " of " ) != std::string::npos, "the obelisk", n, i );

                if ( go( t ) ) {
                    fights();
                    hear( id );
                    check( saidAll.find( "already" ) != std::string::npos, "the obelisk again" );
                }
                continue;
            }
            if ( id == 63 ) {
                hear( id );
                Force who[ARMY];
                check( fights( who ) == 1 && many( who, 116 ) == 40 && many( who, 117 ) == 20, "the pyramid's guards" );
                hear( id );
                if ( go( t ) ) {
                    fights();
                    hear( id );
                    check( me().fortune == -2, "the pyramid's curse", me().fortune );
                }
                continue;
            }
            if ( mine ) {
                const bool wild = id == 220 || k.sub == 7;
                if ( wild && t.owner == 255 ) {
                    check( hear( id ) == 1, "the mine asks" );
                    Force who[ARMY], half[ARMY];
                    const Battle * const b = worldBattle();
                    check( b && many( b->army[1], 70 ) >= 100 && many( b->army[1], 70 ) < 200, "the troglodytes" );
                    if ( b ) { /* he flees, and another one finds those who are left */
                        memcpy( half, b->army[1], sizeof half );
                        half[0].many = 7;
                        const Hero kept = me();
                        const int now = world().now;
                        worldFought( BATTLE_LOST, half, half, 0 );
                        World & v = all();
                        memmove( v.list + now + 1, v.list + now, sizeof( Hero ) * ( MOST_HEROES - 1 - now ) );
                        v.list[now] = kept;
                        ++v.heroes;
                        v.now = now;
                    }
                    if ( go( t ) ) {
                        hear( id );
                        check( fights( who ) == 1 && soldiers( who ) == 7, "those who were left", soldiers( who ) );
                        check( hear( id ) == 1, "the mine works again" );
                    }
                    int sum[RESOURCES];
                    worldIncome( sum );
                    int n = 0;
                    for ( const int x : sum )
                        n += x != 0;
                    check( n > 0 && t.amount >= 1 && t.amount <= 7, "what it brings", n, t.amount );
                }
                check( t.owner == world().player, "the mine is his", id );
                if ( go( t ) ) {
                    fights();
                    if ( worldStall( s ) )
                        garrison( s );
                    else
                        check( false, "his mine opens" );
                }
                continue;
            }
            if ( post ) {
                const Extra & e = m.extra[t.extra];
                const auto won = [] {
                    Force left[ARMY], none[ARMY];
                    memcpy( left, me().army, sizeof left );
                    for ( Force & f : none )
                        f = { NOBODY, 0 };
                    worldFought( BATTLE_WON, left, none, 0 );
                };
                const Battle * b = worldBattle();
                for ( int n = 0; b && b->thing != i && n < 9; ++n, b = worldBattle() ) /* those who watch the place */
                    won();
                if ( t.owner != world().player && soldiers( e.army ) ) {
                    check( b && soldiers( b->army[1] ) == soldiers( e.army ) && b->hush == ( k.sub == 1 ), "the garrison's army", id );
                    won();
                }
                fights();
                check( t.owner == world().player && worldStall( s ), "the garrison is his", t.owner, i );
                if ( t.owner == world().player ) {
                    garrison( s );
                    /* and one may go through it */
                    int turn;
                    ready();
                    if ( go( t ) ) {
                        fights();
                        worldStall( s );
                        worldLook( me().x, me().y - 1, me().z, turn );
                    }
                }
                continue;
            }
            if ( id == 6 ) {
                check( hear( id, false ) == 1 && !worldBattle() && t.z != NOWHERE, "the box stays shut" );
                if ( !go( t ) )
                    continue;
                fights();
                was = me();
                memcpy( had, world().have, sizeof had );
                hear( id );
                const bool guards = fights() > 0;
                hear( id );
                check( guards == ( t.extra != NO_EXTRA && soldiers( m.extra[t.extra].army ) > 0 ), "the box's guards" );
                if ( d )
                    holds( d->gives, was, had, id );
                check( t.z == NOWHERE, "the box is gone" );
                if ( worldStall( s ) )
                    garrison( s );
                rises();
                continue;
            }
            /* a seer */
            check( hear( id, false ) >= 1, "the seer speaks" );
            if ( !d || d->errand == NO_ERRAND || ( d->last >= 0 && d->last <= world().day ) )
                continue;
            Hero & h = me();
            switch ( d->errand ) {
            case REACH_LEVEL:
                h.level = static_cast<uint8_t>( std::max<uint32_t>( h.level, d->what ) );
                h.experience = std::max( h.experience, worldExperience( h.level ) );
                break;
            case HAVE_SKILLS:
                for ( int n = 0; n < 4; ++n )
                    h.skill[n] = std::max( h.skill[n], d->wants.primary[n] );
                break;
            case BRING_ARTS:
                for ( const uint16_t x : d->wants.art )
                    if ( x )
                        artGive( h, x );
                break;
            case BRING_ARMY:
                for ( int n = 0; n < ARMY - 1; ++n )
                    h.army[n + 1] = d->wants.army[n];
                break;
            case BRING_GOODS:
                break;
            case BEAT_MONSTER:
                if ( d->target != NO_EXTRA )
                    m.thing[d->target].z = NOWHERE;
                break;
            case BE_HERO:
                h.id = static_cast<uint8_t>( d->what );
                break;
            default:
                continue;
            }
            check( d->errand < BEAT_HERO || d->errand > BEAT_MONSTER || d->target != NO_EXTRA, "whom to beat", i );
            if ( !go( t ) )
                continue;
            fights();
            was = h;
            memcpy( had, world().have, sizeof had );
            Grant g = d->gives;
            for ( int n = 0; n < RESOURCES; ++n )
                g.goods[n] -= d->wants.goods[n];
            const int before = arts( was );
            hear( id );
            int paid = 0;
            for ( const uint16_t x : d->wants.art )
                paid += x != 0;
            Hero then = was;
            check( arts( h ) == before - paid + ( g.art[0] != 0 ), "the artifact is given away", before, arts( h ) );
            for ( const Force & f : d->wants.army )
                check( f.who == NOBODY || many( h.army, f.who ) == many( g.army, f.who ) + many( was.army, f.who ) - f.many, "creatures are given away", f.who, many( h.army, f.who ) );
            memset( g.art, 0, sizeof g.art );
            then.packed = h.packed;
            memcpy( then.worn, h.worn, sizeof h.worn );
            holds( g, then, had, id );
            if ( worldStall( s ) )
                garrison( s );
            rises();
            if ( go( t ) ) {
                fights();
                hear( id );
                check( !q.refusal, "the seer is not at home any more" );
            }
        }
    }

    /* the guards of the border let nobody in before he was in the tent; then the way is free */
    void borders( const bool keys )
    {
        const Map & m = map();
        for ( int i = 0; i < m.things; ++i ) {
            const Thing & t = m.thing[i];
            const Kind k = m.kind[t.kind];
            if ( t.z == NOWHERE || ( k.id != 9 && k.id != 212 && k.id != 215 ) || ( k.id == 215 && !keys ) )
                continue;
            ready();
            bool tent = false;
            for ( int n = 0; n < m.things; ++n )
                tent |= m.kind[m.thing[n].kind].id == 10 && m.kind[m.thing[n].kind].sub == k.sub;
            const bool there = go( t );
            fights();
            ++met[k.id];
            if ( k.id == 212 && keys && met[10] && tent ) {
                if ( there )
                    check( !hear( k.id ) || me().y + 1, "the gate is open", k.sub );
                continue;
            }
            if ( !there )
                continue;
            const int x = me().x, y = me().y;
            hear( k.id );
            if ( !keys ) {
                check( x == me().x && y == me().y && t.z != NOWHERE && asked[k.id], "the border is shut", k.id, k.sub );
                continue;
            }
        }
    }

    /* dig everywhere near, then where it is */
    void treasure()
    {
        ready();
        hear( 36 );
        std::vector<uint8_t> file;
        static std::vector<uint8_t> * to;
        to = &file;
        const auto put = []( const void * p, const uint32_t n ) {
            to->insert( to->end(), static_cast<const uint8_t *>( p ), static_cast<const uint8_t *>( p ) + n );
            return true;
        };
        worldBattle();
        Stall s;
        worldStall( s );
        worldEntered();
        worldMet();
        rises();
        hear( 36 );
        MapHead head = {};
        if ( !worldSave( head, 0, put ) )
            return check( false, "the game is not calm" );
        /* the place is in the game's state: the five bytes after the keys' */
        int gx = -1, gy = -1, gz = -1;
        const char name[4] = { 'S', 'T', 'A', 'T' };
        for ( size_t i = 0; i + 200 < file.size() && gx < 0; ++i )
            if ( !memcmp( file.data() + i, name, 4 ) ) {
                uint32_t each;
                memcpy( &each, file.data() + i + 4, 4 );
                const uint8_t * const end = file.data() + i + 12 + each;
                const uint8_t * const p = end - 4 - 36 - sizeof( Setup ) - 24; /* before the codes' mark, what "random" was, the artifacts that came out already, the end of the game, the persons and what was chosen */
                    if ( p[0] == 13 && p[5] == 1 ) {
                        gx = p[2];
                        gy = p[3];
                        gz = p[4];
                    }
            }
        if ( gx < 0 )
            return check( false, "there is no grail" );
        Hero & h = me();
        const int dig[3][2] = { { gx + 1, gy }, { gx, gy }, { gx, gy } };
        for ( int n = 0; n < 3; ++n ) {
            h.x = static_cast<uint8_t>( dig[n][0] );
            h.y = static_cast<uint8_t>( dig[n][1] );
            h.z = static_cast<uint8_t>( gz );
            h.steps = h.at = 0;
            h.walking = false;
            h.most = 2000;
            h.points = 1500;
            worldLookAround();
            worldDig();
            check( hear( 36 ) == 1 && h.points == 1500, "a whole day for it" );
            h.points = 2000;
            const int had = arts( h );
            viewHero();
            touchAll();
            show();
            worldDig();
            same( "the hole", n );
            save( "hole" + std::to_string( n ) );
            check( hear( 36 ) == 1 && arts( h ) - had == ( n == 1 ), "the grail", n, arts( h ) - had );
        }
        for ( int i = 0; i < worldTowns(); ++i ) {
            const Town & t = worldTown( i );
            const int income = worldTownIncome( t ), growth = worldGrowth( t, 0 );
            if ( t.y + 1 >= map().size )
                continue;
            for ( Force & f : const_cast<Town &>( t ).guard )
                f = { NOBODY, 0 };
            h.x = t.x;
            h.y = static_cast<uint8_t>( t.y + 1 );
            h.z = t.z;
            h.points = 2000;
            h.steps = h.at = 0;
            h.walking = false;
            worldLookAround();
            worldClick( t.x, t.y, t.z );
            worldGo();
            for ( int n = 0; n < 60 && me().walking; ++n )
                worldStep( 50 );
            fights();
            if ( h.x != t.x || h.y != t.y )
                continue;
            const int had = arts( h );
            check( hear( 36 ) >= 1, "the grail is offered to the town" );
            check( arts( h ) == had - 1 && worldTownIncome( t ) == income + 5000 && ( worldGrowth( t, 0 ) > growth || !growth ), "the grail's building", worldTownIncome( t ), growth );
            break;
        }
        worldEntered();
    }

    void days()
    {
        const Map & m = map();
        int homeless = 0;
        for ( int day = 0; day < 60; ++day ) {
            Stall s;
            worldBattle();
            worldStall( s );
            worldPostLeave();
            worldEntered();
            worldMet();
            hear( 0 );
            for ( int & n : all().have )
                n = 50000;
            worldEndTurn();
            alone();
            int sum[RESOURCES], want = 0;
            worldIncome( sum );
            bool towns = false;
            for ( int e = 0; e < m.dates; ++e ) {
                const Dated & d = m.dated[e];
                const int now = world().day;
                if ( !( now == d.first || ( now > d.first && d.every && ( now - d.first ) % d.every == 0 ) ) )
                    continue;
                if ( d.town == NO_EXTRA ) {
                    if ( !( d.players >> world().player & 1 ) || !d.human )
                        continue;
                    bool any = d.text != 0;
                    for ( int n = 0; n < RESOURCES; ++n ) {
                        sum[n] += d.goods[n];
                        any |= d.goods[n] != 0;
                    }
                    want += any;
                }
                else
                    for ( int i = 0; i < worldTowns(); ++i )
                        towns |= m.thing[worldTown( i ).thing].extra == d.town && worldTown( i ).owner == world().player;
            }
            for ( int n = 0; n < RESOURCES && !towns; ++n )
                check( world().have[n] == std::max( 0, 50000 + sum[n] ), "the day's resources", world().day, world().have[n] - 50000 - sum[n] );
            bool home = false;
            for ( int i = 0; i < worldTowns(); ++i )
                home |= worldTown( i ).owner == world().player;
            if ( !home && ++homeless < 7 ) /* how many days he has */
                ++want;
            want += world().day % 7 == 0; /* the astrologers */
            const int heard = hear( 0 );
            check( towns ? heard >= std::min( want, 8 ) : heard == std::min( want, 9 ), "the day's events", heard, want );
        }
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 4 )
        return printf( "h3deeds DATA-DIR MAP OUT-DIR\n" ), 1;
    where = argv[3];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    static Archives archives;
    a = &archives;
    if ( !archives.open( argv[1] ) || !swapOpen( ( where + "/swap.bin" ).c_str(), archives.sprites ) || !textLoad( archives.pictures ) || !screenLoad( archives, ADVENTURE, argv[2], true )
         || !cacheSize( 2048 * 1024 ) )
        return printf( "%s\n", lastError ), 1;
    for ( int i = 0; i < map().kinds; ++i )
        if ( map().kind[i].id == 26 && map().kind[i].sprite )
            printf( "WRONG: an event is seen on the map\n" ), ++bad;
    savages();
    if ( !worldPlays() )
        return printf( "nobody to play for\n0 wrong\n" ), 0;
    hear( 0 );
    days();
    borders( false );
    numbers();
    deeds();
    borders( true );
    treasure();
    homes();
    printf( "said:" );
    for ( const auto & n : asked )
        printf( " %d:%d", n.first, n.second );
    printf( "\nmet:" );
    for ( const auto & n : met )
        printf( " %d:%d", n.first, n.second );
    printf( "\nthe longest text %zu\n%d wrong\n", longest, bad );
    return bad != 0;
}
