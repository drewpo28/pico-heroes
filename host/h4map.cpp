/*
 * pico-heroes - Heroes IV on the PC: reads maps, and draws them.
 *   h4map DATA MAP...                       every map is read to its last byte
 *   h4map DATA MAP -view OUT.ppm X Y - - LEVEL [RING KB]     the board's screen at X Y of the map's picture; X -1: its middle, -2: the first army and a way from it, -3: a random town
 *   h4map DATA MAP -all OUT.ppm DIVISOR LEVEL                the whole map, made smaller
 *   h4map DATA MAP -walk STEPS SEED                          scrolled at random, against pictures drawn anew
 *   h4map DATA MAP -visit SEED [FOLDER]                      each place of the map is visited, against pictures drawn anew; a picture of each kind
 *   h4map DATA MAP -near KIND[:SORT] FILE NAME [NTH]         a game saved into FILE, the map called NAME in it, where the player's first army stands beside such a place (the NTH of them): for a board, where it is far to walk
 *   h4map DATA MAP -army DAYS SEED [OUT.ppm]                 armies are sent about for so many days, against pictures drawn anew
 *   h4map DATA MAP -skills HEROES SEED [FOLDER]              heroes rise to the last level; the window where a skill is chosen, against pictures drawn anew
 *   h4map DATA MAP -lessons VISITS SEED [FOLDER]             heroes are taught at the map's schools, altars and towns, against pictures drawn anew
 *   h4map DATA MAP -joins MEETINGS SEED [FOLDER]             who is charmed or bribed before a battle, and its window
 *   h4map DATA - -town OUT.ppm TYPE GROUND [OUT2.ppm]        a town with all its buildings
 *   h4map DATA - -layer GROUP NAME...                        the parts of a group of layers: where each named one is
 * The unpacked pictures go to the file PACK (build-host/h4pack.bin); OWNMB: how large that of the figures is.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <dirent.h>
#include <sys/stat.h>
#include "../src/heroes4/core/atlas.h"
#include "../src/heroes4/core/begin.h"
#include "../src/heroes4/core/first.h"
#include "../src/heroes4/core/front.h"
#include "../src/heroes4/core/loading.h"
#include "../src/heroes4/core/options.h"
#include "../src/heroes4/core/board.h"
#include "../src/heroes4/core/arena.h"
#include "../src/heroes4/core/book.h"
#include "../src/heroes4/core/hint.h"
#include "../src/heroes4/core/files.h"
#include "../src/heroes4/core/h4.h"
#include "../src/heroes4/core/sound.h"
#include "../src/heroes4/core/lesson.h"
#include "../src/heroes4/core/sheet.h"
#include "../src/heroes4/core/figure.h"
#include "../src/heroes4/core/film.h"
#include "../src/heroes4/core/muster.h"
#include "../src/heroes4/core/realm.h"
#include "../src/heroes4/core/renown.h"
#include "../src/heroes4/core/smith.h"
#include "../src/heroes4/core/yard.h"
#include "../src/heroes4/core/script.h"
#include "../src/heroes4/core/save.h"
#include "../src/heroes4/core/campaign.h"
#include "../src/heroes4/core/trail.h"
#include "../src/heroes4/core/skills.h"
#include "../src/heroes4/core/window.h"
#include "platform.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <string>
#include <map>
#include <set>
#include <vector>

namespace
{
    double now()
    {
        return std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now().time_since_epoch() ).count();
    }
    void save( const char * name, const std::vector<uint8_t> & rgb, const int w, const int h )
    {
        FILE * const f = fopen( name, "wb" );
        if ( !f )
            return;
        fprintf( f, "P6\n%d %d\n255\n", w, h );
        fwrite( rgb.data(), 1, rgb.size(), f );
        fclose( f );
    }
    void split( const uint16_t p, int * c )
    {
        c[0] = ( p >> 11 ) * 255 / 31;
        c[1] = ( p >> 5 & 63 ) * 255 / 63;
        c[2] = ( p & 31 ) * 255 / 31;
    }
}

/* the bytes of all scripts are gone through once: do they end where they should, and which words there are */
namespace
{
    uint32_t wordsOf[3][64], eventsOf[8], questsAll, longest, longs;
    std::vector<std::pair<char, uint32_t>> namesWanted;
    struct Walk
    {
        const h4::Map & m;
        const uint8_t * p;
        bool ok;
        uint32_t get( const int n )
        {
            uint32_t v = 0;
            if ( p + n > m.code + m.codes )
                return ok = false, 0;
            for ( int i = 0; i < n; ++i )
                v |= static_cast<uint32_t>( *p++ ) << 8 * i;
            return v;
        }
        void text()
        {
            const uint32_t n = get( 2 );
            longest = std::max( longest, n );
            longs += n > 999;
            p += n;
            ok = ok && !get( 1 );
        }
        void tree( const int kind )
        {
            using namespace h4::script;
            const Grammar * const list[3] = { ACTIONS, CONDITIONS, NUMBERS };
            const int all[3] = { ACTS, IFS, NUMBERS_ };
            const int is = static_cast<int>( get( 1 ) );
            if ( !ok || is >= all[kind] ) {
                ok = false;
                return;
            }
            ++wordsOf[kind][is];
            if ( const char who = !kind && is == GOSUB ? 'e' : !kind && is == DETONATE ? 'd' : kind != 1 ? 0 : is == HAS_HERO || is == IS_DEAD || is == IS_IMPRISONED || is == OWNS_HERO ? 'h' : is == OWNS_TOWN ? 't' : 0 )
                if ( Walk w{ m, p, true }; who )
                    namesWanted.push_back( { who, ( is == HAS_HERO || is == OWNS_HERO || is == OWNS_TOWN ) && kind == 1 ? ( w.get( 1 ), w.get( 4 ) ) : w.get( 4 ) } );
            for ( const char * c = list[kind][is].has; *c && ok; ++c )
                switch ( *c ) {
                case '1': case 'p': get( 1 ); break;
                case '2': case 'h': case 'k': case 'z': get( 2 ); break;
                case '4': case 's': case 'a': get( 4 ); break;
                case 't': text(); break;
                case 'm': p += 28; break;
                case 'A': p += 4 * get( 2 ); break;
                case 'c': ok = get( 2 ) < m.bands && ok; break;
                case 'B': tree( 1 ); break;
                case 'N': tree( 2 ); break;
                default: {
                    const uint32_t n = get( 4 );
                    const uint8_t * const end = p + n;
                    for ( uint32_t k = *c == 'X' ? 1 : get( 2 ); k-- && ok; )
                        tree( 0 );
                    ok = ok && p == end;
                }
                }
        }
    };
    bool scriptsWalk( const h4::Map & m )
    {
        const auto wrong = [&]( const char * const what, const uint32_t i ) {
            printf( "WRONG: %s %u\n", what, i );
            return false;
        };
        for ( uint32_t i = 0; i < m.events; ++i ) {
            const h4::Event & e = m.event[i];
            Walk w{ m, m.code + e.at, true };
            if ( e.at )
                w.tree( 0 );
            if ( e.head ) {
                w.p = m.code + e.head;
                w.text();
                w.p += 28;
            }
            if ( !w.ok || w.p > m.code + m.codes || ( e.hero != h4::NONE && e.hero >= m.heroes ) || ( e.of != h4::Event::ALL && !( e.of >> 31 ) /* an army of World's by now */ && e.of >= m.things ) )
                return wrong( "event", i );
            ++eventsOf[e.kind];
        }
        for ( uint32_t i = 0; i < m.quests; ++i ) {
            const h4::Quest & q = m.quest[i];
            for ( const uint32_t t : { q.name, q.log, q.offer, q.still, q.question, q.over } )
                if ( Walk w{ m, m.code + t, true }; t && ( w.text(), !w.ok ) )
                    return wrong( "a text of quest", i );
            for ( const uint32_t t : { q.visit, q.done } )
                if ( Walk w{ m, m.code + t, true }; t && ( w.tree( 0 ), !w.ok ) )
                    return wrong( "a script of quest", i );
            if ( Walk w{ m, m.code + q.asks, true }; w.tree( 1 ), !w.ok )
                return wrong( "the condition of quest", i );
        }
        questsAll += m.quests;
        printf( "    scripts %u KB, events %u, quests %u\n", m.codes >> 10, m.events, m.quests );
        return true;
    }
    void scriptsTell()
    {
        static const char * const KIND[8] = { "dawn", "called", "steady", "placed", "begins", "loses", "wins", "enters" };
        for ( int i = 0; i < 8; ++i )
            printf( "%s %u, ", KIND[i], eventsOf[i] );
        printf( "quests %u; the longest text %u, over 999: %u\n", questsAll, longest, longs );
        for ( int k = 0; k < 3; ++k ) {
            const h4::script::Grammar * const list[3] = { h4::script::ACTIONS, h4::script::CONDITIONS, h4::script::NUMBERS };
            const int all[3] = { h4::script::ACTS, h4::script::IFS, h4::script::NUMBERS_ };
            for ( int i = 0; i < all[k]; ++i )
                printf( "%s %u, ", list[k][i].word, wordsOf[k][i] );
            printf( "\n" );
        }
    }
}

/* what is chosen before the game: LEVEL=0..4, MAN=a colour, KINDS=six digits of towns, 9: by lot, ROAMS=1 */
static h4::Setup asked()
{
    h4::Setup how;
    if ( const char * const s = getenv( "LEVEL" ) )
        how.level = static_cast<uint8_t>( atoi( s ) );
    if ( const char * const s = getenv( "MAN" ) )
        how.man = static_cast<uint8_t>( atoi( s ) );
    if ( const char * const s = getenv( "KINDS" ) )
        for ( int i = 0; i < h4::PLAYERS && s[i]; ++i )
            how.kind[i] = s[i] == '9' ? 255 : static_cast<uint8_t>( s[i] - '0' );
    how.roams = getenv( "ROAMS" ) != nullptr;
    if ( const char * const s = getenv( "PERSONS" ) ) /* bits of the colours persons play by turns */
        how.persons = static_cast<uint8_t>( atoi( s ) );
    return how;
}

/* a map of a campaign: those before it are won at once, one after another */
/* the hints over a window without a map: each has its words; TIPS: they are listed */
template <class W> static int tipped( const h4::Store & store, const W & window )
{
    static std::set<std::string> known;
    static int calls;
    int wrong = 0;
    if ( ++calls > 60 )
        return 0;
    for ( int y = 0; y < 480; y += 6 )
        for ( int x = 0; x < 640; x += 6 )
            if ( const h4::Tip is = window.tip( x, y ); is.item || is.name || is.skill >= 0 ) {
                const std::string name = is.item ? std::string( is.window ) + "/" + is.item : is.skill >= 0 ? "skill/" + std::to_string( is.skill * 10 + is.well ) : std::string( "/" ) + is.name;
                for ( const bool held : { false, true } ) {
                    char s[1000];
                    if ( ( held && is.yellow ) || !known.insert( name + ( held ? " held" : "" ) ).second )
                        continue;
                    if ( !h4::tell( store, is, held, s, sizeof s ) )
                        printf( "WRONG: no hint for %s\n", name.c_str() ), ++wrong;
                    else if ( getenv( "TIPS" ) )
                        printf( "tip %s: %s\n", name.c_str(), s );
                }
            }
    return wrong;
}
/* the same of a window that finds its words itself. TIPS: with their places */
template <class W> static int heard( const char * const name, W & window )
{
    static std::set<std::string> known;
    int wrong = 0;
    static int calls;
    if ( ++calls > 60 || calls % 3 != 1 )
        return 0;
    for ( int y = 0; y < 480; y += 14 )
        for ( int x = 0; x < 640; x += 14 ) {
            char s[2][1000];
            for ( const bool held : { false, true } )
                window.hint( x, y, held, s[held], sizeof s[held] );
            if ( ( s[0][0] || s[1][0] ) && known.insert( std::string( s[0] ) + s[1] ).second && getenv( "TIPS" ) )
                printf( "%s %d, %d: %s | %s\n", name, x, y, s[0], s[1] );
            if ( strchr( s[0], '%' ) || strstr( s[1], "%s" ) )
                printf( "WRONG: a hint tells %s\n", s[0] ), ++wrong;
        }
    return wrong;
}
static bool travelled( const h4::Store & store, const int tour, const int number, h4::Journey & j )
{
    if ( tour >= h4::TOURS )
        return true;
    j.told.tour = static_cast<uint8_t>( tour );
    h4::Tour t;
    if ( !t.open( tour ) )
        return false;
    for ( int k = 0; k < t.needed; ++k ) { /* what other campaigns left: the last map of each */
        int is = -1;
        for ( int o = 0; o < h4::TOURS && is < 0; ++o )
            if ( h4::Tour a; a.open( o ) && !strcmp( a.name, t.needs[k] ) )
                is = o;
        h4::Tour a;
        h4::Journey other;
        if ( is < 0 || is == tour || !a.open( is ) || !travelled( store, is, a.maps, other ) || !j.came.add( other.came ) ) {
            printf( "%s needs %s\n", t.name, t.needs[k] );
            return false;
        }
    }
    for ( int i = 0; i < number; ++i ) {
        char name[8];
        h4::tourMap( tour, i, name, sizeof name );
        h4::Map m;
        h4::World w;
        w.travels( &j );
        j.told.map = static_cast<uint8_t>( i );
        if ( !m.open( name ) || !w.open( m, store, m.seed ) || !w.departs() )
            return false;
        w.close();
        m.close();
        j.came.settles();
    }
    j.told.map = static_cast<uint8_t>( number );
    return true;
}

int main( int argc, char ** argv )
{
    if ( argc < 3 )
        return printf( "h4map DATA MAP... | MAP -view.. -all.. -walk.. | - -town..\n" ), 2;
    h4::Store store;
    double t = now();
    if ( !store.open( argv[1] ) )
        return printf( "archives: %s\n", h4::lastError ), 1;
    h4::campaignsAt( &store );
    printf( "archives: %u files, list %zu KB, %.0f ms\n", store.count(), memoryNow >> 10, now() - t );
    if ( !getenv( "MUTE" ) && !h4::soundOpen( store ) ) /* it is there in each game: its memory, and what is asked for */
        return printf( "sound: %s\n", h4::lastError ), 1;
    const size_t before = memoryNow;

    if ( !strcmp( argv[2], "-tours" ) ) { /* DATA -tours: all the campaigns, each map won at once: who is asked for, who comes, and what he brings */
        int wrong = 0, asked_ = 0, came = 0, named = 0, relics = 0, capped = 0;
        for ( int tour = argc > 3 ? atoi( argv[3] ) : 0; tour < ( argc > 3 ? atoi( argv[3] ) + 1 : h4::TOURS ); ++tour ) {
            h4::Tour t;
            h4::Journey j;
            if ( !t.open( tour ) || !travelled( store, tour, 0, j ) ) {
                printf( "WRONG: campaign %d: %s\n", tour, h4::lastError ), ++wrong;
                continue;
            }
            printf( "%2d %s: %d maps, needs %d%s%s\n", tour, t.name, t.maps, t.needed, t.goesOn ? ", goes on" : "", t.chooses ? ", one chooses" : "" );
            for ( int i = 0; i < t.maps; ++i ) {
                char name[8];
                h4::tourMap( tour, i, name, sizeof name );
                h4::Map m;
                h4::World w;
                w.travels( &j );
                j.told.map = static_cast<uint8_t>( i );
                const uint32_t waited = j.came.heroes, bags = j.came.gifts;
                if ( !m.open( name ) || !w.open( m, store, m.seed ) ) {
                    printf( "WRONG: %s: %s\n", name, h4::lastError ), ++wrong;
                    break;
                }
                uint32_t here = 0;
                printf( "   %s %s: %u places, %u wait;", name, m.name, m.guests, waited );
                for ( uint32_t k = 0; k < m.guests; ++k ) {
                    const h4::Map::Guest & g = m.guest[k];
                    const h4::Hero & h = m.hero[g.hero];
                    ++asked_;
                    const bool is = w.playerOf( g.hero ) != h4::NOBODY || h.name[0];
                    here += is;
                    named += g.name[0] != 0;
                    if ( !is ) {
                        printf( " (%s, %d)", g.name[0] ? g.name : "any", m.thing[g.thing].owner );
                        continue;
                    }
                    printf( " %s of %d, level %d;", h.name, w.playerOf( g.hero ), w.deeds( g.hero ).level );
                    const h4::Carried * c = nullptr;
                    for ( uint32_t n = 0; n < j.came.heroes && !c; ++n )
                        if ( !memcmp( j.came.hero[n].hero.name, h.name, sizeof h.name ) && !memcmp( j.came.hero[n].hero.skill, h.skill, sizeof h.skill ) && j.came.hero[n].deeds.experience == w.deeds( g.hero ).experience )
                            c = &j.came.hero[n];
                    if ( !c || memcmp( c->deeds.known, w.deeds( g.hero ).known, sizeof c->deeds.known ) || c->hero.face != h.face || c->deeds.more != w.deeds( g.hero ).more || w.deeds( g.hero ).points != w.mostPoints( g.hero ) || w.deeds( g.hero ).dead || w.deeds( g.hero ).hurt )
                        printf( "WRONG: this one is not as he was; " ), ++wrong;
                }
                if ( here + j.rest.heroes != waited )
                    printf( "WRONG: %u came, %u still wait; ", here, j.rest.heroes ), ++wrong;
                came += static_cast<int>( here );
                uint32_t brought = 0;
                for ( uint32_t k = 0; k < w.relics(); ++k )
                    brought += 1;
                printf( " %u of %u artifacts still wait, %u in the game", j.rest.gifts, bags, brought );
                relics += static_cast<int>( bags - j.rest.gifts );
                for ( int p = 0; p < h4::PLAYERS; ++p )
                    if ( m.highest[p] ) {
                        capped += 1;
                        if ( p == w.me )
                            printf( ", up to level %d", m.highest[p] );
                    }
                printf( "\n" );
                if ( getenv( "SETS" ) && m.goods )
                    for ( const bool out_ : { false, true } ) {
                        printf( "      %s:", out_ ? "go on" : "come" );
                        for ( uint32_t n = 0; n < 256; ++n )
                            if ( ( out_ ? m.goods->out : m.goods->in )[n >> 3] >> ( n & 7 ) & 1 ) {
                                char called[64];
                                const int is = w.relicNumbered( n, 5 );
                                w.nameOf( is, false, called, sizeof called );
                                printf( " %s,", is < 0 ? "?" : called );
                            }
                        printf( "\n" );
                    }
                /* they learn a little and find something of what goes on */
                for ( uint32_t k = 0; k < m.heroes; ++k )
                    if ( w.playerOf( static_cast<int>( k ) ) == w.me )
                        w.raise( static_cast<int>( k ), 3000, false );
                for ( uint32_t n = 0, given = 0; n < 256 && given < 2 && m.goods; ++n )
                    if ( m.goods->out[n >> 3] >> ( n & 7 ) & 1 )
                        if ( const int is = w.relicNumbered( n, 5 ); is >= 0 )
                            for ( int a = 0; a < w.armies(); ++a )
                                if ( w.army( a ).there && w.army( a ).owner == w.me ) {
                                    w.hand( is, static_cast<uint16_t>( a ) );
                                    ++given;
                                    break;
                                }
                if ( !w.departs() )
                    printf( "WRONG: %s\n", h4::lastError ), ++wrong;
                w.close();
                m.close();
                j.came.settles();
            }
            /* what it leaves, to a file and back */
            static FILE * out;
            const std::string file = std::string( getenv( "PACK" ) ? getenv( "PACK" ) : "build-host/won" ) + ".won";
            out = fopen( file.c_str(), "w+b" );
            const uint32_t n = h4::legacySave( +[]( const uint32_t at, const void * p, const uint32_t bytes ) { return !fseek( out, at, SEEK_SET ) && fwrite( p, 1, bytes, out ) == bytes; }, j.came );
            fclose( out );
            h4::Pool back;
            if ( !n || !h4::legacyLoad( file.c_str(), back ) || back.heroes != j.came.heroes || back.gifts != j.came.gifts || ( back.heroes && memcmp( static_cast<void *>( back.hero ), j.came.hero, back.heroes * sizeof( h4::Carried ) ) ) || ( back.gifts && memcmp( static_cast<void *>( back.gift ), j.came.gift, back.gifts * sizeof( h4::Gift ) ) ) )
                printf( "WRONG: what is left does not come back: %s\n", h4::lastError ), ++wrong;
            back.clear();
            remove( file.c_str() );
        }
        printf( "%d places, %d of them by name, %d came, %d artifacts, %d limits\n%d wrong\n", asked_, named, came, relics, capped, wrong );
        return wrong != 0;
    }

    if ( argc < 5 || argv[3][0] != '-' ) {
        int wrong = 0;
        size_t most = 0, mostKept = 0;
        for ( int i = 2; i < argc; ++i ) {
            h4::Map m;
            memoryPeak = memoryNow;
            t = now();
            const char * const slash = strrchr( argv[i], '/' );
            const char * const file = slash ? slash + 1 : argv[i];
            if ( !m.open( argv[i] ) ) {
                printf( "%-44s WRONG: %s\n", file, h4::lastError );
                ++wrong;
                continue;
            }
            { /* the beginning of the file alone says the same */
                static h4::MapWords words;
                h4::MapHead h;
                const bool is = h.open( argv[i], &words );
                if ( !is || h.maps != m.maps || memcmp( h.team, m.team, sizeof h.team ) || strcmp( h.name, m.name ) || h.size != m.size || h.playing != m.playing || h.human != m.human || h.seed != m.seed )
                    printf( "WRONG: its head: %s\n", is ? "another one" : h4::lastError ), ++wrong;
                printf( "    level %d, playing %02x, human %02x, towns", h.level, h.playing, h.human );
                for ( int p = 0; p < h4::PLAYERS; ++p )
                    if ( h.playing >> p & 1 )
                        printf( " %d:%02x/%d", p, h.kinds[p], h.team[p] );
                printf( ", usual %d, many %d, needs %d, %zu + %zu + %zu letters\n", h.usual, h.many, h.addition, strlen( words.about ), strlen( words.wins ), strlen( words.loses ) );
            }
            uint32_t missing = 0;
            for ( uint32_t k = 0; k < m.models; ++k )
                missing += !store.find( m.model[k] );
            most = std::max( most, memoryPeak - before );
            mostKept = std::max( mostKept, memoryNow - before );
            printf( "%-44s v%d %dx%dx%d, maps %d, %u KB, things %u, pictures %u (%u missing), reaches %u, memory %zu, at most %zu KB, %.0f ms\n", file, m.version, m.size, m.size, m.levels, m.maps, m.unpacked >> 10,
                    m.things, m.models, missing, m.reaches, ( memoryNow - before ) >> 10, ( memoryPeak - before ) >> 10, now() - t );
            if ( !scriptsWalk( m ) )
                ++wrong;
            m.close();
            if ( memoryNow != before )
                printf( "it keeps memory\n" ), ++wrong;
        }
        scriptsTell();
        printf( "%d maps, %d wrong; memory at most %zu KB, kept %zu KB\n", argc - 2, wrong, most >> 10, mostKept >> 10 );
        return wrong ? 1 : 0;
    }

    /* as on the board: 8 MB less what the firmware has for itself */
    memoryBoard();
    static uint8_t screen[h4::SHOW_W * h4::SHOW_H], again[sizeof screen];
    static uint16_t canvas[h4::CANVAS];
    int wrong = 0;
    const auto number = [&]( const int i, const int other ) { return i < argc ? atoi( argv[i] ) : other; };
    const auto picture = [&]( const char * const name ) {
        std::vector<uint8_t> rgb( sizeof screen * 3 );
        for ( size_t i = 0; i < sizeof screen; ++i )
            memcpy( &rgb[i * 3], h3::palette[screen[i]], 3 );
        save( name, rgb, h4::SHOW_W, h4::SHOW_H );
    };
    h4::Pack pack;
    const char * const file = getenv( "PACK" ) ? getenv( "PACK" ) : "build-host/h4pack.bin";
    if ( !pack.open( file, store ) )
        return printf( "pack: %s\n", h4::lastError ), 1;

    static h4::Font prose;
    if ( !prose.open( store, "font.prose_antique.14" ) || !h4::Notice::prepare( pack ) || !h4::Panel::prepare( pack ) || ( getenv( "TOWNS" ) && !h4::TownScreen::prepare( pack ) ) || ( ( !strcmp( argv[3], "-visit" ) || !strcmp( argv[3], "-events" ) ) && !h4::Deal::prepare( pack ) ) || ( !strcmp( argv[3], "-arena" ) && !h4::Arena::prepare( pack ) ) || ( !strcmp( argv[3], "-book" ) && !h4::Book::prepare( pack ) ) || ( !strcmp( argv[3], "-atlas" ) && !h4::Atlas::prepare( pack ) ) || ( !strcmp( argv[3], "-options" ) && !h4::Options::prepare( pack ) ) || ( !strcmp( argv[3], "-skills" ) && !h4::Choice::prepare( pack ) ) || ( ( !strcmp( argv[3], "-lessons" ) || !strcmp( argv[3], "-joins" ) ) && !h4::Lesson::prepare( pack ) ) || ( !strcmp( argv[3], "-charms" ) && ( !h4::Sheet::prepare( pack ) || !h4::Deal::prepare( pack ) ) ) || ( !strcmp( argv[3], "-shops" ) && !h4::Smith::prepare( pack ) ) || ( ( !strcmp( argv[3], "-caravans" ) || !strcmp( argv[3], "-posts" ) ) && ( !h4::Yard::prepare( pack ) || !h4::Deal::prepare( pack ) ) ) || ( !strcmp( argv[3], "-realm" ) && !h4::Realm::prepare( pack ) ) || ( !strcmp( argv[3], "-renown" ) && !h4::Renown::prepare( pack ) ) || ( !strcmp( argv[3], "-muster" ) && ( !h4::Muster::prepare( pack ) || !h4::Deal::prepare( pack ) ) ) || ( !strcmp( argv[3], "-files" ) && ( !h4::Files::prepare( pack ) || !h4::Scroll::prepare( pack ) ) ) )
        return printf( "windows: %s\n", h4::lastError ), 1;
    if ( getenv( "STRIP" ) ) { /* the line of figures is there, too */
        static const char * const NAME[h4::Strip::CELLS] = { "FPS", "Processor", "Picture", "Memory", "Card", "" }, * const VALUE[] = { "60", "35%", "12%", "7.1 MB", "2041 KB", "12:30" };
        h4::strip.font = &prose;
        for ( int i = 0; i < h4::Strip::CELLS; ++i )
            h4::strip.name[i] = NAME[i], snprintf( h4::strip.value[i], sizeof h4::strip.value[i], "%s", VALUE[i] );
    }
    /* the small windows about what the pointer is on: every so often; HINTS: a folder for their pictures */
    int hints = 0;
    const auto hinted = [&]( const auto & tells, const auto & draws, const int x, const int y, h4::View * const over = nullptr /* the map: it gives way */ ) {
        static int calls;
        static uint8_t under[sizeof screen];
        static std::set<std::string> told;
        if ( ++calls % 3 )
            return;
        for ( const bool held : { false, true } ) {
            char s[1000];
            memset( s, 'x', sizeof s );
            tells( held, s, static_cast<uint32_t>( sizeof s ) );
            if ( !memchr( s, 0, sizeof s ) )
                printf( "WRONG: a hint without an end\n" ), ++wrong;
            else if ( s[0] ) {
                for ( const char * p = s; ( p = strchr( p, '%' ) ) != nullptr; )
                    if ( isalpha( static_cast<unsigned char>( *++p ) ) )
                        printf( "WRONG: a hint tells %s\n", s ), ++wrong;
                draws();
                memcpy( under, screen, sizeof screen );
                const size_t before = memoryNow - ( over ? over->holds() : 0 ); /* a place may have taken a ground more meanwhile */
                h4::Hint hint;
                bool is;
                size_t gave = 0;
                while ( !( is = hint.open( prose, s, x, y, screen, canvas, held ? &pack : nullptr ) ) && over ) {
                    const size_t had = memoryNow;
                    if ( !over->yield( 1 ) )
                        break;
                    gave += had - memoryNow;
                }
                if ( !is ) {
                    printf( "WRONG: no window for a hint: %s\n", h4::lastError ), ++wrong;
                    continue;
                }
                ++hints;
                static uint8_t with[sizeof screen];
                memcpy( with, screen, sizeof screen );
                if ( getenv( "HINTS" ) && told.insert( s ).second && told.size() < 400 ) {
                    printf( "hint %zu%s: %s\n", told.size(), held ? " held" : "", s );
                    if ( told.size() % 5 == 1 )
                        picture( ( std::string( getenv( "HINTS" ) ) + "/h" + std::to_string( told.size() / 5 ) + ".ppm" ).c_str() );
                }
                draws();
                if ( memcmp( with, screen, sizeof screen ) )
                    printf( "WRONG: what is drawn goes over a hint\n" ), ++wrong;
                hint.close();
                if ( memcmp( under, screen, sizeof screen ) || ( !gave && memoryNow - ( over ? over->holds() : 0 ) > before ) )
                    printf( "WRONG: a hint leaves something: %d, %zd, gave %zu, held %d\n", memcmp( under, screen, sizeof screen ) != 0, static_cast<ssize_t>( memoryNow - ( over ? over->holds() : 0 ) - before ), gave, held ), ++wrong;
            }
        }
    };
    static h4::Pack living; /* the figures in the windows */
    for ( const char * const mode : { "-muster", "-town", "-events", "-visit", "-caravans", "-charms", "-skills" } )
        if ( !strcmp( argv[3], mode ) ) {
            if ( !living.open( ( std::string( file ) + ".own" ).c_str(), store, 192u << 20 ) )
                return printf( "%s\n", h4::lastError ), 1;
            h4::figures = &living;
        }
    if ( !strcmp( argv[3], "-town" ) ) { /* -town OUT TYPE GROUND */
        const size_t mine = memoryNow;
        h4::TownScreen town;
        memoryPeak = memoryNow;
        t = now();
        if ( !town.open( pack, number( 5, 0 ), number( 6, 1 ), "Somewhere", screen, canvas ) )
            return printf( "town: %s\n", h4::lastError ), 1;
        printf( "town: %.0f ms, new in the file %u, %zu KB, %zu KB at most\n", now() - t, pack.made, ( memoryNow - mine ) >> 10, ( memoryPeak - mine ) >> 10 );
        h3::paletteBegin();
        town.all();
        h3::paletteEnd( true );
        t = now();
        town.all();
        printf( "palette %.1f dB, a picture in %.1f ms\n", h3::palettePsnr(), now() - t );
        picture( argv[4] );
        /* what moves and what is pointed at, against a picture drawn anew */
        for ( int i = 1; i < 60; ++i ) {
            town.step( i * 97, 1000000 );
            if ( i % 3 == 0 )
                town.point( i * 131 % 640, i * 71 % 320 );
            memcpy( again, screen, sizeof screen );
            if ( i % 10 == 0 ) {
                town.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    ++wrong;
            }
        }
        if ( argc > 7 )
            picture( argv[7] );
        town.close();
        if ( memoryNow != mine + 131072 + 16 ) /* the palette's */
            printf( "it keeps memory: %zu\n", memoryNow - mine - 131088 ), ++wrong;
        printf( "%d wrong\n", wrong );
        return wrong;
    }

    if ( !strcmp( argv[3], "-layer" ) ) { /* - -layer GROUP NAME...: where the parts of a group of layers are, 4/5 as large */
        h4::Head * const h = pack.group( argv[4], 4, 5 );
        if ( !h )
            return printf( "layer: %s\n", h4::lastError ), 1;
        printf( "%s: %d parts, %d,%d-%d,%d\n", argv[4], h->refs, h->x0, h->y0, h->x1, h->y1 );
        for ( int i = 0; i < h->refs; ++i ) {
            const h4::Ref & r = h->ref()[i];
            const char * is = "?";
            for ( int k = 5; k < argc; ++k )
                if ( h4::Store::hash( argv[k], static_cast<uint32_t>( strlen( argv[k] ) ) ) == r.name )
                    is = argv[k];
            printf( "  %-28s %4d,%4d-%4d,%4d  %dx%d  %u bytes, kind %d\n", is, r.x0, r.y0, r.x1, r.y1, r.x1 - r.x0, r.y1 - r.y0, static_cast<unsigned>( r.bytes ), r.kind );
            if ( const char * const to = getenv( "DUMP" ); to && strcmp( is, "?" ) && r.bytes ) { /* DUMP=FOLDER: the named parts as pictures, on grey */
                std::vector<uint8_t> data( r.bytes + 4 );
                std::vector<uint16_t> px( static_cast<size_t>( r.x1 - r.x0 ) * ( r.y1 - r.y0 ), 0x8410 );
                const h4::Canvas c{ px.data(), r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0 };
                if ( pack.read( r.at, data.data(), r.bytes ) ) {
                    h4::skinDraw( c, c.box(), r, data.data(), true, 0, 0 );
                    if ( FILE * const f = fopen( ( std::string( to ) + "/" + is + ".ppm" ).c_str(), "wb" ) ) {
                        fprintf( f, "P6\n%d %d\n255\n", c.w, c.h );
                        for ( const uint16_t v : px )
                            fputc( ( v >> 11 ) << 3, f ), fputc( ( v >> 5 & 63 ) << 2, f ), fputc( ( v & 31 ) << 3, f );
                        fclose( f );
                    }
                }
            }
        }
        return 0;
    }
    if ( !strcmp( argv[3], "-first" ) ) { /* - -first 0: a card that has no pictures yet: all that is made before the main menu, beside the menu's picture; PACK: a new file */
        prose.close();
        pack.close();
        remove( file );
        if ( !pack.open( file, store ) || !prose.open( store, "font.prose_antique.14" ) )
            return printf( "first: %s\n", h4::lastError ), 1;
        const size_t mine = memoryNow;
        memoryPeak = memoryNow;
        static h4::Loading loading;
        static h4::Pointers pointers;
        h3::paletteBegin();
        const bool shown = loading.open( pack, h4::Loading::MENU, screen, canvas );
        if ( shown )
            loading.count();
        h3::paletteEnd( true );
        int gave = 0;
        const auto makes = [&]( const auto & f, const int i ) {
            bool is = f();
            if ( !is && loading.lighter() )
                ++gave, is = f();
            if ( !is )
                printf( "WRONG: %d of %d: %s, the largest piece %zu KB\n", i, static_cast<int>( std::size( h4::PREPARE ) ), h4::lastError, memoryBlock() / 1024 ), ++wrong;
        };
        if ( !shown )
            printf( "WRONG: no picture for the loading\n" ), ++wrong;
        for ( size_t i = 0; i < std::size( h4::PREPARE ); ++i )
            makes( [&] { return h4::PREPARE[i]( pack ); }, static_cast<int>( i ) );
        makes( [&] { return pointers.open( pack ); }, 100 );
        makes( [&] { return h4::TownScreen::prepare( pack ); }, 101 );
        loading.close();
        h4::menuPictureDrop();
        printf( "first: %u KB of pictures, memory at most %zu KB more than %zu, the menu's picture given up %d times\n%d wrong\n", pack.used() / 1024, ( memoryPeak - mine ) / 1024, mine / 1024, gave, wrong );
        return wrong;
    }

    if ( !strcmp( argv[3], "-films" ) ) { /* - -films SEED [NAME [EVERY]]: every film in time, what changed is what differs; then with bytes that are wrong. EVERY: a picture of every so many is kept as NAME.N.ppm */
        const char * const only = argc > 5 ? argv[5] : nullptr;
        const int every = number( 6, 0 );
        srand( number( 4, 1 ) );
        h4::Film::from( argv[1] );
        if ( !h4::Film::there( "intro" ) || !h4::Cinema::prepare( pack ) )
            return printf( "films: %s\n", h4::lastError ), 1;
        h4::soundLevel( 10, 10 );
        static h4::Cinema cinema;
        static h4::Reel two;
        const size_t mine = memoryNow;
        memoryPeak = memoryNow;
        if ( const char * const file = getenv( "FILMS" ) ) /* FILMS=FILE: the films' colours are kept there, as the board does at its first start: a film that begins dark has its colours from there */
            if ( !h4::Film::learn( file, canvas, nullptr ) )
                printf( "WRONG: the films' colours: %s\n", h4::lastError ), ++wrong;
        int films = 0, pictures = 0, broken = 0, late = 0;
        double worst = 0;
        int16_t frames[h4::SOUND_BLOCK * 2];
        const auto plays = [&]( const char * const name, const h4::Cinema::Frame frame, const bool spoils ) {
            const bool is = h3::paletteBegin() && cinema.open( pack, name, frame, screen, canvas );
            h3::paletteEnd( true );
            if ( !is ) {
                if ( !spoils )
                    printf( "WRONG: %s: %s\n", name, h4::lastError ), ++wrong;
                ++broken;
                return;
            }
            ++films;
            cinema.all();
            const int all = cinema.reel().film.pictures();
            uint32_t ms = 1000, heard = 0;
            int seen = -1, n = 0;
            double sum = 0;
            for ( ;; ms += rand() % 300 ? rand() % 40 : 2500 ) { /* now and then nothing goes on for a while, but the sound */
                for ( ; heard < ( ms - 1000 ) * ( h4::SOUND_RATE / 100 ) / 10; heard += h4::SOUND_BLOCK ) {
                    h4::soundMix( frames );
                    for ( const int16_t v : frames )
                        sum += double( v ) * v;
                }
                const double t = now();
                const bool goes = cinema.step( ms );
                worst = std::max( worst, now() - t );
                if ( cinema.reel().film.at() != seen ) {
                    seen = cinema.reel().film.at();
                    ++pictures, ++n;
                    if ( every && n % every == 0 )
                        picture( ( std::string( name ) + "." + std::to_string( seen ) + ".ppm" ).c_str() );
                    if ( n % 16 == 0 || !goes ) { /* the whole picture anew is the same */
                        memcpy( again, screen, sizeof screen );
                        cinema.all();
                        if ( memcmp( again, screen, sizeof screen ) )
                            printf( "WRONG: %s: picture %d was not all painted\n", name, seen ), ++wrong;
                    }
                }
                if ( !goes )
                    break;
                if ( ms > 400000 ) {
                    printf( "WRONG: %s never ends\n", name ), ++wrong;
                    break;
                }
            }
            late += static_cast<int>( cinema.reel().late );
            if ( !spoils && ( seen + 1 != all || h4::lastError ) )
                printf( "WRONG: %s ends at %d of %d: %s\n", name, seen + 1, all, h4::lastError ? h4::lastError : "" ), ++wrong;
            broken += spoils && h4::lastError;
            if ( !spoils )
                printf( "%s: %d pictures, %.1f s, loud %.0f\n", name, all, ( ms - 1000 ) / 1000.0, sqrt( sum / std::max<double>( heard * 2, 1 ) ) );
            cinema.close();
        };
        const char * const alone[] = { "3do_logo", "nwc_logo", "intro", "win_game", "lose_game" };
        const char * const pairs[][2] = { { "capture_town_intro", "capture_town_loop" }, { "defend_town_intro", "defend_town_loop" }, { "lose_battle_intro", "lose_battle_loop" }, { "retreat_intro", "retreat_loop" }, { nullptr, "surrender_loop" }, { "win_battle_intro", "win_battle_loop" }, { "no such", "win_battle_loop" }, { "win_battle_intro", nullptr } };
        const auto turns = [&]( const char * const first, const char * const round, const bool spoils ) {
            if ( !two.open( first, round, canvas ) ) {
                if ( !spoils )
                    printf( "WRONG: %s, %s: %s\n", first, round, h4::lastError ), ++wrong;
                ++broken;
                return;
            }
            ++films;
            int back = 0, was = -1;
            for ( uint32_t ms = 5; ms < 60000 && !two.over(); ms += rand() % 60 ) {
                if ( !two.step( ms ) )
                    continue;
                back += two.film.at() < was;
                was = two.film.at();
                ++pictures;
                h4::soundMix( frames );
            }
            if ( !spoils && ( two.over() != !round || ( round && back < 2 ) ) )
                printf( "WRONG: %s, %s: %d times round%s\n", first ? first : "-", round ? round : "-", back, two.over() ? ", over" : "" ), ++wrong;
            two.close();
        };
        for ( const char * const name : alone )
            if ( !only || !strcmp( only, name ) )
                plays( name, strstr( name, "logo" ) ? h4::Cinema::LOGO : strcmp( name, "intro" ) ? h4::Cinema::NONE : h4::Cinema::PROLOGUE, false );
        if ( !only )
            for ( const auto & p : pairs )
                turns( p[0], p[1], false );
        const size_t peak = memoryPeak;
        const int good = films;
        for ( int i = 0; i < 24 && !only; ++i ) {
            h3::spoil = i % 3 == 0 ? 2000 : i % 3 == 1 ? 50000 : 1000000;
            const char * const * const p = pairs[rand() % 6];
            i % 2 ? turns( p[0], p[1], true ) : plays( p[1], h4::Cinema::NONE, true );
        }
        h3::spoil = 0;
        if ( memoryNow != mine + 131072 + 16 )
            printf( "WRONG: it keeps memory: %ld\n", static_cast<long>( memoryNow - mine - 131088 ) ), ++wrong;
        printf( "%d films, %d spoiled, %d broken, %d pictures, %d too late, the worst %.0f ms, %zu KB at most; %d wrong\n", good, films - good, broken, pictures, late, worst, ( peak - mine ) >> 10, wrong );
        return wrong;
    }

    if ( !strcmp( argv[3], "-trail" ) ) { /* - -trail CLICKS TOUR [FOLDER]: the windows of the campaigns: those of one campaign, or of all; the story, the results; clicked at random */
        if ( !h4::Trail::prepare( pack ) )
            return printf( "windows: %s\n", h4::lastError ), 1;
        const int clicks = number( 4, 40 ), only = number( 5, -1 );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        static h4::World nobody;
        static h4::Trail trail;
        nobody.speaks( store );
        srand( only + 2 );
        int windows = 0, voices = 0, begun = 0;
        double worst = 0;
        std::set<std::string> bad;
        const size_t mine = memoryNow;
        memoryPeak = memoryNow;
        const auto shows = [&]( const h4::Trail::Kind kind, const h4::Trail::About & about, const std::string & name ) {
            ++windows;
            const double from = now();
            if ( !h3::paletteBegin() || !trail.open( pack, nobody, kind, about, screen, canvas ) ) {
                bad.insert( name + ": " + h4::lastError );
                trail.close();
                h3::paletteEnd( true );
                return;
            }
            worst = std::max( worst, now() - from );
            trail.all();
            h4::Notice::count( pack, canvas );
            h3::paletteEnd( true );
            trail.all();
            wrong += tipped( store, trail );
            if ( trail.wrong() )
                bad.insert( name + ": " + trail.wrong() );
            voices += trail.voice()[0] != 0;
            uint32_t ms = 1000;
            if ( folder ) {
                if ( kind == h4::Trail::PROLOGUE || kind == h4::Trail::EPILOGUE )
                    trail.step( ms ), trail.step( ms += 9000 );
                picture( ( std::string( folder ) + "/" + name + ".ppm" ).c_str() );
            }
            for ( int i = 0; i < clicks; ++i ) {
                const h4::Box b = trail.spot( rand() % h4::Trail::SPOTS );
                const int x = b.x0 + rand() % std::max( 1, b.x1 - b.x0 ), y = b.y0 + rand() % std::max( 1, b.y1 - b.y0 );
                h4::Trail::Did did = h4::Trail::STAYS;
                trail.step( ms += rand() % 900 );
                switch ( rand() % 8 ) {
                case 0: trail.ask( x, y ); break;
                case 1: trail.point( x, y ); break;
                case 2: trail.wheel( rand() % 3 - 1 ); break;
                case 3: { static const uint8_t KEYS[] = { '\n', 27, '<', '>', 'g', 'p', 1, 2 }; did = trail.key( KEYS[rand() % sizeof KEYS] ); break; }
                default: did = trail.click( x, y );
                }
                begun += did == h4::Trail::GOES;
                if ( did != h4::Trail::STAYS )
                    trail.all(); /* the window would be gone */
                if ( kind == h4::Trail::PROLOGUE && about.map && ( trail.setup().level != about.how.level || trail.setup().roams != about.how.roams ) )
                    bad.insert( name + ": it is another game now" );
                if ( did == h4::Trail::GOES && kind == h4::Trail::PROLOGUE && about.tour == h4::TOURS - 1 && trail.setup().man > 5 )
                    bad.insert( name + ": nobody was chosen" );
                if ( i % 5 == 4 ) { /* as one drawn anew */
                    memcpy( again, screen, sizeof screen );
                    trail.all();
                    int off = 0;
                    for ( size_t k = 0; k < sizeof screen; ++k )
                        off += again[k] != screen[k];
                    if ( off )
                        bad.insert( name + ": " + std::to_string( off ) + " pixels are not as in one drawn anew" );
                }
            }
            trail.close();
        };
        for ( int set = 0; set < 3; ++set )
            if ( only < 0 || only / 6 == set )
                for ( const uint32_t won : { 0u, 0x3FFFFu } ) {
                    h4::Trail::About a;
                    a.tour = set * 6;
                    a.won = won;
                    shows( h4::Trail::CHOICE, a, "choice" + std::to_string( set ) + ( won ? "won" : "" ) );
                }
        for ( int tour = only < 0 ? 0 : only; tour < ( only < 0 ? h4::TOURS : only + 1 ); ++tour ) {
            static h4::Tour t;
            h4::Journey j;
            if ( !t.open( tour ) || !travelled( store, tour, 0, j ) ) {
                bad.insert( std::string( "campaign: " ) + h4::lastError );
                continue;
            }
            for ( int i = 0; i < t.maps; ++i ) {
                h4::Trail::About a;
                a.tour = tour;
                a.map = i;
                a.journey = &j;
                a.how.level = static_cast<uint8_t>( rand() % 5 );
                a.how.roams = rand() % 2;
                char name[8];
                h4::tourMap( tour, i, name, sizeof name );
                shows( h4::Trail::PROLOGUE, a, std::string( name + 1 ) + "before" );
                static h4::MapHead head;
                static h4::MapWords told;
                if ( head.open( name, &told ) && told.scene[1].text[0] )
                    shows( h4::Trail::EPILOGUE, a, std::string( name + 1 ) + "after" );
                j.told.score[i] = rand() % 1000;
                j.told.days[i] = static_cast<uint16_t>( rand() % 100 );
            }
            h4::Trail::About a;
            a.journey = &j;
            shows( h4::Trail::RESULTS, a, std::to_string( tour ) + "results" );
        }
        for ( const std::string & b : bad )
            printf( "WRONG: %s\n", b.c_str() ), ++wrong;
        if ( memoryNow != mine + 131072 + 16 )
            printf( "it keeps memory: %ld\n", static_cast<long>( memoryNow - mine - 131088 ) ), ++wrong;
        printf( "%d windows, %d voices, %d begun; open in %.0f ms, %zu KB\n%d wrong\n", windows, voices, begun, worst, ( memoryPeak - mine ) >> 10, wrong );
        return wrong != 0;
    }

    if ( !strcmp( argv[3], "-begin" ) ) { /* MAPS -begin CLICKS SEED [FOLDER]: the windows before a game; what they choose is begun */
        if ( !h4::Begin::prepare( pack ) )
            return printf( "windows: %s\n", h4::lastError ), 1;
        const int clicks = number( 4, 300 );
        srand( number( 5, 1 ) );
        const auto list = []( const char * const folder, h4::MapCard * const to, const int most ) {
            int n = 0;
            DIR * const d = opendir( folder );
            for ( const dirent * e; d && n < most && ( e = readdir( d ) ); ) {
                struct stat is;
                const size_t len = strlen( e->d_name );
                const std::string path = std::string( folder ) + "/" + e->d_name;
                const bool folder_ = !stat( path.c_str(), &is ) && S_ISDIR( is.st_mode );
                if ( e->d_name[0] == '.' || len >= sizeof to->file || ( !folder_ && ( len < 5 || strcasecmp( e->d_name + len - 4, ".h4c" ) ) ) )
                    continue;
                to[n] = {};
                snprintf( to[n].file, sizeof to->file, "%s", e->d_name );
                to[n++].folder = folder_;
            }
            if ( d )
                closedir( d );
            return n;
        };
        const size_t mine = memoryNow;
        static h4::World nobody;
        std::string last;
        h4::Setup how = asked();
        int games = 0, asks = 0, folders = 0, typed = 0, called = 0;
        memoryPeak = memoryNow;
        for ( int turn = 0; turn < 4; ++turn ) {
            h4::Begin b;
            t = now();
            if ( !h3::paletteBegin() || !b.open( pack, nobody, argv[2], list, last.empty() ? nullptr : last.c_str(), how, nullptr, screen, canvas ) )
                return printf( "WRONG: %s\n", h4::lastError ), 1;
            const double opened = now() - t;
            b.count();
            h4::Notice::count( pack, canvas );
            h3::paletteEnd( true );
            t = now();
            b.all();
            printf( "%d maps, %.0f ms, a picture %.1f ms, palette %.1f dB, %zu KB\n", b.maps(), opened, now() - t, h3::palettePsnr(), ( memoryNow - mine ) >> 10 );
            uint32_t ms = 1000;
            if ( turn == 3 ) { /* into the first folder, and to a map there */
                for ( int i = 0; i < 40; ++i )
                    b.key( h4::Begin::EARLIER );
                b.key( h4::Begin::ENTER );
                for ( int i = 0; i < 3; ++i )
                    b.key( h4::Begin::DOWN );
                folders += b.maps() && strrchr( b.file(), '/' ) && strrchr( b.file(), '/' ) - b.file() > static_cast<long>( strlen( argv[2] ) );
                if ( argc > 6 )
                    picture( ( std::string( argv[6] ) + "/folder.ppm" ).c_str() );
            }
            for ( int i = 0; i < clicks; ++i ) {
                const std::string was = b.file();
                const bool page = b.second();
                static const uint8_t KEYS[] = { h4::Begin::UP, h4::Begin::DOWN, h4::Begin::EARLIER, h4::Begin::LATER, h4::Begin::LEFT, h4::Begin::RIGHT, h4::Begin::ENTER, 'g' };
                const bool tick = page && rand() % 3 == 0; /* where persons are ticked */
                const bool names = page && !tick && rand() % 4 == 0; /* where a person's name is typed */
                const int x = tick ? 290 : names ? 180 + rand() % 60 : rand() % h4::SHOW_W, y = tick || names ? 87 + 55 * ( rand() % 6 ) : rand() % h4::SHOW_H, how_ = tick || names ? 9 : rand() % 10;
                h4::Begin::Did did = h4::Begin::STAYS;
                if ( b.types() && rand() % 4 ) { /* some letters, more than there is room for at times */
                    static const char LETTERS[] = "Wm i_9\x08\x08A";
                    for ( int n = rand() % 30; n--; )
                        b.key( static_cast<uint8_t>( LETTERS[rand() % ( sizeof LETTERS - 1 )] ) );
                    typed += b.types();
                    if ( rand() % 3 == 0 )
                        did = b.key( rand() % 2 ? h4::Begin::ENTER : h4::Begin::ESC ), wrong += b.types() || did != h4::Begin::STAYS;
                }
                else if ( how_ < 2 )
                    did = b.key( KEYS[rand() % sizeof KEYS] );
                else if ( how_ == 2 )
                    b.wheel( rand() % 3 - 1 );
                else if ( how_ == 3 )
                    b.ask( x, y ), ++asks;
                else {
                    did = b.click( x, y, ms += 100 );
                    if ( rand() % 3 == 0 && did == h4::Begin::STAYS )
                        did = b.click( x, y, ms += 100 );
                    b.drag( x, rand() % h4::SHOW_H );
                }
                folders += !page && !b.second() && b.file()[0] && !was.empty() && strrchr( b.file(), '/' ) - b.file() != static_cast<long>( was.rfind( '/' ) );
                wrong += tipped( store, b );
                if ( const char * const why = b.wrong() )
                    printf( "WRONG: %s\n", why ), ++wrong;
                memcpy( again, screen, sizeof screen );
                b.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    {
                    size_t k = 0;
                    while ( again[k] == screen[k] )
                        ++k;
                    printf( "WRONG: the picture, page %d, click %d %d, way %d: %zu,%zu\n", b.second(), x, y, how_, k % 640, k / 640 ), ++wrong;
                }
                if ( argc > 6 && ( i == 30 || page != b.second() ) && i < 900 )
                    picture( ( std::string( argv[6] ) + "/begin" + std::to_string( turn ) + "_" + std::to_string( i ) + ".ppm" ).c_str() );
                if ( did == h4::Begin::BEGINS ) {
                    last = b.file();
                    how = b.setup();
                    ++games;
                    break;
                }
            }
            b.close();
            if ( memoryNow != mine + 131072 + 16 )
                printf( "WRONG: it keeps %zu\n", memoryNow - mine - 131088 ), ++wrong;
            h3::paletteEnd( true );
            if ( last.empty() )
                continue;
            h4::Map m;
            h4::World world;
            if ( !m.open( last.c_str() ) || !world.open( m, store, m.seed, how ) )
                printf( "WRONG: %s: %s\n", last.c_str(), h4::lastError ), ++wrong;
            else if ( world.me != how.man || world.setup.level != how.level || !( m.human >> how.man & 1 ) )
                printf( "WRONG: another one plays\n" ), ++wrong;
            else if ( [&] { int n = 0; for ( int p = 0; p < h4::PLAYERS; ++p ) n += world.human( p ) != ( how.persons >> p & 1 ); return n; }() )
                printf( "WRONG: other persons play than were ticked\n" ), ++wrong;
            else if ( [&] { int n = 0; char s[32], dye[32]; for ( int p = 0; p < h4::PLAYERS; ++p ) { const bool own = world.human( p ) && how.name[p][0]; called += own; n += ( !world.human( p ) && how.name[p][0] ) || strcmp( world.person( p, s, sizeof s ), own ? how.name[p] : world.colour( p, dye, sizeof dye ) ); } return n; }() )
                printf( "WRONG: a player is not called as it was typed\n" ), ++wrong;
            else
                printf( "persons %d; %s: level %d, colour %d, towns %d %d %d %d %d %d, guards move: %d, %d gold\n", __builtin_popcount( how.persons ), m.name, how.level, how.man, how.kind[0], how.kind[1], how.kind[2], how.kind[3], how.kind[4], how.kind[5], how.roams, world.funds[world.me][0] );
            world.close();
            m.close();
        }
        printf( "%d games, %d questions, %d folders, %d names typed, %d persons called by them, at most %zu KB\n%d wrong\n", games, asks, folders, typed, called, memoryPeak >> 10, wrong );
        return wrong != 0;
    }

    h4::Journey journey;
    if ( int tour_, number_; h4::tourOf( argv[2], tour_, number_ ) && !travelled( store, tour_, number_, journey ) )
        return printf( "WRONG: the maps before: %s\n1 wrong\n", h4::lastError ), 1;
    if ( journey.is() )
        printf( "%u heroes and %u artifacts wait, %zu KB\n", journey.came.heroes, journey.came.gifts, ( journey.came.heroes * sizeof( h4::Carried ) + journey.came.gifts * sizeof( h4::Gift ) ) >> 10 );
    h4::Map m;
    if ( !m.open( argv[2] ) )
        return printf( "map: %s\n", h4::lastError ), 1;
    printf( "%s: %dx%d, levels %d\n", m.name, m.size, m.size, m.levels );
    h4::View view;
    h4::View::steady = true; /* or a picture depends on how long the run took */
    h4::World world;
    world.travels( &journey );
    h4::Panel panel;
    h4::Notice::charts( &panel );
    memoryPeak = memoryNow;
    const uint32_t groundKb = getenv( "GROUND" ) ? atoi( getenv( "GROUND" ) ) : 3300, ringKb = number( 10, 1536 );
    t = now();
    if ( getenv( "LAMPS" ) ) /* every creature bank is a magic lamp: no map of the game's has one */
        for ( uint32_t i = 0; i < m.places; ++i )
            if ( h4::KIND[m.place[i].kind].is == h4::IS_LAIR )
                m.place[i].sort = h4::Store::hash( "magic_lamp", 10 );
    if ( !h3::paletteBegin() || !world.open( m, store, m.seed, asked() ) || !h4::TownScreen::grounds( pack, world, m ) || !view.open( pack, m ) || !world.dress( pack, view ) || !panel.open( pack, m, view, world ) || !view.wake( groundKb * 1024, ringKb * 1024 ) )
        return printf( "view: %s\n", h4::lastError ), 1;
    if ( const char * const key = getenv( "PHRASE" ) ) { /* PHRASE=KEY: what the game's list of words has for it */
        char s[600];
        world.phrase( key, s, sizeof s );
        printf( "phrase %s: %s\n", key, s );
    }
    if ( getenv( "GIFTS" ) ) /* GIFTS=1: who carries artifacts at the start: armies and the bands of places, with their owners and where they are */
    {
        for ( int i = 0; i < world.armies(); ++i )
            if ( const h4::Army & o = world.army( i ); o.there && o.owner < h4::PLAYERS && !o.empty() )
                printf( "gift: the army %d of player %d (the person is %d) stands at %d %d level %d\n", i, o.owner, world.me, o.at.row, o.at.column, o.at.level );
        for ( uint32_t i = 0; i < world.relics(); ++i ) {
            const h4::Gift & g = world.gift( i );
            char name[80] = "";
            world.nameOf( g.relic, false, name, sizeof name );
            if ( ( g.of & h4::OF_ALL ) == 0 && g.of < world.armies() ) {
                printf( "gift %s: army %d owner %d at %d %d level %d:", name, g.of, world.army( g.of ).owner, world.army( g.of ).at.row, world.army( g.of ).at.column, world.army( g.of ).at.level );
                for ( const h4::Stack & k : world.army( g.of ).stack )
                    if ( k.what != h4::NONE )
                        printf( " %d %s", k.many, k.what & h4::HERO ? "hero" : world.creature( k.what ).name );
                printf( "\n" );
            }
            else
                printf( "gift %s: of %04x\n", name, g.of );
        }
    }
    if ( getenv( "TIDINGS" ) ) /* every hero raises the dead and brings his own back: the windows after a battle are seen */
        for ( uint32_t i = 0; i < m.heroes; ++i )
            for ( int k = 0; k < h4::skill::SKILLS; ++k )
                if ( !strcmp( h4::skill::WORD[k], "necromancy" ) || !strcmp( h4::skill::WORD[k], "resurrection" ) )
                    m.hero[i].skill[k] = 3;
    printf( "opened in %.0f ms, new in the file %u (%u MB of it), heads %u KB, memory %zu KB, at most %zu\n", now() - t, pack.made, pack.used() >> 20, view.headBytes >> 10, memoryNow >> 10, memoryPeak >> 10 );
    view.count();
    h4::Notice::count( pack, canvas );
    panel.count( canvas );
    h3::paletteEnd( true );
    printf( "palette %.1f dB; %d grounds at once, %d armies, missing %u\n", h3::palettePsnr(), view.grounds(), world.armies(), world.missing );
    wrong += world.missing != 0;
    for ( int i = 0; i < world.armies(); ++i ) {
        char name[40];
        world.nameOf( world.army( i ), name, sizeof name );
        if ( !name[0] || !strcmp( name, "a hero" ) )
            printf( "WRONG: army %d has no name\n", i ), ++wrong;
    }

    /* what is new around the map is drawn */
    const auto tell = [&]( h4::Show & show ) {
        panel.tell( show.x(), show.y(), show.level() );
        for ( h4::Box b; panel.dirty( b ); )
            show.screen( b );
    };
    const auto framed = [&]( h4::Show & show ) {
        panel.tell( show.x(), show.y(), show.level() );
        for ( h4::Box b; panel.dirty( b ); )
            ;
        show.frame( &panel );
    };
    /* what a visit answers, and so on until there is nothing more; the window is as one drawn anew */
    int windows = 0, notes = 0, risen = 0, jumps = 0, classes = 0, moved = 0;
    std::vector<std::string> seen;
    const auto letters = []( const char * p ) { /* a word that nobody has put in; "50%" is none */
        while ( ( p = strchr( p, '%' ) ) != nullptr )
            if ( isalpha( static_cast<unsigned char>( *++p ) ) )
                return true;
        return false;
    };
    int allotted = 0; /* windows of spoils in which artifacts were handed out */
    const auto classed = [&]( h4::Say & told ) {
        if ( ( told.lives || told.layout ) && classes++ < 60 ) { /* the window of a new class: its figure lives, and what is drawn is what is there; and the game's windows after a battle (TIDINGS=FOLDER: their pictures) */
            static h4::Notice window;
            told.x = 320, told.y = 400;
            if ( !window.open( pack, prose, told, 0, 0 ) ) {
                printf( "WRONG: the window of a class: %s\n", h4::lastError ), ++wrong;
                return;
            }
            const auto paint = [&]( const h4::Box & b ) {
                for ( int y = std::max( b.y0, 0 ); y < std::min( b.y1, 480 ); y += 12 ) {
                    const h4::Canvas c{ canvas, std::max( b.x0, 0 ), y, std::min( b.x1, 640 ) - std::max( b.x0, 0 ), std::min( 12, std::min( b.y1, 480 ) - y ) };
                    memset( canvas, 0, c.w * c.h * sizeof *canvas );
                    window.draw( c );
                    h4::toPalette( c, screen + y * 640 + c.x, 640 );
                }
            };
            static uint8_t under[640 * 480];
            memcpy( under, screen, sizeof under );
            paint( window.box() );
            h4::Box b;
            for ( uint32_t ms = 1000; ms < 20000; ms += 40 )
                if ( window.step( ms, b ) )
                    paint( b ), ++moved;
            static uint8_t was[640 * 480];
            memcpy( was, screen, sizeof was );
            paint( window.box() );
            if ( memcmp( was, screen, sizeof was ) )
                printf( "WRONG: the window of a class is another when drawn anew\n" ), ++wrong;
            if ( argc > 6 && classes < 5 )
                picture( ( std::string( argv[6] ) + "/class" + std::to_string( classes ) + ".ppm" ).c_str() );
            if ( static int shots; told.layout && getenv( "TIDINGS" ) && shots++ < 12 )
                picture( ( std::string( getenv( "TIDINGS" ) ) + "/tiding" + std::to_string( told.layout ) + "_" + std::to_string( shots ) + ".ppm" ).c_str() );
            if ( const int n = told.of[h4::Say::ALLOTTED]; told.layout == h4::Say::BOOTY && n > 0 && told.icons > n ) { /* the first artifact for the last hero, the last one dragged to the first */
                const auto middle = [&]( const int i, int & x, int & y ) { x = ( window.spot( i ).x0 + window.spot( i ).x1 ) / 2, y = ( window.spot( i ).y0 + window.spot( i ).y1 ) / 2; };
                int x, y, x2, y2;
                for ( int i = 0; i < told.icons; ++i ) { /* what a hint is about there */
                    bool hero = false;
                    char name[80], all[1000];
                    middle( i, x, y );
                    const int is = window.spoil( x, y, hero );
                    world.tellRelic( told.of[i], false, name, sizeof name );
                    world.tellRelic( told.of[i], true, all, sizeof all );
                    if ( is != told.of[i] || hero != ( i >= n ) || ( i < n && ( !name[0] || strncmp( all, name, strlen( name ) ) ) ) )
                        printf( "WRONG: the spoils' window has no hint for its picture %d: %d, %s\n", i, is, name ), ++wrong;
                }
                middle( 0, x, y );
                middle( told.icons - 1, x2, y2 );
                const bool held = window.click( x, y, b ) < 0;
                paint( window.box() );
                if ( static int shots; getenv( "TIDINGS" ) && shots++ < 4 )
                    picture( ( std::string( getenv( "TIDINGS" ) ) + "/spoils_held" + std::to_string( shots ) + ".ppm" ).c_str() );
                const bool given = window.click( x2, y2, b ) < 0;
                bool dragged = false;
                if ( n > 1 ) {
                    middle( n - 1, x, y );
                    middle( n, x2, y2 );
                    window.click( x, y, b );
                    dragged = window.lets( x2, y2, b ) && !window.lets( x2, y2, b );
                }
                paint( window.box() );
                if ( static int shots; getenv( "TIDINGS" ) && shots++ < 4 )
                    picture( ( std::string( getenv( "TIDINGS" ) ) + "/spoils_given" + std::to_string( shots ) + ".ppm" ).c_str() );
                const int answer = window.key( true, b );
                world.allots( told, answer );
                const auto has = [&]( const int hero, const int relic ) {
                    for ( uint32_t g = 0; g < world.relics(); ++g )
                        if ( world.gift( g ).of == ( h4::OF_HERO | hero ) && world.gift( g ).relic == relic )
                            return true;
                    return world.learned( hero, relic & 0xFF ) && relic & h4::A_PARCHMENT; /* read at once */
                };
                if ( !allotted++ )
                    printf( "the spoils are handed out in their window\n" );
                if ( !held || !given || ( n > 1 && !dragged ) || answer != 1 + ( told.icons - n ) + ( n > 1 ? 1 << ( 3 * ( n - 1 ) ) : 0 ) )
                    printf( "WRONG: the spoils are not handed out in the window: %d %d %d, answer %d\n", held, given, dragged, answer ), ++wrong;
                else if ( !has( told.of[told.icons - 1], static_cast<uint16_t>( told.of[0] ) ) || ( n > 1 && !has( told.of[n], static_cast<uint16_t>( told.of[n - 1] ) ) ) )
                    printf( "WRONG: a hero has not the artifact he was given\n" ), ++wrong;
            }
            window.close();
            memcpy( screen, under, sizeof under );
        }
    };
    /* who has the experience learns, and is told what came with it */
    int learned = 0, tidings = 0;
    const auto learn = [&]() {
        for ( int who = world.ripe(), n = 0; who >= 0; who = world.ripe() ) {
            uint8_t offer[h4::skill::OFFERS];
            const int many = world.choices( who, offer ), level = world.deeds( who ).level;
            world.levelUp( who, many ? offer[level % many] : -1, true );
            ++learned;
            if ( getenv( "TOLD" ) )
                printf( "learned: %s, level %d, %s\n", world.hero( who ).name, level + 1, many ? h4::skill::WORD[offer[level % many]] : "nothing" );
            if ( world.deeds( who ).level != level + 1 || ++n > 500 ) {
                printf( "WRONG: a hero does not rise\n" ), ++wrong;
                break;
            }
        }
        static h4::Say told;
        while ( world.tidings( told ) ) {
            ++tidings;
            if ( !told.text[0] || letters( told.text ) || ( !told.icons && told.title[0] ) || told.kind != h4::Say::TELLS )
                printf( "WRONG: what is told of a skill: %s\n", told.text ), ++wrong;
            else if ( getenv( "TOLD" ) )
                printf( "told: %s\n", told.text );
            classed( told );
        }
    };
    bool own = false; /* the words are the map's own */
    int deals = 0, dealt = 0;
    int shared = 0;
    /* a window over the map, clicked at random */
    const auto bargain = [&]( h4::Show & show, const char * const folder, const h4::Deal::Kind kind, const int town, const int what ) {
        const size_t mine = memoryNow, holds = view.holds();
        const int grounds = view.grounds();
        static h4::Deal deal;
        while ( !deal.open( pack, world, town, kind, what, &view ) )
            if ( !view.yield( 1 ) ) {
                printf( "WRONG: a deal %d: %s, %zu KB, block %zu, %d grounds\n", kind, h4::lastError, memoryNow >> 10, memoryBlock() >> 10, view.grounds() ), ++wrong;
                return;
            }
        ++deals;
        const bool lifted = world.fog().lifted;
        if ( kind == h4::Deal::PUZZLE )
            world.lift( true );
        show.deal( &deal );
        show.all();
        const auto worth = [&]() {
            int64_t n = 0;
            static const int BY[h4::MATERIALS] = { 1, 125, 125, 250, 250, 250, 250 };
            for ( int k = 0; k < h4::MATERIALS; ++k )
                n += int64_t{ world.funds[world.me][k] } * BY[k];
            return n;
        };
        const int64_t had = worth();
        const auto theirs = [&]( const int k ) { /* of all together */
            int64_t n = 0;
            for ( int p = 0; p < h4::PLAYERS; ++p )
                n += world.funds[p][k];
            return n;
        };
        int64_t whole_[h4::MATERIALS];
        for ( int k = 0; k < h4::MATERIALS; ++k )
            whole_[k] = theirs( k );
        h4::Deal::Answer a = h4::Deal::STAYS;
        for ( int i = 0; i < 60 && a != h4::Deal::SHUT && !( a == h4::Deal::DEALT && kind != h4::Deal::MARKET && kind != h4::Deal::GIVE ); ++i ) {
            h4::Box c;
            const h4::Box b = deal.box();
            const int x = b.x0 + rand() % ( b.x1 - b.x0 ), y = b.y0 + rand() % ( b.y1 - b.y0 );
            for ( uint32_t ms = 1000 + i * 2000; ms < 3000u + i * 2000; ms += 40 )
                if ( deal.step( ms, c ) )
                    show.screen( c ), ++moved;
            c = {};
            if ( deal.point( x, y, c ) )
                show.screen( c );
            wrong += heard( "deal", deal );
            if ( const char * const w = deal.silent() )
                printf( "WRONG: %s\n", w ), ++wrong;
            hinted( [&]( const bool held, char * const to, const uint32_t room ) { deal.hint( x, y, held, to, room ); }, [&]() { show.all(); }, x, y, &view );
            a = deal.click( x, y, c );
            dealt += a == h4::Deal::DEALT;
            if ( a == h4::Deal::SHUT || c.empty() )
                continue;
            if ( kind == h4::Deal::PUZZLE )
                show.deal( &deal ), show.all();
            else
                show.screen( c );
            if ( i % 4 == 0 && !view.bare() && ( a != h4::Deal::DEALT || kind == h4::Deal::MARKET || kind == h4::Deal::GIVE ) ) { /* else the game shuts the window now, and the panel is drawn after that */
                memcpy( again, screen, sizeof screen );
                show.all();
                if ( memcmp( again, screen, sizeof screen ) ) {
                    size_t k = 0, many = 0;
                    for ( size_t p = sizeof screen; p--; )
                        if ( again[p] != screen[p] )
                            k = p, ++many;
                    printf( "WRONG: a deal %d %d,%d-%d,%d is another when drawn anew: %zu pixels, the first at %zu,%zu\n", kind, deal.box().x0, deal.box().y0, deal.box().x1, deal.box().y1, many, k % 640, k / 640 ), ++wrong;
                    if ( const char * const to = folder ? folder : getenv( "DIFF" ) ) {
                        picture( ( std::string( to ) + "/new.ppm" ).c_str() );
                        memcpy( screen, again, sizeof screen );
                        picture( ( std::string( to ) + "/was.ppm" ).c_str() );
                        show.all();
                    }
                }
            }
        }
        if ( kind == h4::Deal::MARKET && worth() > had )
            printf( "WRONG: the market makes one rich\n" ), ++wrong;
        for ( int k = 0; kind == h4::Deal::GIVE && k < h4::MATERIALS; ++k )
            if ( theirs( k ) != whole_[k] || world.funds[world.me][k] < 0 )
                printf( "WRONG: what is given does not come\n" ), ++wrong;
        shared += kind == h4::Deal::GIVE && worth() < had;
        if ( const std::string name = "deal" + std::to_string( kind ); folder && std::find( seen.begin(), seen.end(), name ) == seen.end() ) {
            seen.push_back( name );
            show.all();
            picture( ( std::string( folder ) + "/" + name + ".ppm" ).c_str() );
        }
        show.deal( nullptr );
        deal.close();
        if ( kind == h4::Deal::PUZZLE )
            world.lift( lifted );
        world.puzzle = -1;
        while ( show.step( 0, 1000000 ) )
            ;
        tell( show );
        show.all();
        if ( memoryNow + holds > mine + view.holds() + ( kind == h4::Deal::HERO_ ? 20480 : 8192 ) ) /* the panel may show the new hero, the map another figure */
            printf( "WRONG: a deal %d keeps memory: %zu, %d grounds before, %d now\n", kind, memoryNow - mine, grounds, view.grounds() ), ++wrong;
    };
    const auto hear = [&]( h4::Show & show, const char * const folder, const bool visits = true ) {
        learn();
        if ( visits )
            world.visit();
        for ( int more = 0; more < 9; ++more ) {
            const h4::Say & s = *world.say;
            jumps += world.jumped;
            if ( s.kind == h4::Say::NOTHING )
                return;
            if ( ( !own && ( strchr( s.text, '%' ) || strchr( s.title, '%' ) || strchr( s.left, '%' ) || strchr( s.right, '%' ) ) ) || !( s.text[0] || s.title[0] ) )
                printf( "WRONG: words of %s: %s | %s | %s\n", s.title, s.text, s.left, s.right ), ++wrong;
            for ( int i = 0; i < s.icons; ++i )
                if ( const unsigned char c = static_cast<unsigned char>( s.icon[i].words[0] ); !isalnum( c ) && c < 0xC0 && s.icon[i].words[0] != '+' && s.icon[i].words[0] != '-' && !( s.layout == h4::Say::VORTEX && !i ) /* under that one is what the hero who is chosen gains */ )
                    printf( "WRONG: under a picture of %s: %s\n", s.title, s.icon[i].words ), ++wrong;
            if ( s.kind < h4::Say::TELLS ) {
                s.kind == h4::Say::NOTE ? ++notes : ++risen;
                if ( s.kind == h4::Say::RISES )
                    show.rise( store, s.x, s.y, s.text );
                return;
            }
            while ( show.step( 0, 1000000 ) ) /* what was taken is gone from the map */
                ;
            tell( show );
            if ( s.kind == h4::Say::SELLS ) { /* -shops looks at the window */
                world.answer( 0 );
                return;
            }
            if ( s.kind == h4::Say::HIRES || s.kind == h4::Say::TRADES ) {
                bargain( show, folder, s.kind == h4::Say::TRADES ? h4::Deal::MARKET : s.of[1] ? h4::Deal::HERO_ : h4::Deal::HIRE, h4::World::SITE | s.of[0], s.kind == h4::Say::TRADES ? s.of[0] : 0 );
                world.answer( 0 );
                return;
            }
            const size_t mine = memoryNow, holds = view.holds();
            h4::Notice n;
            bool opened = n.open( pack, prose, s, show.x() - show.window().x0, show.y() - show.window().y0 );
            while ( !opened && view.yield( 1 ) )
                opened = n.open( pack, prose, s, show.x() - show.window().x0, show.y() - show.window().y0 );
            if ( !opened ) {
                printf( "WRONG: a window: %s; %s, %d icons, %zu KB, block %zu\n", h4::lastError, s.title, s.icons, memoryNow >> 10, memoryBlock() >> 10 ), ++wrong;
                return;
            }
            ++windows;
            const h4::Box b = n.box();
            if ( b.x0 < 0 || b.y0 < 0 || b.x1 > 640 || b.y1 > 480 )
                printf( "WRONG: the window of %s is %d,%d-%d,%d\n", s.title, b.x0, b.y0, b.x1, b.y1 ), ++wrong;
            show.over( &n );
            show.screen( b );
            const int kind = s.kind;
            int choice = -1;
            for ( int i = 0; choice < 0 && i < 4000; ++i ) {
                h4::Box c;
                const int x = b.x0 + rand() % ( b.x1 - b.x0 ), y = b.y0 + rand() % ( b.y1 - b.y0 );
                if ( n.point( x, y, c ) )
                    show.screen( c );
                if ( i < 3 )
                    wrong += tipped( store, n );
                if ( i > 20 ) {
                    choice = n.click( x, y, c );
                    if ( !c.empty() )
                        show.screen( c );
                }
            }
            if ( choice < 0 || choice > ( kind == h4::Say::CHOOSES ? s.rows : 1 ) )
                printf( "WRONG: nothing to click in %s, %d\n", s.title, choice ), ++wrong;
            if ( s.layout == h4::Say::REFUGE && choice == 1 && rand() % 4 ) /* its door is large: who goes in at once sees nothing else of the map */
                choice = 0;
            memcpy( again, screen, sizeof screen );
            show.all();
            if ( memcmp( again, screen, sizeof screen ) ) {
                size_t k = 0, many = 0;
                for ( size_t i = sizeof screen; i--; )
                    if ( again[i] != screen[i] )
                        k = i, ++many;
                printf( "WRONG: the window of %s %d,%d-%d,%d is another when drawn anew: %zu pixels, the first at %zu,%zu\n", s.title, b.x0, b.y0, b.x1, b.y1, many, k % 640, k / 640 ), ++wrong;
                if ( folder ) {
                    picture( ( std::string( folder ) + "/new.ppm" ).c_str() );
                    memcpy( screen, again, sizeof screen );
                    picture( ( std::string( folder ) + "/was.ppm" ).c_str() );
                    show.all();
                }
            }
            if ( const std::string name = std::string( s.title ) + std::to_string( kind ) + ( s.icons ? "i" : "" ); folder && std::find( seen.begin(), seen.end(), name ) == seen.end() ) {
                seen.push_back( name );
                std::string f = name;
                for ( char & c : f )
                    c = isalnum( static_cast<unsigned char>( c ) ) ? c : '_';
                picture( ( std::string( folder ) + "/" + f + ".ppm" ).c_str() );
            }
            n.close();
            view.regain();
            show.over( nullptr );
            show.screen( b );
            if ( memoryNow + holds > mine + view.holds() + 64 || memoryNow + holds + 64 < mine + view.holds() )
                printf( "WRONG: a window keeps memory: %zu\n", memoryNow + holds - mine - view.holds() ), ++wrong;
            if ( kind < h4::Say::ASKS ) {
                if ( world.puzzle >= 0 )
                    bargain( show, folder, h4::Deal::PUZZLE, 0, world.puzzle );
                for ( int p = 0; p < h4::PLAYERS; ++p )
                    if ( world.shares( p ) && rand() % 20 == 0 ) {
                        bargain( show, folder, h4::Deal::GIVE, 0, 0 );
                        break;
                    }
                return;
            }
            world.answer( choice );
        }
        printf( "WRONG: it never ends\n" ), ++wrong;
    };
    /* what world.against() asks for: by the rules, or simply won, so that there are armies left to go on with */
    int gives = -1; /* 0: nobody gives up; 1, 2: somebody retreats, or pays; -1: by chance */
    int besieged = 0, ransoms = 0, fights = 0, victories = 0, fled = 0;
    /* the others' turn once more: the game is the same afterwards, and so is the picture; PAST=FOLDER: pictures of the first */
    int pasts = 0, pastSteps = 0, pastMoves = 0;
    double pastWorst = 0;
    const auto past_ = [&]( h4::Show & show, uint32_t & clock ) {
        if ( !world.replays() )
            return;
        static uint32_t sum;
        const auto state = [&]() {
            sum = 2166136261u;
            const auto adds = []( const void * p, const size_t n ) {
                for ( size_t i = 0; i < n; ++i )
                    sum = ( sum ^ static_cast<const uint8_t *>( p )[i] ) * 16777619u;
            };
            adds( m.thing, m.things * sizeof *m.thing );
            for ( int i = 0; i < world.armies(); ++i )
                if ( const h4::Army & a = world.army( i ); a.there )
                    adds( a.stack, sizeof a.stack ), adds( &a.at.row, 4 ), adds( &a.at.level, 1 ), adds( &a.owner, 1 ), adds( &a.boat, 1 ), adds( &a.facing, 1 ), adds( &a.left, sizeof a.left );
            adds( world.funds, sizeof world.funds );
            adds( &world.chosen, sizeof world.chosen );
            return sum;
        };
        const auto settled = [&]() {
            for ( int i = 0; i < 40 && show.step( clock, 1000000 ); ++i )
                ;
            show.all();
        };
        settled();
        const uint32_t was = state(), from = clock;
        std::vector<uint8_t> before( screen, screen + sizeof screen );
        if ( !world.replay() )
            printf( "WRONG: the last turn is not shown again\n" ), ++wrong;
        ++pasts;
        const int stops = rand() % 5 ? 1 << 30 : rand() % 60; /* somebody has seen enough */
        int n = 0, last = -1, shots = 0;
        while ( world.replaying() ) {
            const double t0 = now();
            const bool more = world.replay( clock += 40 );
            pastWorst = std::max( pastWorst, now() - t0 );
            if ( more != world.replaying() )
                printf( "WRONG: it is not known whether it goes on\n" ), ++wrong;
            if ( !more )
                break;
            const int i = world.replayed();
            if ( i >= 0 ) {
                const h4::Box b = world.boxOf( i );
                if ( i != last )
                    ++pastMoves;
                last = i;
                if ( b.empty() )
                    printf( "WRONG: army %d is not seen as it walks once more: figure %d, missing %u, %zu KB, %s\n", i, world.army( i ).figure, static_cast<unsigned>( world.missing ), memoryNow >> 10, h4::lastError ? h4::lastError : "" ), ++wrong;
                if ( const char * const folder = getenv( "PAST" ); folder && pasts == 1 && shots < 12 && n % 8 == 0 ) {
                    const int x = show.x(), y = show.y(), l = show.level();
                    show.go( b.x0 - 200, b.y0 - 200, world.army( i ).at.level );
                    show.step( clock, 1000000 );
                    show.all();
                    picture( ( std::string( folder ) + "/past" + std::to_string( shots++ ) + ".ppm" ).c_str() );
                    show.go( x, y, l );
                }
            }
            if ( ++n > 100000 ) {
                printf( "WRONG: the last turn never ends\n" ), ++wrong;
                world.replayEnd();
            }
            if ( n > stops )
                world.replayEnd();
        }
        pastSteps += n;
        clock = from;
        settled();
        if ( state() != was )
            printf( "WRONG: the last turn shown again has changed the game, day %d\n", world.day ), ++wrong;
        if ( memcmp( before.data(), screen, sizeof screen ) ) {
            size_t many = 0, k = 0;
            for ( size_t p = sizeof screen; p--; )
                if ( before[p] != screen[p] )
                    k = p, ++many;
            printf( "WRONG: the last turn shown again has changed the picture, day %d: %zu pixels, the first at %zu %zu\n", world.day, many, k % 640, k / 640 ), ++wrong;
        }
    };
    const auto fight = [&]( const bool quickly ) {
        const bool easy = quickly && !getenv( "RECKON" );
        h4::World::Host h[2];
        h4::Spot at;
        bool sea = false;
        const h4::World::Against against = world.against();
        const int mine = world.chosen, met = world.met;
        if ( !world.hosts( h, at, sea ) ) {
            printf( "WRONG: nobody to fight with: %d, %d of %d, day %d, place %d %d\n", world.against(), world.chosen, world.me, world.day, world.entered.row, world.entered.column ), ++wrong;
            return;
        }
        h4::World::Outcome o = {};
        o.fled = -1;
        for ( int k = 0; k < 2; ++k )
            for ( int i = 0; i < h4::STACKS; ++i )
                o.left[k][i] = h[k].stack[i].what == h4::NONE ? -1 : k ? 0 : h[k].stack[i].many;
        for ( int i = 0, before = 0; easy && i < h4::STACKS; ++i ) /* a hero may fall, but not the first of them */
            if ( const h4::Stack & k = h[0].stack[i]; k.what != h4::NONE && before++ && k.what & h4::HERO && rand() % 3 == 0 )
                o.left[0][i] = 0;
        if ( !easy ) {
            h4::Battle b;
            h4::Battle::Side side[2];
            for ( int k = 0; k < 2; ++k ) {
                memcpy( side[k].stack, h[k].stack, sizeof side[k].stack );
                side[k].luck = h[k].luck, side[k].morale = h[k].morale;
                side[k].drawn = k;
                side[k].form = k ? 0 : static_cast<uint8_t>( rand() % h4::FORMS );
            }
            static h4::Fort fort;
            if ( !fort.read( store, h[1].kind, h[1].walls ) )
                printf( "WRONG: %s\n", h4::lastError ), ++wrong;
            besieged += h[1].walls > 0;
            view.calm(); /* as Arena::open() does: on the largest maps there is no room else */
            const h4::Cell * const c = m.cell( at.row, at.column, at.level );
            if ( !b.open( world, side[0], side[1], static_cast<h4::Ground>( c ? std::min( c->ground & 31, 8 ) : 1 ), sea, rand() | 1, h[1].walls ? &fort : nullptr ) ) {
                printf( "WRONG: %s\n", h4::lastError ), ++wrong;
                return;
            }
            h4::World::Outcome quick = {}; /* RECKON=1: what the computers' battles without a field make of it */
            const bool compared = getenv( "RECKON" ) && world.reckon( quick );
            b.begin();
            const int who = h[1].player < h4::PLAYERS && against != h4::World::A_PLACE && rand() % 2; /* one side gives up, for gold or without it */
            const bool runs = !compared && ( gives < 0 ? rand() % 2 : gives ) && h[who].player < h4::PLAYERS && world.refuge( h[who].player ) >= 0;
            const bool pays = runs && ( ( who && against != h4::World::AN_ARMY ) || ( gives < 0 ? rand() % 2 : gives == 2 ) ) && h[1 - who].player < h4::PLAYERS;
            for ( int n = 0; b.acting() >= 0 && n < 4000; ++n ) {
                h4::Stack there[h4::STACKS];
                for ( int i = 0; i < h4::STACKS; ++i )
                    there[i] = { h4::NONE, 0 };
                for ( int i = 0; i < b.fighters(); ++i )
                    if ( const h4::Fighter & f = b.fighter( i ); f.side == who && f.slot < h4::STACKS && f.alive() )
                        there[f.slot] = { f.what, static_cast<uint16_t>( f.many ) };
                const int32_t price = pays ? world.ransom( there ) : 0;
                if ( runs && n > 3 && ( !who || pays || against == h4::World::AN_ARMY ) && b.binds() < 0 ) {
                    if ( pays && price <= 0 )
                        printf( "WRONG: nobody costs anything\n" ), ++wrong;
                    if ( pays && world.funds[h[who].player][h4::GOLD] < price )
                        world.funds[h[who].player][h4::GOLD] = price;
                    b.flee( who, price );
                    ransoms += pays;
                }
                else
                    b.think();
                b.forget();
            }
            o = b.outcome();
            b.close();
            view.regain();
            if ( compared ) {
                double had[2] = {}, left[2][2] = {};
                for ( int k = 0; k < 2; ++k )
                    for ( int i = 0; i < h4::STACKS; ++i )
                        if ( const h4::Stack & x = h[k].stack[i]; x.what != h4::NONE ) {
                            const double each = x.what & h4::HERO ? 400 : world.creature( x.what ).experience;
                            had[k] += each * x.many, left[0][k] += each * std::max<int>( 0, o.left[k][i] ), left[1][k] += each * std::max<int>( 0, quick.left[k][i] );
                        }
                printf( "RECKON walls %d had %.0f %.0f won %d %d left %.2f %.2f\n", h[1].walls, had[0], had[1], o.won, quick.won, left[0][o.won == 1] / had[o.won == 1], left[1][quick.won == 1] / had[quick.won == 1] );
            }
        }
        ++fights;
        victories += o.won == 0;
        fled += o.fled == 0;
        const int32_t left = o.left[0][0];
        const auto census = [&]() { /* of all who are on the map */
            int64_t n = 0;
            const auto adds = [&n]( const h4::Stack ( &s )[h4::STACKS] ) {
                for ( const h4::Stack & k : s )
                    n += k.what == h4::NONE ? 0 : k.many;
            };
            for ( int i = 0; i < world.armies(); ++i )
                if ( world.army( i ).there )
                    adds( world.army( i ).stack );
            for ( int i = 0; i < world.towns(); ++i )
                adds( world.town( i ).stack );
            return n;
        };
        int64_t before = census(), loser = o.fled >= 0 && o.paid ? world.funds[h[o.fled].player][h4::GOLD] : 0;
        for ( int k = 0; k < 2; ++k )
            for ( int i = 0; i < h4::STACKS; ++i )
                if ( o.left[k][i] >= 0 && !( h[k].stack[i].what & h4::HERO ) )
                    before -= std::max<int32_t>( 0, h[k].stack[i].many - o.left[k][i] );
        world.fought( o );
        if ( o.fled >= 0 && o.paid && ( census() < before || ( against == h4::World::AN_ARMY && world.funds[h[o.fled].player][h4::GOLD] != loser - o.paid ) ) )
            printf( "WRONG: who surrendered for %d (side %d, against %d) lost more: %lld of %lld\n", static_cast<int>( o.paid ), o.fled, against, static_cast<long long>( census() ), static_cast<long long>( before ) ), ++wrong;
        if ( world.against() != h4::World::PEACE )
            printf( "WRONG: the battle goes on\n" ), ++wrong;
        if ( against == h4::World::AN_ARMY && o.won != 1 && o.fled != 1 && world.army( met ).there )
            printf( "WRONG: the beaten army %d is there\n", met ), ++wrong;
        if ( o.won == 0 && ( !world.army( mine ).there || world.army( mine ).empty() ) )
            printf( "WRONG: the winner %d is gone, %d\n", mine, left ), ++wrong;
        if ( against != h4::World::A_GAME && o.won != 0 && o.fled != 0 && ( world.army( mine ).there || world.chosen >= 0 ) )
            printf( "WRONG: the beaten army %d is still there\n", mine ), ++wrong;
        if ( o.fled == 0 && against != h4::World::A_GAME && world.army( mine ).there && ( world.army( mine ).empty() || world.army( mine ).boat != 255 || !world.ways().there( world.army( mine ).at ) || world.ways().sea( world.army( mine ).at ) ) )
            printf( "WRONG: army %d fled to nowhere: empty %d, boat %d, %d %d %d up %d, there %d sea %d; won %d against %d, owner %d, who %x, chosen %d met %d\n", mine, world.army( mine ).empty(), world.army( mine ).boat, world.army( mine ).at.row, world.army( mine ).at.column, world.army( mine ).at.level, world.army( mine ).at.up, world.ways().there( world.army( mine ).at ), world.ways().sea( world.army( mine ).at ), o.won, against, world.army( mine ).owner, world.army( mine ).stack[0].what, world.chosen, met ), ++wrong;
        for ( int i = 0; i < world.armies(); ++i )
            if ( const h4::Army & a = world.army( i ); a.there && a.empty() && a.boat == 255 )
                printf( "WRONG: army %d is empty\n", i ), ++wrong;
        learn();
    };
    /* what the map's events do then, till there is nothing more */
    const auto happen = [&]( h4::Show & show, const char * const folder ) {
        own = true;
        for ( int n = 0; n < 400; ++n ) {
            learn();
            if ( world.against() != h4::World::PEACE && !world.heralds() )
                fight( rand() % 8 );
            else if ( world.busy() )
                world.stir();
            else {
                own = false;
                return;
            }
            if ( world.say->kind != h4::Say::NOTHING )
                hear( show, folder, false );
        }
        printf( "WRONG: the events never end\n" ), ++wrong;
        own = false;
    };

    if ( !strcmp( argv[3], "-loading" ) ) { /* -loading 0 SEED [FOLDER]: what is seen while something is loaded: the menu's picture and all of the campaigns' */
        view.rest();
        panel.close();
        std::set<std::string> bad;
        const size_t before = memoryNow;
        size_t most = 0;
        double worst = 0, least = 99;
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        for ( int which = h4::Loading::MENU; which < h4::Loading::PICTURES; ++which ) {
            h4::Loading l;
            memoryPeak = memoryNow;
            t = now();
            h3::paletteBegin();
            if ( !l.open( pack, which, screen, canvas ) ) {
                bad.insert( "it does not open: " + std::to_string( which ) );
                h3::paletteEnd( true );
                continue;
            }
            l.count();
            h3::paletteEnd( true );
            l.all();
            l.words( which < 0 ? "What maps there are.." : m.name, which < 0 ? "" : "144 x 144, two levels" );
            worst = std::max( worst, now() - t );
            least = std::min( least, static_cast<double>( h3::palettePsnr() ) );
            most = std::max( most, memoryPeak - before );
            int was = -1;
            l.part( 0, 40 );
            for ( uint32_t i = 0; i <= 50; ++i, was = l.filled() ) {
                if ( i == 25 )
                    l.part( 40, 100 );
                l.step( i % 25, 24 );
                if ( l.filled() < was )
                    bad.insert( "the bar goes back" );
                if ( i == 37 && folder )
                    picture( ( std::string( folder ) + "/l" + std::to_string( which + 1 ) + ".ppm" ).c_str() );
            }
            l.step( 1, 1 );
            static uint8_t was_[640 * 480];
            memcpy( was_, screen, sizeof was_ );
            l.all();
            if ( memcmp( was_, screen, sizeof was_ ) )
                bad.insert( "another when drawn anew: " + std::to_string( which ) );
            if ( which >= 0 && h4::Loading::of( h4::Loading::name( which ) ) != which )
                bad.insert( std::string( "not known: " ) + h4::Loading::name( which ) );
            l.close();
        }
        h4::menuPictureDrop();
        if ( memoryNow != before )
            bad.insert( "it keeps memory" );
        for ( const std::string & s : bad )
            printf( "WRONG: %s\n", s.c_str() );
        printf( "76 pictures, the worst %.0f ms, %.1f dB, %zu KB at most\n%zu wrong\n", worst, least, most >> 10, bad.size() );
        return !bad.empty();
    }
    if ( !strcmp( argv[3], "-front" ) ) { /* -front CLICKS SEED [FOLDER]: the main menu, clicked at random, and all the pointers */
        view.rest();
        panel.close();
        if ( !h4::Front::prepare( pack ) || !h4::Scroll::prepare( pack ) || !h4::Pointers::prepare( pack ) )
            return printf( "WRONG: %s\n", h4::lastError ), 1;
        std::set<std::string> bad;
        std::map<int, int> did;
        srand( static_cast<unsigned>( number( 5, 1 ) ) );
        const size_t before = memoryNow;
        h4::Front f;
        t = now();
        memoryPeak = memoryNow;
        h3::paletteBegin();
        if ( !f.open( pack, world, screen, canvas ) )
            return printf( "WRONG: %s\n", h4::lastError ), 1;
        const double opened = now() - t;
        f.count();
        h3::paletteEnd( true );
        t = now();
        f.all();
        printf( "menu: %.0f ms, a picture %.1f ms, %.1f dB, %zu KB, %zu at most\n", opened, now() - t, h3::palettePsnr(), ( memoryNow - before ) >> 10, ( memoryPeak - before ) >> 10 );
        int shots = 0, told = 0, rolled = 0;
        for ( int i = 0; i < number( 4, 300 ); ++i ) {
            const bool was[3] = { f.rolls(), f.asks(), f.tells() };
            const int x = i % 3 ? 480 + rand() % 160 : rand() % 640, y = rand() % 480;
            f.point( x, y );
            const h4::Front::Did d = i % 7 == 6 ? f.key( "\n\x1bnloq"[rand() % 6] ) : f.click( x, y );
            ++did[d];
            for ( int k = rand() % 40; k--; )
                f.step( 1000 + i * 2000 + ( 40 - k ) * 45 );
            told += f.tells();
            rolled += f.rolls();
            wrong += tipped( store, f );
            if ( const char * const w = f.wrong() )
                bad.insert( w );
            memcpy( again, screen, sizeof screen );
            f.all();
            if ( memcmp( again, screen, sizeof screen ) ) {
                const int k = static_cast<int>( std::mismatch( screen, screen + sizeof screen, again ).first - screen );
                bad.insert( "it is another when drawn anew: from " + std::to_string( k % 640 ) + "," + std::to_string( k / 640 ) );
            }
            if ( argc > 6 && ( i == 0 || was[0] != f.rolls() || was[1] != f.asks() || was[2] != f.tells() ) && shots < 9 )
                picture( ( std::string( argv[6] ) + "/front" + std::to_string( shots++ ) + ".ppm" ).c_str() );
        }
        f.close();
        h4::menuPictureDrop();
        if ( memoryNow > before + 131072 + 16 )
            bad.insert( "it keeps memory" );
        h4::Pointers p;
        if ( !p.open( pack ) )
            return printf( "WRONG: %s\n", h4::lastError ), 1;
        printf( "pointers: %zu KB\n", ( memoryNow - before ) >> 10 );
        memset( screen, h3::paletteNearest( 90, 120, 90 ), sizeof screen );
        for ( int k = 0; k < h4::Pointers::WHICH; ++k )
            for ( int n = 0; n < ( !k ? 1 : k == h4::Pointers::SCROLLS ? 8 : k > h4::Pointers::SCROLLS ? 1 : 4 ); ++n ) {
                static uint8_t px[h4::Pointers::HIGH][h4::Pointers::WIDE];
                int w = 0, h = 0, x = 0, y = 0, some = 0;
                if ( !p.made( static_cast<h4::Pointers::Which>( k ), n, canvas, px[0], w, h, x, y ) || w > h4::Pointers::WIDE || h > h4::Pointers::HIGH || x >= w || y >= h )
                    bad.insert( "pointer " + std::to_string( k ) + " is none" );
                for ( int j = 0; j < h; ++j )
                    for ( int i = 0; i < w; ++i )
                        if ( px[j][i] != 255 )
                            screen[( 6 + k * 50 + j ) * 640 + 10 + n * 70 + i] = px[j][i], ++some;
                if ( some < 20 )
                    bad.insert( "pointer " + std::to_string( k ) + " is empty" );
                screen[( 6 + k * 50 + y ) * 640 + 10 + n * 70 + x] = 255;
            }
        if ( argc > 6 )
            picture( ( std::string( argv[6] ) + "/pointers.ppm" ).c_str() );
        for ( const std::string & s : bad )
            printf( "WRONG: %s\n", s.c_str() ), ++wrong;
        printf( "%d rolled, %d told, %d scenarios, %d loads, %d settings, %d quits\n%d wrong\n", rolled, told, did[1], did[2], did[3], did[4], wrong );
        return wrong;
    }
    if ( !strcmp( argv[3], "-points" ) ) { /* -points TIMES SEED [FOLDER]: what the pointer tells is what a click does */
        srand( static_cast<unsigned>( number( 5, 1 ) ) );
        h4::Show show;
        show.open( view, m, screen, canvas );
        framed( show );
        world.lift( true );
        int seen[8][4] = {};
        double all = 0, worst = 0;
        int coloured = 0;
        const int times = number( 4, 300 );
        for ( int i = 0; i < times; ++i ) {
            if ( i % 25 == 0 ) {
                const int a = world.nextArmy( rand() % std::max( 1, world.armies() ) );
                if ( a < 0 )
                    break;
                world.choose( a );
                const h4::Spot & at = world.army( a ).at;
                show.go( m.x( at.row, at.column ) - 320 + rand() % 400 - 200, m.y( at.row, at.column ) - 240 + rand() % 300 - 150, at.level );
            }
            const int x = show.x() + rand() % 640, y = show.y() + rand() % 480, level = show.level();
            hinted( [&]( const bool held, char * const to, const uint32_t room ) {
                int actor = -1;
                to[0] = 0;
                if ( i % 2 )
                    return panel.hint( 392 + i * 37 % 248, i * 53 % 480, held, to, room );
                h4::Spot at;
                if ( const h4::Thing * const on = view.under( x, y, &actor ) )
                    world.tellThing( *on, held, to, room );
                if ( !to[0] && world.aim( x, y, level, at ) )
                    world.tellGround( at, held, to, room );
            }, [&]() { show.all(); }, x - show.x(), y - show.y() );
            int days = 0, days2 = 0;
            t = now();
            const h4::World::Points p = world.points( x, y, level, days );
            const double took = now() - t;
            all += took;
            worst = std::max( worst, took );
            ++seen[p][days];
            h4::Spot to;
            if ( rand() % 2 )
                continue; /* and then the next one asks what is remembered */
            const h4::Army & a = world.army( world.chosen );
            const bool aims = world.aim( x, y, level, to ), goes = aims && !to.is( a.at ) && world.plan( to );
            uint32_t near[8] = {};
            if ( goes )
                world.menace( near );
            if ( goes && std::any_of( near, near + 8, []( const uint32_t k ) { return k; } ) && ++coloured && argc > 6 && coloured < 9 ) {
                show.go( m.x( to.row, to.column ) - 200, m.y( to.row, to.column ) - 240, to.level );
                show.all();
                picture( ( std::string( argv[6] ) + "/way" + std::to_string( coloured ) + ".ppm" ).c_str() );
            }
            if ( p != h4::World::P_ARROW && !goes )
                printf( "WRONG: pointer %d at %d %d, and there is no way\n", p, to.row, to.column ), ++wrong;
            if ( goes && world.points( x, y, level, days2 ) != p )
                printf( "WRONG: pointer %d at %d %d is another when asked again\n", p, to.row, to.column ), ++wrong;
            if ( days != days2 && goes )
                printf( "WRONG: %d days at %d %d, then %d\n", days, to.row, to.column, days2 ), ++wrong;
        }
        printf( "pointers:" );
        for ( const auto & r : seen )
            printf( " %d/%d/%d/%d", r[0], r[1], r[2], r[3] );
        printf( "; %.2f ms, at most %.1f; %d ways past enemies\n%d wrong\n", all / times, worst, coloured, wrong );
        return wrong;
    }
    if ( !strcmp( argv[3], "-atlas" ) ) { /* -atlas CLICKS SEED [FOLDER]: the view of the world, clicked at random: what is moved is as if drawn anew */
        const int clicks = number( 4, 60 );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        srand( static_cast<unsigned>( number( 5, 1 ) ) );
        world.lift( rand() % 3 == 0 );
        std::set<std::string> bad;
        static h4::Atlas atlas;
        static uint8_t moved[sizeof screen];
        const size_t before = memoryNow - view.holds();
        memoryPeak = memoryNow;
        const h4::Spot & at = world.army( 0 ).at;
        view.missing = 0;
        t = now();
        h3::paletteBegin();
        if ( !atlas.open( pack, m, world, view, panel, m.x( at.row, at.column ), m.y( at.row, at.column ), at.level, screen, canvas ) )
            return printf( "WRONG: %s\n", h4::lastError ), 1;
        view.rest();
        panel.close();
        if ( !atlas.frame() || !view.wake( groundKb * 1024, ringKb * 1024 ) )
            return printf( "WRONG: %s\n", h4::lastError ), 1;
        atlas.all();
        const double opened = now() - t;
        double slowest = 0, whole_[3] = {};
        int parts = 0;
        const auto finish = [&]() {
            const double from = now();
            for ( bool more = true; more; ++parts ) {
                t = now();
                more = atlas.step( 1 );
                slowest = std::max( slowest, now() - t );
            }
            double & w = whole_[atlas.zoom() == 2 ? 0 : atlas.zoom() == 4 ? 1 : 2];
            w = std::max( w, now() - from );
        };
        finish();
        int shot = 0;
        for ( int i = 0; i < clicks && bad.empty(); ++i ) {
            const int how = rand() % 10, x = rand() % 640, y = rand() % 480, zoom = atlas.zoom();
            if ( rand() % 3 )
                finish();
            else
                atlas.step( 1 );
            if ( folder && shot < 12 && ( i < 2 || zoom != atlas.zoom() || i % 7 == 0 ) )
                picture( ( std::string( folder ) + "/atlas" + std::to_string( shot++ ) + ".ppm" ).c_str() );
            if ( how < 2 )
                atlas.key( "124u<>^v"[rand() % 8] );
            else if ( atlas.point( x, y ), atlas.click( x, y ) == h4::Atlas::STAYS ) {
                for ( int k = rand() % 6; k--; )
                    atlas.drag( x + rand() % 200 - 100, y + rand() % 200 - 100 );
                atlas.drop();
            }
            wrong += tipped( store, atlas );
            if ( const char * const w = atlas.wrong() )
                bad.insert( w );
            if ( i % 3 )
                continue;
            finish(); /* another way to the same place */
            memcpy( moved, screen, sizeof screen );
            atlas.renew();
            finish();
            atlas.all();
            if ( memcmp( moved, screen, sizeof screen ) ) {
                size_t k = 0, many = 0;
                for ( size_t p = sizeof screen; p--; )
                    if ( moved[p] != screen[p] )
                        k = p, ++many;
                bad.insert( "it is another when drawn anew: " + std::to_string( many ) + " pixels, the first at " + std::to_string( k % 640 ) + "," + std::to_string( k / 640 ) );
                if ( folder ) {
                    picture( ( std::string( folder ) + "/new.ppm" ).c_str() );
                    memcpy( screen, moved, sizeof screen );
                    picture( ( std::string( folder ) + "/was.ppm" ).c_str() );
                }
            }
        }
        const int marks = atlas.marks();
        atlas.close();
        view.rest();
        if ( !panel.open( pack, m, view, world ) || !view.wake( groundKb * 1024, ringKb * 1024 ) )
            bad.insert( "the map does not come back" );
        if ( memoryNow - view.holds() > before + 20000 )
            bad.insert( "it keeps memory: " + std::to_string( memoryNow - view.holds() - before ) );
        for ( const std::string & b : bad )
            printf( "WRONG: %s\n", b.c_str() ), ++wrong;
        printf( "%d signs, open in %.0f ms, %.1f dB, the map in %.0f, %.0f and %.0f ms, a step %.0f ms, %zu KB\n%d wrong\n", marks, opened, h3::palettePsnr(), whole_[0], whole_[1], whole_[2], slowest, memoryPeak >> 10, wrong );
        return wrong;
    }
    if ( !strcmp( argv[3], "-options" ) ) { /* -options CLICKS SEED [FOLDER]: the settings, over the map and over a battle, clicked at random */
        const int clicks = number( 4, 300 );
        srand( static_cast<unsigned>( number( 5, 1 ) ) );
        view.rest();
        panel.close();
        std::set<std::string> bad;
        for ( int round = 0; round < 8; ++round ) {
            const bool battle = round & 1;
            const h4::Habits was = h4::habits;
            const size_t before = memoryNow;
            h4::Options o;
            t = now();
            h3::paletteBegin();
            if ( !o.open( pack, battle, screen, canvas ) )
                return printf( "WRONG: %s\n", h4::lastError ), 1;
            const double opened = now() - t;
            o.all();
            h3::paletteEnd( true );
            t = now();
            o.all();
            if ( round < 2 )
                printf( "settings %d: %.0f ms, a picture %.1f ms, %.1f dB, %zu KB\n", round, opened, now() - t, h3::palettePsnr(), ( memoryNow - before ) >> 10 );
            h4::Options::Did did = h4::Options::STAYS;
            int i = 0;
            for ( ; i < clicks && did == h4::Options::STAYS; ++i ) {
                wrong += tipped( store, o );
                if ( const char * const w = o.wrong() )
                    bad.insert( w );
                did = o.click( rand() % 640, rand() % 480 );
                if ( did == h4::Options::STAYS && rand() % 2 )
                    o.drag( rand() % 640, rand() % 480 );
                if ( did != h4::Options::STAYS && i < clicks * 2 / 3 && round < 6 )
                    did = h4::Options::STAYS, o.all();
                memcpy( again, screen, sizeof screen );
                o.all();
                if ( did == h4::Options::STAYS && memcmp( again, screen, sizeof screen ) )
                    {
                    size_t k = 0;
                    while ( again[k] == screen[k] )
                        ++k;
                    bad.insert( "the picture of " + std::to_string( battle ) + " is another when drawn anew: " + std::to_string( k % 640 ) + "," + std::to_string( k / 640 ) );
                }
                const h4::Habits & h = h4::habits;
                if ( h.sound > 10 || h.music > 10 || h.fight >= h4::Habits::OFF || h.army >= h4::Habits::OFF || h.others > h4::Habits::OFF )
                    bad.insert( "a slider is off its way" );
                if ( argc > 6 && ( i == 0 || i == 60 ) && round < 2 )
                    picture( ( std::string( argv[6] ) + "/options" + std::to_string( round ) + "_" + std::to_string( i ) + ".ppm" ).c_str() );
            }
            if ( did == h4::Options::STAYS )
                did = o.key( round & 2 ? 27 : '\n' );
            if ( did == h4::Options::STAYS )
                bad.insert( "it does not close" );
            else if ( round & 2 && i == clicks && memcmp( &was, &h4::habits, sizeof was ) )
                bad.insert( "Cancel keeps what was changed" );
            o.close();
            if ( memoryNow != before )
                bad.insert( "it keeps memory" );
        }
        { /* the board's own settings: the window for loading with other words (what is in it on the board: src/heroes4/app/board.cpp) */
            static h4::Board b;
            static const h4::Board::Line LINE[] = { { "FPS Line", "Off" }, { "Card Icon", "On" }, { "Brightness", "5" }, { "Mouse Speed", "5" }, { "Sound Output", "Board" }, { "Frequency", "504 MHz" }, { "Date", "29.12.2026" }, { "Information", "" }, { "Restart", "" }, { "\xCF\xF0\xEE\xF8\xE8\xE2\xEA\xE0 \xEF\xEE USB", "126 \xCC\xC3\xF6" } };
            static const char * const HEAD = "\xCD\xE0\xF1\xF2\xF0\xEE\xE9\xEA\xE8 \xEF\xEB\xE0\xF2\xFB";
            const size_t before = memoryNow;
            t = now();
            h3::paletteBegin();
            if ( !b.open( pack, HEAD, LINE, 10, "OK", nullptr, screen, canvas ) )
                return printf( "WRONG: %s\n", h4::lastError ), 1;
            const double opened = now() - t;
            b.all();
            h4::Notice::count( pack, canvas );
            h3::paletteEnd( true );
            b.all();
            printf( "the board: %.0f ms, %.1f dB, %zu KB\n", opened, h3::palettePsnr(), ( memoryNow - before ) >> 10 );
            static h4::Say s;
            s = {};
            for ( int i = 0, shown = 0; i < clicks; ++i ) {
                if ( const char * const w = b.wrong() )
                    bad.insert( w );
                const int x = rand() % 640, y = rand() % 480;
                if ( b.asks() ) {
                    b.point( x, y );
                    int is = b.clicked( x, y );
                    if ( is < 0 && rand() % 8 == 0 )
                        is = b.keyed( rand() % 2 );
                    b.answers( is );
                }
                else if ( const int at = b.at( x, y ); at >= 0 && at < h4::Board::YES )
                    b.choose( at ), b.again( at );
                else if ( at == h4::Board::NOTHING && rand() % 4 == 0 ) {
                    s.kind = rand() % 2 ? h4::Say::ASKS : h4::Say::TELLS;
                    s.x = 320, s.y = 240;
                    snprintf( s.title, sizeof s.title, "Frequency" );
                    snprintf( s.text, sizeof s.text, "Restart the board with these clocks now? You will be asked to confirm them. If you cannot, switch the board off and on: the clocks of now come back." );
                    if ( !b.ask( s ) )
                        bad.insert( h4::lastError );
                    ++shown;
                }
                else if ( rand() % 9 == 0 )
                    b.fill( "Frequency", LINE, 1 + rand() % 11 % 10, "OK", rand() % 2 ? "Cancel" : nullptr ), b.all();
                memcpy( again, screen, sizeof screen );
                b.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    bad.insert( "the board's window is another when drawn anew" );
                if ( argc > 6 && ( i == 0 || shown == 1 ) )
                    picture( ( std::string( argv[6] ) + "/board" + std::to_string( shown ) + ".ppm" ).c_str() ), shown += shown == 1;
            }
            b.close();
            if ( memoryNow != before )
                bad.insert( "the board's window keeps memory" );
        }
        for ( int step = 1; step <= h4::Habits::OFF; ++step )
            if ( h4::Habits::pace( step, 1 ) <= h4::Habits::pace( step - 1, 1 ) || h4::Habits::pace( 1, 1 ) != 256 )
                bad.insert( "faster is slower" );
        for ( const std::string & w : bad )
            printf( "WRONG: %s\n", w.c_str() ), ++wrong;
        printf( "%d wrong\n", wrong );
        return wrong != 0;
    }
    if ( !strcmp( argv[3], "-arena" ) ) { /* -arena BATTLES SEED [FOLDER]: battles as they are seen, half of them clicked at random, against pictures drawn anew */
        h4::Pack own;
        const char * const ownFile = getenv( "OWN" ) ? getenv( "OWN" ) : "build-host/h4own.bin";
        const uint32_t ownSize = ( getenv( "OWNMB" ) ? atoi( getenv( "OWNMB" ) ) : 192 ) << 20; /* a small one is soon full */
        if ( !own.open( ownFile, store, ownSize ) )
            return printf( "%s\n", h4::lastError ), 1;
        int creatures = 0;
        while ( creatures < world.creatures() && world.creature( creatures ).word[0] && world.creature( creatures ).health )
            ++creatures;
        uint32_t seed = static_cast<uint32_t>( number( 5, 1 ) );
        const auto chance = [&seed]( const int n ) {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        };
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        panel.close();
        static h4::Arena arena;
        std::set<std::string> bad;
        std::map<std::string, int> chosen;
        int asked = 0, told = 0, paid = 0, away = 0;
        for ( auto & f : world.funds )
            f[h4::GOLD] = 200000;
        for ( uint32_t h = 1; h < m.heroes; h += 2 ) { /* and what fighters know, some of it, the others */
            m.hero[h].skill[h4::skill::ARCHERY] = static_cast<uint8_t>( chance( 6 ) );
            m.hero[h].skill[h4::skill::FIGHTING] = static_cast<uint8_t>( chance( 6 ) );
        }
        for ( uint32_t h = 0; h < m.heroes; h += 2 ) { /* half of the heroes know everything there is */
            std::fill( std::begin( m.hero[h].skill ), std::end( m.hero[h].skill ), static_cast<uint8_t>( 5 ) );
            for ( int i = 0; i < world.spells(); ++i )
                if ( world.spell( i ).is( h4::TEACHABLE ) )
                    world.learnSpell( static_cast<int>( h ), i );
            world.rests( static_cast<int>( h ) );
        }
        int details = 0;
        for ( int k = 0; k < number( 4, 4 ); ++k ) {
            h4::Arena::Foe foe[2];
            const bool plays = k % 2 == 0;
            for ( int side = 0; side < 2; ++side ) {
                const int n = 1 + chance( h4::STACKS );
                foe[side].player = static_cast<uint8_t>( side ? chance( 3 ) ? chance( 6 ) : h4::NOBODY : chance( 6 ) );
                foe[side].mine = !side && plays;
                for ( int i = 0; i < h4::STACKS; ++i ) {
                    h4::Stack & to = foe[side].army.stack[i];
                    to = { h4::NONE, 0 };
                    if ( i >= n )
                        continue;
                    const int c = chance( creatures );
                    to = { static_cast<uint16_t>( c ), static_cast<uint16_t>( std::max( 1, ( side && k % 4 == 2 ? 1300 : 4000 ) / n / std::max<int>( 1, world.creature( c ).experience ) ) ) };
                    if ( !chance( 3 ) && m.heroes )
                        to = { static_cast<uint16_t>( h4::HERO | chance( static_cast<int>( m.heroes ) ) ), 1 };
                }
            }
            if ( const char * const w = getenv( "WALLS" ); w ? atoi( w ) : chance( 2 ) ) { /* a siege */
                foe[1].kind = static_cast<uint8_t>( chance( h4::TOWNS + 1 ) );
                foe[1].walls = static_cast<uint8_t>( foe[1].kind == h4::TOWNS ? 2 : w && atoi( w ) < 4 ? atoi( w ) : 1 + chance( 3 ) );
                foe[1].army.drawn = true;
                if ( plays && !chance( 3 ) ) { /* the player is the one inside */
                    foe[0].mine = false;
                    foe[1].mine = true;
                }
            }
            const bool gives = getenv( "GIVEUP" ) != nullptr; /* the player's few with a hero, led by the computer, against many: they are told to give up */
            if ( gives && world.towns() && m.heroes ) {
                foe[0].mine = true, foe[1].mine = false;
                foe[1].walls = 0, foe[1].kind = 0;
                foe[0].player = 0, foe[1].player = static_cast<uint8_t>( k % 4 == 3 ? h4::NOBODY : 1 );
                world.setup.level = 2;
                const_cast<h4::Thing &>( m.thing[world.town( chance( world.towns() ) ).thing] ).owner = 0;
                for ( h4::Stack & s : foe[0].army.stack )
                    if ( s.what != h4::NONE )
                        s.many = static_cast<uint16_t>( s.what & h4::HERO ? 1 : std::max( 1, s.many / 12 ) );
                foe[0].army.stack[0] = { static_cast<uint16_t>( h4::HERO | chance( static_cast<int>( m.heroes ) ) ), 1 };
            }
            if ( plays && getenv( "PERSONS" ) ) /* two persons at one board */
                foe[0].mine = foe[1].mine = true;
            h4::Spot at = {};
            for ( const h4::Cell * c = nullptr; !c || ( c->over >> 2 & 3 ); c = m.cell( at.row, at.column, at.level ) )
                at = { static_cast<int16_t>( chance( m.size ) ), static_cast<int16_t>( chance( m.size ) ), static_cast<uint8_t>( chance( m.levels ) ), false };
            if ( !view.wake( groundKb * 1024, ringKb * 1024 ) )
                return printf( "%s\n", h4::lastError ), 1;
            own.made = 0;
            if ( !own.room( 32u << 20 ) )
                printf( "the figures' file begins anew\n" );
            memoryPeak = memoryNow;
            view.rest();
            const size_t before = memoryNow;
            view.wake( groundKb * 1024, ringKb * 1024 );
            memoryPeak = 0;
            const uint32_t offered = arena.offered;
            t = now();
            h3::paletteBegin();
            if ( !arena.open( own, pack, view, m, world, foe[0], foe[1], at, false, seed | 1, screen, canvas ) )
                return printf( "%s\n", h4::lastError ), 1;
            const double opened = now() - t;
            world.setup.level = static_cast<uint8_t>( k % 5 );
            arena.count();
            arena.all();
            h3::paletteEnd( true );
            t = now();
            arena.all();
            const double first = now() - t, psnr = h3::palettePsnr();
            uint32_t ms = 1000;
            int frames = 0, clicks = 0, shots = 0, cast = -1;
            h4::Habits & like = h4::habits;
            like.grid = k & 1, like.shade = k % 3 != 2, like.damage = k % 5 != 3, like.deaths = k % 5 != 4, like.words = k % 5 != 2;
            if ( k % 4 == 3 ) { /* only how it ends */
                int thoughts = 0;
                while ( arena.battle().over() == h4::Battle::GOES_ON && ++thoughts < 20000 )
                    arena.rush();
                if ( thoughts >= 20000 )
                    bad.insert( "a quick battle has no end" );
            }
            double steps = 0, worst = 0;
            const auto keep = [&]() {
                if ( folder && shots < 24 )
                    picture( ( std::string( folder ) + "/a" + std::to_string( k ) + "_" + std::to_string( shots++ ) + ".ppm" ).c_str() );
            };
            for ( ;; ++frames, ms += 40 ) {
                t = now();
                const bool goes = arena.step( ms );
                steps += now() - t;
                worst = std::max( worst, now() - t );
                if ( !goes )
                    break;
                if ( frames > 40000 ) {
                    const h4::Battle & b = arena.battle();
                    printf( "no end: battle %d, turn %d, gate %d of %d, acts %d\n", k, b.turn(), b.gate().left, b.gate().most, b.acting() );
                    printf( "clicks %d, over %d, acts:", clicks, b.over() );
                    for ( int i = 0; i < b.acts(); ++i )
                        printf( " %d(%d,%d)", b.act( i ).kind, b.act( i ).who, b.act( i ).whom );
                    puts( "" );
                    for ( int i = 0; i < b.fighters(); ++i )
                        if ( const h4::Fighter & f = b.fighter( i ); f.alive() )
                            printf( "  %d side %d: %s %d,%d foot %d tower %d many %d shots %d speed %d bound %d\n", i, b.commander( i ), f.hero() ? "hero" : world.creature( f.what ).word, f.row, f.column, f.foot, f.tower, f.many, f.shots, f.move, f.ill[h4::BOUND] );
                    bad.insert( "no end" );
                    break;
                }
                if ( frames % 97 == 5 ) {
                    memcpy( again, screen, sizeof screen );
                    arena.all();
                    if ( memcmp( again, screen, sizeof screen ) ) {
                        size_t i = 0;
                        while ( again[i] == screen[i] )
                            ++i;
                        if ( folder ) {
                            picture( ( std::string( folder ) + "/new.ppm" ).c_str() );
                            memcpy( screen, again, sizeof screen );
                            picture( ( std::string( folder ) + "/was.ppm" ).c_str() );
                            arena.all();
                        }
                        bad.insert( "the picture is another when drawn anew: " + std::to_string( i % 640 ) + "," + std::to_string( i / 640 ) + " in " + std::to_string( k ) + " at " + std::to_string( ms ) );
                    }
                }
                if ( gives && frames == 20 )
                    arena.runs( true );
                if ( arena.asks() && chance( 6 ) == 0 ) {
                    ++asked;
                    if ( folder && asked < 12 )
                        picture( ( std::string( folder ) + "/ask" + std::to_string( asked ) + ".ppm" ).c_str() );
                    arena.key( chance( 2 ) ? '\n' : 27 );
                    continue;
                }
                if ( plays && !arena.plays() && chance( 3 ) == 0 ) {
                    const int x = chance( 640 ), y = chance( 480 );
                    /* a spell, as if it came from the book; its target is looked for by clicks */
                    if ( clicks < 1500 && chance( 3 ) == 0 )
                        for ( int i = 0, any = chance( world.spells() ); i < world.spells(); ++i ) {
                            const int spell = ( any + i ) % world.spells();
                            if ( arena.battle().acting() < 0 || !foe[arena.battle().commander( arena.battle().acting() )].mine || arena.battle().rages( arena.battle().acting() ) || !arena.battle().canCast( spell ) )
                                continue;
                            arena.choose( spell );
                            for ( int n = 0; n < 300 && !arena.plays(); ++n ) {
                                arena.click( chance( 554 ), chance( 480 ) );
                                if ( n == 5 )
                                    keep();
                            }
                            chosen[world.spell( spell ).name] += arena.plays();
                            cast = arena.plays() ? frames : cast;
                            if ( cast == frames && folder )
                                printf( "%d: %s, the pictures from %d on\n", k, world.spell( spell ).name, shots );
                            if ( !arena.plays() )
                                arena.key( 27 );
                            break;
                        }
                    if ( arena.plays() )
                        continue;
                    arena.point( x, y );
                    if ( clicks % 10 == 0 )
                        hinted( [&]( const bool held, char * const to, const uint32_t room ) { arena.hint( x, y, held, to, room ); }, [&]() { arena.all(); }, x, y );
                    bool about = false;
                    for ( int n = 0; clicks % 7 == 3 && n < 300 && !arena.asks() && !about; ++n )
                        about = arena.ask( chance( 531 ), chance( 480 ) );
                    if ( about ) { /* the window about who stands there. DETAILS: a folder for their pictures */
                        ++details;
                        arena.step( ms );
                        memcpy( again, screen, sizeof screen );
                        if ( const char * const w = arena.wrong() )
                            bad.insert( w );
                        if ( getenv( "DETAILS" ) && details % 3 == 1 && details < 200 )
                            picture( ( std::string( getenv( "DETAILS" ) ) + "/d" + std::to_string( details / 3 ) + ".ppm" ).c_str() );
                        arena.all();
                        if ( memcmp( again, screen, sizeof screen ) )
                            bad.insert( "a fighter's window is another when drawn anew" );
                        if ( details % 25 == 0 )
                            wrong += heard( "detail", arena );
                        const uint32_t late = 40u * chance( 200 );
                        for ( uint32_t to = ms + late; ms < to; ms += 40 )
                            arena.step( ms );
                        for ( int n = 0; n < 4 && arena.asks(); ++n ) {
                            const int x_ = chance( 554 ), y_ = chance( 480 );
                            hinted( [&]( const bool held, char * const to, const uint32_t room ) { arena.hint( x_, y_, held, to, room ); }, [&]() { arena.all(); }, x_, y_ );
                            arena.wheel( chance( 2 ) ? 1 : -1 );
                            arena.click( x_, y_ );
                        }
                        if ( arena.asks() )
                            chance( 2 ) ? static_cast<void>( arena.key( 27 ) ) : static_cast<void>( arena.ask( x, y ) );
                        if ( arena.asks() )
                            bad.insert( "a fighter's window stays" );
                        arena.point( x, y );
                    }
                    uint8_t px[40 * 40];
                    int w, h, ax, ay;
                    if ( !arena.pointerRead( arena.pointer(), px, 40, w, h, ax, ay ) )
                        bad.insert( "a pointer is missing: " + std::to_string( arena.pointer() ) );
                    ++clicks;
                    if ( arena.pointer() && chance( 4 ) == 0 ) {
                        ms += 40;
                        arena.step( ms );
                    }
                    if ( clicks > 1500 )
                        arena.key( 27 ), arena.runs( true ); /* a question may be open yet */
                    else if ( x < 554 || chance( 30 ) == 0 )
                        arena.click( x, y );
                }
                if ( folder ? ( cast >= 0 && ( frames == cast + 14 || frames == cast + 26 || frames == cast + 45 ) ) || ( getenv( "OFTEN" ) && frames % 211 == 100 ) : false )
                    keep();
                if ( const char * const w = arena.wrong() )
                    bad.insert( w );
                arena.sets();
            }
            keep();
            arena.results();
            h3::paletteBegin();
            arena.all();
            h3::paletteEnd( true );
            arena.all();
            shots = std::min( shots, 23 );
            keep();
            paid += arena.battle().paid() > 0;
            away += arena.battle().fled() >= 0;
            told += static_cast<int>( arena.offered - offered );
            printf( "battle %d: opened in %.0f ms, new %u, memory %zu KB at most; a picture %.1f ms, %.1f dB; %d frames of %.2f ms, worst %.0f; turns %d, thoughts %u ms, won %d, missing %u, cramped %u\n", k, opened, own.made, ( memoryPeak - before ) >> 10, first,
                    psnr, frames, steps / std::max( frames, 1 ), worst, arena.battle().turn(), arena.slowest, arena.won(), arena.missing, arena.cramped );
            if ( arena.missing )
                bad.insert( "a picture is missing" );
            arena.key( '\n' );
            if ( !arena.leaves() )
                bad.insert( "it does not end" );
            arena.close();
            if ( memoryNow != before )
                bad.insert( "it keeps memory " + std::to_string( memoryNow - before ) );
        }
        printf( "%d windows about fighters\n", details );
        printf( "asked %d times, %d told to give up, %d paid, %d away\n", asked, told, paid, away );
        printf( "cast by hand:" );
        for ( const auto & c : chosen )
            printf( " %s %d,", c.first.c_str(), c.second );
        printf( "\n" );
        for ( const std::string & w : bad )
            printf( "WRONG: %s\n", w.c_str() ), ++wrong;
        printf( "%d wrong\n", wrong );
        return wrong;
    }
    if ( !strcmp( argv[3], "-book" ) ) { /* -book CLICKS SEED [FOLDER]: the book of heroes who know all, and of the map's own */
        uint32_t seed = static_cast<uint32_t>( number( 5, 1 ) );
        const auto chance = [&seed]( const int n ) {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        };
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        for ( uint32_t h = 0; h < m.heroes; h += 2 ) {
            std::fill( std::begin( m.hero[h].skill ), std::end( m.hero[h].skill ), static_cast<uint8_t>( 5 ) );
            for ( int i = 0; i < world.spells(); ++i )
                if ( world.spell( i ).is( h4::TEACHABLE ) )
                    world.learnSpell( static_cast<int>( h ), i );
            world.rests( static_cast<int>( h ) );
            /* and all wands and potions, as far as they go */
            const uint16_t of = static_cast<uint16_t>( h4::OF_HERO | h );
            int wands = 0;
            for ( int relic = 0; relic < 230 && h < 40; ++relic ) {
                uint8_t from, to;
                if ( !world.common( relic ) )
                    continue;
                if ( !world.places( relic, from, to ) )
                    from = 1, to = 0;
                world.hand( relic, of );
                bool wand = false, bottle = false;
                for ( int i = 0; i < world.spells() && !bottle; ++i )
                    bottle = world.holds( static_cast<int>( h ), i, false ) == static_cast<int>( world.relics() ) - 1;
                for ( int at = from; at <= to && !bottle && wands <= static_cast<int>( h ) / 2 % 3 && !wand; ++at )
                    if ( world.puts( world.relics() - 1, of, static_cast<uint8_t>( at ) ) ) {
                        for ( int i = 0; i < world.spells() && !wand; ++i )
                            wand = world.holds( static_cast<int>( h ), i, true ) == static_cast<int>( world.relics() ) - 1;
                        if ( !wand )
                            world.puts( world.relics() - 1, of, h4::SACK );
                    }
                wands += wand;
            }
        }
        panel.close();
        view.rest(); /* as beside a town */
        static h4::Book book;
        static h4::Battle fight;
        const size_t before = memoryNow;
        int shots = 0, clicks = 0, casts = 0, books = 0, most = 0, told_ = 0;
        std::set<std::string> bad;
        for ( int k = 0; k < 9 && m.heroes; ++k ) {
            h4::Stack of = { h4::NONE, 0 }; /* the last ones are creatures that cast */
            for ( int c = chance( world.creatures() ), n = 0; k > 5 && of.what == h4::NONE && n < world.creatures(); ++n, c = ( c + 1 ) % world.creatures() )
                if ( uint8_t can[26] = {}; h4::Battle::taught( world, c, can ) )
                    of = { static_cast<uint16_t>( c ), static_cast<uint16_t>( 1 + chance( 50 ) ) };
            const int hero = k > 5 ? -1 : k < 2 ? 0 : chance( static_cast<int>( m.heroes ) );
            const bool battle_ = k % 2 == 0 && k < 6;
            h4::Battle::Side side[2];
            for ( auto & a : side )
                std::fill( std::begin( a.stack ), std::end( a.stack ), h4::Stack{ h4::NONE, 0 } );
            side[0].stack[0] = { static_cast<uint16_t>( h4::HERO | hero ), 1 };
            side[1].stack[0] = { 0, 20 };
            if ( battle_ ) {
                if ( !fight.open( world, side[0], side[1], static_cast<h4::Ground>( 1 ), false, seed | 1 ) )
                    return printf( "%s\n", h4::lastError ), 1;
                fight.begin();
                for ( int n = 0; n < 50 && fight.acting() >= 0 && !fight.fighter( fight.acting() ).hero(); ++n )
                    fight.defend(), fight.forget();
                fight.forget();
                if ( fight.acting() < 0 ) {
                    fight.close();
                    continue;
                }
            }
            const size_t beside = memoryNow;
            memoryPeak = memoryNow;
            h3::paletteBegin();
            t = now();
            if ( !book.open( pack, world, battle_ ? &fight : nullptr, hero, screen, canvas, of ) )
                return printf( "%s\n", h4::lastError ), 1;
            const double opened = now() - t;
            book.all();
            h3::paletteEnd( true );
            t = now();
            book.all();
            printf( "book %d: %d spells, opened in %.0f ms, %zu KB, drawn in %.1f ms, %.1f dB\n", k, book.entries(), opened, ( memoryPeak - beside ) >> 10, now() - t, h3::palettePsnr() );
            ++books;
            if ( k > 5 && !book.entries() )
                bad.insert( std::string( "no spells of " ) + world.creature( of.what ).word );
            most = std::max( most, book.entries() );
            const auto keep = [&]() {
                if ( folder && shots < 40 )
                    picture( ( std::string( folder ) + "/b" + std::to_string( shots++ ) + ".ppm" ).c_str() );
            };
            keep();
            for ( int n = 0; n < number( 4, 200 ); ++n, ++clicks ) {
                const int x = chance( 640 ), y = chance( 480 );
                book.point( x, y );
                hinted( [&]( const bool held, char * const to, const uint32_t room ) { book.hint( x, y, held, to, room ); }, [&]() { book.all(); }, x, y );
                const h4::Book::Click c = chance( 4 ) ? book.click( x, y ) : book.key( chance( 2 ) ? '<' : '>' );
                if ( c == h4::Book::CASTS ) {
                    ++casts;
                    fight.uses = static_cast<int8_t>( book.how() );
                    if ( battle_ ? !fight.canCast( book.chosen() ) : hero < 0 || !world.castable( hero, book.chosen(), book.how() == h4::Battle::A_BOTTLE ? 2 : 1 ) )
                        bad.insert( "what cannot be cast is chosen" );
                }
                fight.uses = -1;
                if ( chance( 5 ) == 0 )
                    book.wheel( chance( 3 ) - 1 );
                told_ += book.tells();
                if ( const char * const w = book.wrong() )
                    bad.insert( w );
                memcpy( again, screen, sizeof screen );
                book.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    bad.insert( "the picture is another when drawn anew" );
                if ( n % 23 == 0 || ( book.tells() && told_ % 9 == 1 ) )
                    keep();
            }
            book.close();
            if ( battle_ )
                fight.close();
        }
        /* the guilds, with all that can be built */
        static h4::GuildBook guild;
        int guilds = 0, taught = 0, drawn = 0, guildTold = 0;
        for ( int i = 0; i < world.towns(); ++i ) {
            h4::Town & to = const_cast<h4::Town &>( world.town( i ) );
            if ( to.type >= 5 )
                continue;
            const uint64_t was = to.built;
            h4::Stack stood[h4::STACKS];
            std::copy( std::begin( to.stack ), std::end( to.stack ), stood );
            for ( int k = 0; k < h4::STACKS && m.heroes; ++k )
                to.stack[k] = { static_cast<uint16_t>( h4::HERO | ( 2 * ( i + k ) ) % m.heroes ), 1 };
            for ( const bool all : { false, true } ) {
                if ( all )
                    for ( int b = 0; b < 7; ++b )
                        to.built |= static_cast<uint64_t>( 1 ) << ( h4::GUILD + b );
                if ( !guild.open( pack, world, i, screen, canvas ) )
                    return printf( "%s\n", h4::lastError ), 1;
                ++guilds;
                taught += all ? guild.spells() : 0;
                if ( const char * const w = guild.wrong() )
                    bad.insert( w );
                if ( all && guild.spells() != 27 )
                    bad.insert( "a guild teaches " + std::to_string( guild.spells() ) + " spells" );
                guild.key( '>' );
                if ( const char * const w = guild.wrong() )
                    bad.insert( w );
                guild.key( '<' );
                if ( all && drawn < 5 ) {
                    h3::paletteBegin();
                    guild.all();
                    h3::paletteEnd( true );
                    for ( int leaf = 0; leaf < 2; ++leaf, guild.key( '>' ) ) {
                        guild.all();
                        if ( folder )
                            picture( ( std::string( folder ) + "/g" + std::to_string( drawn ) + std::to_string( leaf ) + ".ppm" ).c_str() );
                    }
                    ++drawn;
                    for ( int n = 0; n < 90; ++n ) {
                        const int x = chance( 640 ), y = chance( 480 );
                        guild.point( x, y );
                        hinted( [&]( const bool held, char * const to, const uint32_t room ) { guild.hint( x, y, held, to, room ); }, [&]() { guild.all(); }, x, y );
                        if ( !guild.click( x, y ) )
                            guild.key( '<' );
                        if ( const char * const w = guild.wrong() )
                            bad.insert( w );
                        if ( guild.tells() && folder && guildTold++ % 40 == 0 )
                            picture( ( std::string( folder ) + "/t" + std::to_string( guildTold / 40 ) + ".ppm" ).c_str() );
                        memcpy( again, screen, sizeof screen );
                        guild.all();
                        if ( memcmp( again, screen, sizeof screen ) )
                            bad.insert( "the guild is another when drawn anew" );
                    }
                }
                guild.close();
            }
            to.built = was;
            std::copy( std::begin( stood ), std::end( stood ), to.stack );
        }
        printf( "%d guilds, %d spells\n", guilds, taught );
        if ( memoryNow != before )
            bad.insert( "it keeps memory " + std::to_string( memoryNow - before ) );
        for ( const std::string & w : bad )
            printf( "WRONG: %s\n", w.c_str() ), ++wrong;
        printf( "%d books, %d spells at most, %d clicks, %d chosen, %d and %d pages about spells\n%d wrong\n", books, most, clicks, casts, told_, guildTold, wrong );
        return wrong;
    }
    if ( !strcmp( argv[3], "-spells" ) ) { /* -spells [1]: what the heroes know and the guilds teach; 1: the spells in the order of the maps */
        h4::World world;
        if ( !world.open( m, store, m.seed, asked() ) )
            return printf( "%s\n", h4::lastError ), 1;
        if ( number( 4, 0 ) )
            for ( int i = 0; i < world.spells(); ++i ) {
                const h4::Spell & s = world.spell( i );
                printf( "%3d %-30s %-28s level %d cost %2d school %d power %d+%d/%d does %2d ill %2d summons %s%s%s%s\n", i, s.word, s.name, s.level, s.cost, s.school, s.base, s.more, s.per, s.does, s.ill == h4::ILLS ? -1 : s.ill,
                        s.summons < 0 ? "-" : world.creature( s.summons ).word, s.is( h4::COMBAT ) ? " combat" : "", s.is( h4::ADVENTURE ) ? " adventure" : "", s.is( h4::TO_ALL ) ? " all" : "" );
            }
        int bad = 0, own = 0, taught = 0;
        for ( uint32_t h = 0; h < m.heroes; ++h ) {
            const h4::Hero & is = m.hero[h];
            for ( int i = 0; i < 188 && is.skilled; ++i )
                if ( is.known[i >> 3] >> ( i & 7 ) & 1 ) {
                    const h4::Spell & s = world.spell( i );
                    const bool good = s.is( h4::TEACHABLE ) && s.school < 5 && world.schoolLevel( static_cast<int>( h ), s.school ) >= s.level;
                    ++own;
                    bad += !good;
                    if ( !good )
                        printf( "hero %s: %d %s, level %d of school %d, which it has at %d\n", is.name, i, s.word, s.level, s.school, world.schoolLevel( static_cast<int>( h ), s.school ) );
                }
            for ( int i = 0; i < world.spells(); ++i )
                taught += world.knows( static_cast<int>( h ), i );
        }
        int least = 99, most = 0;
        for ( int t = 0; t < world.towns(); ++t ) {
            int n = 0;
            for ( int i = 0; i < world.spells(); ++i )
                n += world.town( t ).spells[i >> 3] >> ( i & 7 ) & 1;
            if ( world.town( t ).type < 5 )
                least = std::min( least, n ), most = std::max( most, n );
        }
        printf( "%d heroes, the map gives %d spells, %d of them odd; %d known; %d towns, %d..%d spells\n", static_cast<int>( m.heroes ), own, bad, taught, world.towns(), least, most );
        return 0;
    }
    if ( !strcmp( argv[3], "-battle" ) ) { /* -battle BATTLES SEED: armies chosen at random fight by the rules, half of the time played at random */
        int creatures = 0;
        while ( creatures < world.creatures() && world.creature( creatures ).word[0] && world.creature( creatures ).health )
            ++creatures;
        uint32_t seed = static_cast<uint32_t>( number( 5, 1 ) );
        const auto chance = [&seed]( const int n ) {
            seed = seed * 1664525u + 1013904223u;
            return static_cast<int>( ( seed >> 8 ) % static_cast<uint32_t>( n ) );
        };
        static h4::Battle b;
        const size_t before = memoryNow;
        int won[3] = {}, turns = 0, deeds = 0, kinds[20] = {}, mostActs = 0;
        std::map<std::string, int> words, magic;
        /* half of the heroes know everything there is, and can remember it */
        for ( uint32_t h = 0; h < m.heroes; h += 2 ) {
            std::fill( std::begin( m.hero[h].skill ), std::end( m.hero[h].skill ), static_cast<uint8_t>( 5 ) );
            for ( int i = 0; i < world.spells(); ++i )
                if ( world.spell( i ).is( h4::TEACHABLE ) )
                    world.learnSpell( static_cast<int>( h ), i );
            world.rests( static_cast<int>( h ) );
        }
        std::set<std::string> bad;
        static h4::Fort fort;
        for ( int kind = 0; kind <= h4::TOWNS; ++kind ) /* every castle there is */
            for ( int walls = kind < h4::TOWNS ? 1 : 2; walls <= ( kind < h4::TOWNS ? 3 : 2 ); ++walls ) {
                int gates = 0, towers = 0;
                if ( !fort.read( store, kind, walls ) )
                    printf( "WRONG: castle %d %d: %s\n", kind, walls, h4::lastError ), ++wrong;
                for ( int i = 0; i < fort.n; ++i )
                    gates += fort.piece[i].kind == h4::Fort::GATE, towers += fort.piece[i].kind == h4::Fort::TOWER;
                if ( fort.n < 10 || fort.n >= h4::Fort::PIECES || gates != 1 || towers != ( walls == 3 ? 3 : 0 ) || fort.front() < 48 || fort.front() > 60 )
                    printf( "WRONG: castle %d %d: %d pieces, %d gates, %d towers, to row %d\n", kind, walls, fort.n, gates, towers, fort.front() ), ++wrong;
                for ( const uint32_t g : fort.gate )
                    if ( !store.find( g ) )
                        printf( "WRONG: castle %d %d: a picture of its gate\n", kind, walls ), ++wrong;
            }
        int sieges = 0, broken = 0, climbs = 0, held = 0;
        double thinks = 0, longest = 0;
        for ( int k = 0; k < number( 4, 100 ); ++k ) {
            h4::Battle::Side side[2];
            const bool thoughtful = k % 2;
            for ( auto & s : side ) {
                const int n = 1 + chance( h4::STACKS );
                const int worth = 4000;
                s.luck = static_cast<int8_t>( chance( 11 ) - 5 );
                for ( int i = 0; i < h4::STACKS; ++i ) {
                    s.stack[i] = { h4::NONE, 0 };
                    if ( i >= n )
                        continue;
                    if ( !chance( 8 ) && m.heroes ) {
                        s.stack[i] = { static_cast<uint16_t>( h4::HERO | chance( static_cast<int>( m.heroes ) ) ), 1 };
                        continue;
                    }
                    const int c = chance( creatures );
                    s.stack[i] = { static_cast<uint16_t>( c ), static_cast<uint16_t>( std::max( 1, worth / n / std::max<int>( 1, world.creature( c ).experience ) ) ) };
                }
            }
            const int kind = chance( h4::TOWNS + 1 ), walls = !chance( 3 ) ? 0 : kind == h4::TOWNS ? 2 : 1 + chance( 3 );
            side[1].drawn = walls && chance( 2 );
            side[0].drawn = !chance( 3 );
            if ( !fort.read( store, kind, walls ) )
                return printf( "%s\n", h4::lastError ), 1;
            sieges += walls > 0;
            if ( !b.open( world, side[0], side[1], static_cast<h4::Ground>( chance( 9 ) ), !walls && !chance( 5 ), seed | 1, walls ? &fort : nullptr ) )
                return printf( "%s\n", h4::lastError ), 1;
            for ( int i = 0; i < b.fighters(); ++i )
                b.feet( i, 3 + chance( 5 ) );
            b.asks( []( void *, const uint16_t what ) { return 3 + what % 5; }, nullptr );
            for ( int i = chance( 60 ); i > 0; --i ) {
                const int r = walls ? 60 + chance( 26 ) : 26 + chance( 60 ), c = 30 + chance( 50 );
                bool free = true;
                for ( int j = 0; j < b.fighters(); ++j )
                    free = free && ( abs( b.fighter( j ).row - r - 2 ) > 8 || abs( b.fighter( j ).column - c - 2 ) > 8 );
                const bool brush = !chance( 3 );
                if ( free )
                    b.put( { 0, static_cast<int16_t>( r ), static_cast<int16_t>( c ), static_cast<uint8_t>( 1 + chance( 4 ) ), static_cast<uint8_t>( 1 + chance( 4 ) ), !brush, brush, !brush && chance( 2 ) != 0 } );
            }
            b.begin();
            for ( int step = 0; b.over() == h4::Battle::GOES_ON && step < 4000; ++step ) {
                const int who = b.acting(), many = b.fighter( who ).many;
                (void)many;
                bool did = false;
                if ( thoughtful || b.rages( who ) || step > 150 ) {
                    t = now();
                    b.think();
                    const double ms = now() - t;
                    thinks += ms;
                    longest = std::max( longest, ms );
                    did = true;
                }
                for ( int tries = 0; tries < 30 && !did; ++tries ) {
                    const int whom = chance( b.fighters() );
                    int r = 0, c = 0, is;
                    switch ( chance( walls ? 11 : 9 ) ) {
                    case 0:
                    case 1:
                        did = whom != who && b.commander( whom ) != b.commander( who ) && b.angle( whom, chance( 360 ), r, c, is ) && b.strike( whom, r, c );
                        break;
                    case 2:
                        did = b.shoot( whom );
                        break;
                    case 3:
                        did = b.landing( 24 + chance( 62 ), 30 + chance( 50 ), r, c ) && b.walk( r, c );
                        break;
                    case 4:
                        b.wait();
                        did = true;
                        break;
                    case 5:
                    case 6:
                    case 7: {
                        const int k_ = chance( world.spells() );
                        if ( !b.canCast( k_ ) )
                            break;
                        h4::Battle::Aim a;
                        a.whom = whom;
                        a.other = chance( b.fighters() );
                        if ( world.spell( k_ ).does == h4::SHOVES || world.spell( k_ ).does == h4::TELEPORTS || !chance( 3 ) )
                            a.row = static_cast<int16_t>( b.fighter( whom ).row + chance( 13 ) - 6 ), a.column = static_cast<int16_t>( b.fighter( whom ).column + chance( 13 ) - 6 );
                        did = b.cast( k_, a );
                        break;
                    }
                    case 9:
                        did = b.besets( r, c ) && b.breach( r, c );
                        break;
                    case 10:
                        did = b.towers() && b.climb( chance( b.towers() ), r, c ) && b.walk( r, c );
                        climbs += did;
                        break;
                    default:
                        if ( chance( 3 ) )
                            break;
                        b.defend();
                        did = true;
                    }
                }
                if ( !did )
                    b.defend();
                ++deeds;
                mostActs = std::max( mostActs, b.acts() );
                for ( int i = 0; i < b.acts(); ++i ) {
                    ++kinds[b.act( i ).kind];
                    if ( b.act( i ).kind == h4::Act::CASTS )
                        ++magic[std::string( world.spell( b.act( i ).spell ).word ) + ( thoughtful ? "!" : "" )];
                    if ( b.act( i ).word )
                        ++words[b.act( i ).word];
                    if ( const h4::Act & a = b.act( i ); a.kind == h4::Act::WALK )
                        for ( int j = 1; j < a.steps; ++j )
                            if ( abs( b.step( a.from + j ).row - b.step( a.from + j - 1 ).row ) > 1 || abs( b.step( a.from + j ).column - b.step( a.from + j - 1 ).column ) > 1 )
                                bad.insert( "a way with a hole" );
                }
                if ( const char * const w = b.wrong(); w && bad.insert( w ).second ) {
                    printf( "%s: battle %d, step %d, castle %d %d, who acted %d; what was done:", w, k, step, walls ? kind : -1, walls, who );
                    for ( int i = 0; i < b.acts(); ++i )
                        printf( " %d(%d,%d at %d,%d %s)", b.act( i ).kind, b.act( i ).who, b.act( i ).whom, b.act( i ).row, b.act( i ).column, b.act( i ).word ? b.act( i ).word : "" );
                    for ( int i = 0; i < b.fighters(); ++i )
                        if ( const h4::Fighter & f = b.fighter( i ); f.alive() )
                            printf( "\n  %d: %d,%d foot %d tower %d", i, f.row, f.column, f.foot, f.tower );
                    printf( "\n" );
                }
                b.forget();
            }
            if ( b.over() == h4::Battle::GOES_ON ) {
                printf( "no end: gate %d of %d, acts %d\n", b.gate().left, b.gate().most, b.acting() );
                for ( int i = 0; i < b.fighters(); ++i )
                    if ( const h4::Fighter & f = b.fighter( i ); f.alive() )
                        printf( "  %d side %d: %s %d,%d foot %d tower %d many %d shots %d speed %d ills %d\n", i, b.commander( i ), f.hero() ? "hero" : world.creature( f.what ).word, f.row, f.column, f.foot, f.tower, f.many, f.shots, f.move, f.ill[h4::BOUND] );
            }
            if ( b.over() == h4::Battle::GOES_ON )
                bad.insert( "no end: battle " + std::to_string( k ) + ", castle " + std::to_string( walls ? kind : -1 ) + " " + std::to_string( walls ) + ", turn " + std::to_string( b.turn() ) + ( thoughtful ? " thought" : " at random" ) );
            else
                ++won[b.over() - 1], held += walls && b.over() == h4::Battle::SECOND_WON;
            broken += walls && b.gate().left <= 0;
            turns += b.turn();
        }
        printf( "%d battles of %d creatures: %d the first won, %d the second, %d nobody; %.1f turns and %.1f deeds each; at most %d acts at once\n", number( 4, 100 ), creatures, won[0], won[1], won[2],
                static_cast<double>( turns ) / number( 4, 100 ), static_cast<double>( deeds ) / number( 4, 100 ), mostActs );
        printf( "walks %d, blows %d, answers %d, shots %d, wounds %d, falls %d, mended %d; the computer thinks %.2f ms at most, %.0f in all\n", kinds[0], kinds[1], kinds[2], kinds[3], kinds[4], kinds[5], kinds[6], longest, thinks );
        printf( "%d sieges: %d held, %d gates broken, %d deeds of gates, %d climbed at random\n", sieges, held, broken, kinds[h4::Act::GATE], climbs );
        for ( const auto & w : words )
            printf( "%s %d, ", w.first.c_str(), w.second );
        printf( "\nspells (!: the computer's): " );
        for ( const auto & w : magic )
            printf( "%s %d, ", w.first.c_str(), w.second );
        printf( "\n" );
        for ( const std::string & w : bad )
            printf( "WRONG: %s\n", w.c_str() ), ++wrong;
        b.close();
        if ( memoryNow != before )
            printf( "it keeps memory\n" ), ++wrong;
        printf( "%d wrong\n", wrong );
        return wrong;
    }
    if ( !strcmp( argv[3], "-towns" ) ) { /* -towns DAYS SEED: what is built, hired and moved about at random keeps to the rules */
        srand( number( 5, 1 ) );
        const auto bad = [&]( const int i, const char * const what ) { printf( "WRONG: town %d %s: %s\n", i, world.town( i ).name, what ), ++wrong; };
        const auto count = [&]( const int i, const uint16_t what ) { /* on both sides of the gate */
            int n = 0;
            for ( int row = 0; row < 2; ++row )
                for ( int k = 0; k < h4::STACKS; ++k )
                    if ( const h4::Stack s = world.stackOf( i, row, k ); s.what == what )
                        n += s.many;
            return n;
        };
        for ( int t = 0; t < h4::TOWNS; ++t )
            for ( int b = 0; b < h4::BUILDINGS; ++b ) {
                char name[40], help[400];
                world.titleOf( t, b, name, sizeof name, help, sizeof help );
                const bool is = h4::World::wordOf( t, b ) != nullptr, free = b == h4::VILLAGE_HALL || b == h4::PRISON || b == h4::GRAIL;
                if ( is != ( name[0] != 0 ) || is != ( help[0] != 0 ) || ( is && !free ) != ( world.costOf( t, b )[h4::GOLD] != 0 ) )
                    printf( "WRONG: building %d of towns %d: %s\n", b, t, name ), ++wrong;
            }
        int built = 0, hired = 0, moves = 0, armies = 0, heroes = 0, ships = 0, full = 0, unnamed = 0, chosen = 0;
        for ( int i = 0; i < world.towns(); ++i )
            unnamed += !world.town( i ).name[0], chosen += m.site[i].chosen;
        view.rest(); /* as when a town is on the screen */
        panel.close();
        for ( int day = 0; day < number( 4, 40 ); ++day ) {
            for ( int i = 0; i < world.towns(); ++i ) {
                const h4::Town & t = world.town( i );
                h4::Thing & on = m.thing[t.thing];
                if ( day == 0 && i % 3 == 0 )
                    on.owner = static_cast<uint8_t>( world.me );
                if ( on.owner != world.me )
                    continue;
                for ( int k = 0; k < h4::MATERIALS; ++k ) /* now rich, now poor */
                    world.funds[world.me][k] = rand() % 3 ? 100000 : rand() % ( k ? 20 : 8000 );
                world.arrive( i );
                /* a building */
                int may[h4::BUILDINGS], n = 0;
                for ( int b = 0; b < h4::BUILDINGS; ++b ) {
                    const h4::May is = world.may( i, b );
                    if ( is == h4::MAY )
                        may[n++] = b;
                    else if ( world.build( i, b ) )
                        bad( i, "built what may not be" );
                    char s[300];
                    if ( is == h4::NEEDS && rand() % 20 == 0 && ( world.needs( i, b, s, sizeof s ), strlen( s ) < 14 ) )
                        bad( i, s );
                }
                if ( n ) {
                    const int b = may[rand() % n];
                    const int32_t gold = world.funds[world.me][h4::GOLD];
                    if ( !world.build( i, b ) || world.may( i, b ) != h4::BUILT || world.funds[world.me][h4::GOLD] != gold - world.costOf( t.type, b )[h4::GOLD] )
                        bad( i, "not built" );
                    ++built;
                    for ( int k = 0; k < h4::BUILDINGS; ++k )
                        if ( world.may( i, k ) == h4::MAY )
                            bad( i, "two in a day" );
                }
                /* creatures */
                for ( int d = 0; d <= h4::DWELLINGS; ++d ) {
                    const int c = world.livesIn( i, d ), can = world.payable( i, d );
                    if ( ( d < h4::DWELLINGS && ( c >= 0 ) != ( t.built >> ( h4::DWELLING + d ) & 1 ) ) || ( c >= 0 && ( world.growth( i, d ) < 1 || world.creature( c ).cost[0] < 1 ) ) )
                        bad( i, "who lives there" );
                    if ( !can || rand() % 3 == 0 )
                        continue;
                    const int want = 1 + rand() % can, had = count( i, static_cast<uint16_t>( c ) ), left = world.waiting( i, d );
                    if ( world.hire( i, d, left + 1 ) || !world.hire( i, d, want ) || count( i, static_cast<uint16_t>( c ) ) != had + want || world.waiting( i, d ) != left - want )
                        bad( i, "hired wrongly" );
                    hired += want;
                }
                full += rand() % 9 == 0 && world.hireAll( i );
                /* a hero */
                static h4::Offer all[h4::World::TRADES_];
                if ( rand() % 4 == 0 ) {
                    world.offers( i, rand() % 2, all );
                    const h4::Offer & o = all[rand() % h4::World::TRADES_];
                    const uint32_t were = m.heroes;
                    const bool may_ = t.built >> h4::TAVERN & 1 && !t.tavern && o.cost >= 0 && world.funds[world.me][0] >= o.cost && world.roomFor( i, h4::HERO );
                    if ( !o.name[0] || !o.life[0] || world.hireHero( i, o ) != may_ || m.heroes != were + may_ )
                        bad( i, "a hero of the tavern" );
                    heroes += may_;
                }
                ships += rand() % 9 == 0 && world.buyShip( i );
                /* about the gate */
                for ( int k = 0; k < 12; ++k ) {
                    const int row = rand() % 2, slot = rand() % 7, row2 = rand() % 2, slot2 = rand() % 7;
                    const h4::Stack a = world.stackOf( i, row, slot ), b = world.stackOf( i, row2, slot2 );
                    const int part = rand() % 3 && a.what != h4::NONE ? 0 : rand() % ( a.many + 1 );
                    const int had = a.what == h4::NONE ? 0 : count( i, a.what ), other = b.what == h4::NONE ? 0 : count( i, b.what );
                    const bool may_ = world.mayMove( i, row, slot, row2, slot2, part ), did = world.move( i, row, slot, row2, slot2, part );
                    if ( ( did && !may_ ) || ( a.what != h4::NONE && count( i, a.what ) != had ) || ( b.what != h4::NONE && count( i, b.what ) != other ) )
                        bad( i, "moved wrongly" );
                    moves += did;
                    armies += did && world.gateOf( i ) >= 0;
                }
                if ( rand() % 4 == 0 )
                    moves += world.moveAll( i, rand() % 2 );
                const int gate = world.gateOf( i );
                if ( gate >= 0 && ( world.army( gate ).left < 0 || world.army( gate ).figure < 0 || world.ways().held( world.army( gate ).at ) != h4::Ways::OWN ) )
                    bad( i, "the army at the gate" );
            }
            for ( int k = 0; k < h4::MATERIALS; ++k )
                if ( world.funds[world.me][k] < 0 )
                    printf( "WRONG: %d of %d\n", world.funds[world.me][k], k ), ++wrong;
            for ( int i = 0; i < world.armies(); ++i )
                if ( const h4::Army & a = world.army( i ); a.there && a.owner == world.me && a.empty() && a.boat == 255 )
                    printf( "WRONG: army %d is empty\n", i ), ++wrong;
            if ( rand() % 5 == 0 && world.nextArmy( -1 ) >= 0 )
                world.choose( world.nextArmy( rand() % world.armies() ) );
            world.endDay();
        }
        world.missing += view.missing;
        if ( world.missing )
            printf( "WRONG: missing %u\n", world.missing ), ++wrong;
        printf( "%d towns (%d chosen, %d without a name): %d built, %d hired, %d times all, %d moved, %d at the gate, %d heroes, %d ships; memory at most %zu KB\n%d wrong\n", world.towns(), chosen, unnamed, built, hired, full, moves, armies, heroes, ships,
                memoryPeak >> 10, wrong );
    }
    else if ( !strcmp( argv[3], "-seat" ) ) { /* -seat CLICKS SEED [FOLDER]: the towns' screens and windows, clicked at random */
        srand( number( 5, 1 ) );
        view.rest();
        panel.close();
        static h4::TownScreen town;
        int seen = 0, deals = 0, notices_ = 0, shots = 0, yards = 0, came = 0, builds = 0;
        static uint8_t empty[sizeof screen];
        size_t most = 0;
        std::vector<std::string> shot;
        for ( int i = 0; i < world.towns() && seen < 6; ++i ) {
            h4::Thing & on = m.thing[world.town( i ).thing];
            on.owner = static_cast<uint8_t>( world.me );
            for ( int k = 0; k < h4::MATERIALS; ++k )
                world.funds[world.me][k] = k ? 60 + rand() % 60 : 40000 + rand() % 60000;
            if ( getenv( "UNDEAD" ) ) { /* every town has an undead transformer: its window is met; and every other of the garrison is changed at once */
                const_cast<h4::Town &>( world.town( i ) ).built |= uint64_t{ 1 } << h4::TRANSFORMER;
                for ( int k = 1; k < h4::STACKS; k += 2 )
                    if ( const int n = world.transforms( i, 0, k, false ); n > 0 ) {
                        const h4::Stack was = world.town( i ).stack[k];
                        const bool did = world.transforms( i, 0, k, true ) == n;
                        const h4::Stack is = world.town( i ).stack[k];
                        if ( !did || is.many != n || n > was.many || is.what == was.what || world.transforms( i, 0, k, false ) >= 0 )
                            printf( "WRONG: %d of %s became %d of %s\n", was.many, world.creature( was.what ).word, is.many, world.creature( is.what ).word ), ++wrong;
                        else
                            printf( "%d of %s became %d of %s\n", was.many, world.creature( was.what ).word, is.many, world.creature( is.what ).word );
                    }
            }
            for ( uint32_t h = 0; h < m.heroes && i % 2 == 0; ++h ) { /* somebody governs every other one */
                h4::Stack & s = const_cast<h4::Town &>( world.town( i ) ).stack[3];
                if ( s.what != h4::NONE || !m.hero[h].face || m.hero[h].town || rand() % 4 )
                    continue;
                const auto leaves = [h]( const h4::Stack ( &from )[h4::STACKS] ) { /* he is in one place only */
                    for ( const h4::Stack & k : from )
                        if ( k.what == ( h4::HERO | h ) )
                            const_cast<h4::Stack &>( k ) = { h4::NONE, 0 };
                };
                for ( int j = 0; j < world.armies(); ++j )
                    leaves( world.army( j ).stack );
                for ( int j = 0; j < world.towns(); ++j )
                    leaves( world.town( j ).stack );
                s = { static_cast<uint16_t>( h4::HERO | h ), 1 };
                const_cast<uint8_t &>( m.hero[h].skill[h4::skill::NOBILITY] ) = 3;
                if ( !world.appoints( i, static_cast<int>( h ) ) || world.governor( i ) != static_cast<int>( h ) )
                    printf( "WRONG: who governs\n" ), ++wrong;
            }
            const bool guest = getenv( "GUEST" ) != nullptr; /* it is an ally's, and an army of ours stands at the gate */
            h4::Town kept_{};
            if ( guest ) {
                for ( int k = 0; k < h4::STACKS && world.gateOf( i ) < 0; ++k )
                    world.move( i, 0, k, 1, k, 0 );
                h4::Stack & s = const_cast<h4::Town &>( world.town( i ) ).stack[5];
                if ( s.what == h4::NONE )
                    s = { static_cast<uint16_t>( 1 + rand() % 50 ), 20 };
                on.owner = static_cast<uint8_t>( ( world.me + 1 ) % h4::PLAYERS );
                const_cast<uint8_t &>( m.team[on.owner] ) = m.team[world.me];
                if ( !world.guests( i ) )
                    printf( "WRONG: not a guest\n" ), ++wrong;
                kept_ = world.town( i );
            }
            const size_t mine = memoryNow;
            int32_t was = world.funds[world.me][0];
            t = now();
            if ( !town.open( pack, world, panel, i, screen, canvas ) ) {
                printf( "WRONG: town: %s\n", h4::lastError ), ++wrong;
                break;
            }
            const double opened = now() - t;
            ++seen;
            h3::paletteBegin();
            town.all();
            h3::paletteEnd( true );
            town.all();
            const auto whole = [&]( const char * const when ) {
                memcpy( again, screen, sizeof screen );
                town.all();
                int n = 0, at = -1;
                for ( size_t k = 0; k < sizeof screen; ++k )
                    if ( screen[k] != again[k] )
                        ++n, at = at < 0 ? static_cast<int>( k ) : at;
                if ( n )
                    printf( "WRONG: %s of %s, %d pixels, the first at %d,%d\n", when, world.town( i ).name, n, at % 640, at / 640 ), ++wrong;
            };
            const auto take = [&]( const std::string & name ) { /* of each window once */
                if ( argc > 6 && std::find( shot.begin(), shot.end(), name ) == shot.end() ) {
                    shot.push_back( name );
                    picture( ( std::string( argv[6] ) + "/" + name + ".ppm" ).c_str() );
                    ++shots;
                }
            };
            take( "town" + std::to_string( world.town( i ).type ) );
            uint64_t stood = world.town( i ).built;
            for ( int k = 0; k < number( 4, 100 ); ++k ) {
                const bool deal = town.deal().is(), notice = town.notice().is();
                const h4::Box b = notice ? town.notice().box() : deal ? town.deal().box() : h4::Box{ 0, 0, 640, 480 };
                if ( b.x0 < 0 || b.y0 < 0 || b.x1 > 640 || b.y1 > 480 )
                    printf( "WRONG: a window at %d,%d-%d,%d\n", b.x0, b.y0, b.x1, b.y1 ), ++wrong;
                int x = b.x0 + rand() % ( b.x1 - b.x0 ), y = b.y0 + rand() % ( b.y1 - b.y0 );
                if ( !deal && !notice && rand() % 2 ) { /* the rows more often */
                    const h4::Box s = h4::TownScreen::slot( rand() % 2, rand() % 7 );
                    x = ( s.x0 + s.x1 ) / 2, y = ( s.y0 + s.y1 ) / 2;
                }
                town.point( x, y );
                if ( rand() % 12 == 0 )
                    wrong += heard( "town", town );
                hinted( [&]( const bool held, char * const to, const uint32_t room ) { town.hint( x, y, held, to, room ); }, [&]() { town.all(); }, x, y );
                if ( rand() % 5 == 0 )
                    whole( "pointed" );
                const auto c = rand() % 12 ? town.click( x, y, rand() % 4 == 0 ) : town.key( rand() % 2 );
                if ( rand() % 4 == 0 )
                    town.drag( x, y ), town.drag( x + 40, y );
                (void)c;
                if ( const uint64_t built = world.town( i ).built; built != stood && !town.deal().is() && !town.notice().is() ) { /* it comes out of the air */
                    memcpy( empty, screen, sizeof screen );
                    for ( uint32_t j = 0; j < 4; ++j ) {
                        town.step( k * 97 + j * 310, 1000000 );
                        take( "comes" + std::to_string( world.town( i ).type ) + "_" + std::to_string( j ) );
                        whole( "a new building" );
                    }
                    came += memcmp( empty, screen, sizeof screen ) != 0;
                    ++builds;
                }
                stood = world.town( i ).built;
                yards += town.yards() >= 0;
                most = std::max( most, memoryNow );
                deals += !deal && town.deal().is();
                notices_ += !notice && town.notice().is();
                whole( "a click" );
                if ( const h4::Town & is = world.town( i ); guest && ( memcmp( is.stack, kept_.stack, sizeof is.stack ) || is.built != kept_.built || on.owner == world.me ) )
                    printf( "WRONG: a guest changed %s\n", is.name ), ++wrong, kept_ = is;
                if ( town.deal().is() && !town.notice().is() )
                    take( "deal" + std::to_string( town.deal().kind() ) + "_" + std::to_string( world.town( i ).type ) );
                if ( town.notice().is() )
                    take( "notice" + std::to_string( town.notice().box().y1 - town.notice().box().y0 ) );
                town.step( k * 97, 1000000 );
                if ( k % 40 == 39 )
                    world.endDay(), town.all(), kept_ = world.town( i );
            }
            for ( int k = 0; k < h4::MATERIALS; ++k )
                if ( world.funds[world.me][k] < 0 )
                    printf( "WRONG: %d of %d\n", world.funds[world.me][k], k ), ++wrong;
            take( "town" + std::to_string( world.town( i ).type ) + "_later" );
            if ( seen == 1 )
                printf( "opened in %.0f ms; ", opened );
            town.close();
            (void)was;
            if ( memoryNow > mine + 131088 + 40000 ) /* the palette's, and heads of figures */
                printf( "WRONG: it keeps memory: %zu\n", memoryNow - mine - 131088 ), ++wrong;
        }
        printf( "%d of %d buildings came; ", came, builds );
        printf( "%d towns, %d windows, %d notices, %d of caravans and governors, %d pictures; memory at most %zu KB\n%d wrong\n", seen, deals, notices_, yards, shots, most >> 10, wrong );
    }
    else if ( !strcmp( argv[3], "-near" ) && argc > 6 ) { /* -near KIND[:SORT] FILE NAME [NTH] */
        std::string kind = argv[4], sort;
        if ( const size_t colon = kind.find( ':' ); colon != std::string::npos ) {
            sort = kind.substr( colon + 1 );
            kind.resize( colon );
        }
        world.lift( true );
        world.choose( world.nextArmy( 0 ) );
        bool done = false;
        for ( uint32_t i = 0, nth = number( 7, 0 ); i < m.places && !done && world.chosen >= 0; ++i ) {
            const h4::Place & p = m.place[i];
            const h4::Thing & t = m.thing[p.thing];
            const h4::Head * const h = view.headOf( t );
            if ( !h || strcasecmp( h4::KIND[p.kind].word, kind.c_str() ) || ( !sort.empty() && p.sort != h4::Store::hash( sort.c_str(), static_cast<uint32_t>( sort.size() ) ) ) )
                continue;
            h4::Spot s{ 0, 0, t.level, false }, to{};
            bool found = false;
            for ( int r = -1; r <= h->rows && !found; ++r )
                for ( int c = -1; c <= h->columns && !found; ++c ) {
                    s.row = static_cast<int16_t>( t.row + r ), s.column = static_cast<int16_t>( t.column + c );
                    found = m.index( s.row, s.column ) >= 0 && world.thingAt( s ) == &t;
                }
            for ( int d = 0; d < h4::DIRECTIONS && found && !done; ++d ) {
                if ( !world.ways().next( s, d, to ) || !world.ways().there( to ) || world.ways().blocked( to ) || world.ways().enters( to ) || world.ways().sea( to ) || world.thingAt( to ) || !world.ways().entry( to, ( d + h4::DIRECTIONS / 2 ) % h4::DIRECTIONS ) )
                    continue;
                bool taken = false;
                for ( int k = 0; k < world.armies(); ++k )
                    taken = taken || ( world.army( k ).there && world.army( k ).at.is( to ) );
                if ( taken || nth-- )
                    continue;
                const_cast<h4::Army &>( world.army( world.chosen ) ).at = to;
                static FILE * out;
                out = fopen( argv[5], "wb" );
                const uint32_t n = out ? h4::gameSave( []( const uint32_t at, const void * const from, const uint32_t many ) { return fseek( out, at, SEEK_SET ) == 0 && fwrite( from, 1, many, out ) == many; }, argv[6], 1, m, world ) : 0;
                if ( out )
                    fclose( out );
                printf( "near: the place %u at %d,%d level %d, the army at %d,%d; %u bytes%s%s\n", i, s.row, s.column, s.level, to.row, to.column, n, n ? "" : ": ", n ? "" : h4::lastError );
                done = n != 0;
            }
        }
        if ( !done )
            printf( "WRONG: no such place, or no room beside it\n" ), ++wrong;
    }
    else if ( !strcmp( argv[3], "-visit" ) ) { /* -visit SEED [FOLDER] */
        h4::Show show;
        show.open( view, m, screen, canvas );
        show.letters( &prose );
        framed( show );
        world.lift( number( 4, 1 ) % 2 ); /* with the fog and without it */
        srand( number( 4, 1 ) );
        show.go( 0, 0, 0 );
        static h4::Say question; /* the panel's first button */
        panel.leaving( question, show.x() - show.window().x0 + 320, show.y() - show.window().y0 + 240 );
        const h4::Box system{ 592, 17, 625, 51 };
        h4::Notice leave;
        h4::Box turned;
        if ( panel.at( ( system.x0 + system.x1 ) / 2, ( system.y0 + system.y1 ) / 2 ).hit != h4::Panel::LEAVE )
            printf( "WRONG: no way out in the panel\n" ), ++wrong;
        if ( question.kind != h4::Say::ASKS || !question.text[0] || !leave.open( pack, prose, question, show.x() - show.window().x0, show.y() - show.window().y0 ) || leave.key( true, turned ) != 1 || leave.key( false, turned ) != 0 )
            printf( "WRONG: the question before the main menu: %s\n", question.text ), ++wrong;
        else {
            panel.point( ( system.x0 + system.x1 ) / 2, ( system.y0 + system.y1 ) / 2 );
            show.over( &leave );
            show.all();
            if ( argc > 5 )
                picture( ( std::string( argv[5] ) + "/leave.ppm" ).c_str() );
            const h4::Box b = leave.box();
            leave.close();
            panel.point( -1, -1 );
            show.over( nullptr );
            show.screen( b );
            tell( show );
            memcpy( again, screen, sizeof screen );
            show.all();
            if ( memcmp( again, screen, sizeof screen ) )
                printf( "WRONG: after the question\n" ), ++wrong;
        }
        int been = 0, away = 0, stormed = 0, taken = 0;
        std::vector<uint32_t> towns;
        for ( int i = 0; i < world.towns(); ++i )
            towns.push_back( world.town( i ).thing );
        for ( int round = 0; round < 2; ++round ) /* the second time most are empty: every third is enough */
            for ( uint32_t i = round; i < m.places + towns.size(); i += 1 + 2 * round ) {
                const bool town = i >= m.places;
                const h4::Thing & t = m.thing[town ? towns[i - m.places] : m.place[i].thing];
                const bool foreign = town && !world.friends( t.owner, world.me );
                const h4::Head * const h = view.headOf( t );
                world.choose( world.nextArmy( rand() % std::max( 1, world.armies() ) ) );
                if ( !h || world.chosen < 0 )
                    continue;
                h4::Spot s{ 0, 0, t.level, false };
                bool found = false;
                for ( int r = -1; r <= h->rows && !found; ++r )
                    for ( int c = -1; c <= h->columns && !found; ++c ) {
                        s.row = static_cast<int16_t>( t.row + r ), s.column = static_cast<int16_t>( t.column + c );
                        found = m.index( s.row, s.column ) >= 0 && world.thingAt( s ) == &t;
                    }
                if ( !found ) {
                    ++away;
                    continue;
                }
                show.go( m.x( t.row, t.column ) - 320, m.y( t.row, t.column ) - 240, t.level );
                world.entered = s;
                const char * const folder = argc > 5 && !round ? argv[5] : nullptr;
                hear( show, folder );
                if ( world.against() != h4::World::PEACE ) {
                    stormed += foreign;
                    happen( show, folder );
                }
                else if ( foreign && t.owner != world.me && world.say->kind != h4::Say::TELLS )
                    printf( "WRONG: nothing happens at town %u\n", i - m.places ), ++wrong;
                happen( show, folder );
                taken += foreign && t.owner == world.me;
                ++been;
                world.ending = h4::World::GOES_ON;
                while ( show.step( 0, 1000000 ) )
                    ;
                tell( show );
                if ( i % 8 == 0 ) {
                    show.rise( store, 0, 0, "" );
                    memcpy( again, screen, sizeof screen );
                    show.all();
                    if ( memcmp( again, screen, sizeof screen ) )
                        printf( "WRONG: the map after place %u\n", i ), ++wrong;
                }
                if ( i % 50 == 49 )
                    world.endDay();
            }
        for ( int k = 0; k < h4::MATERIALS; ++k )
            if ( world.funds[world.me][k] < 0 )
                printf( "WRONG: %d of %d\n", world.funds[world.me][k], k ), ++wrong;
        printf( "%u places, %d visits, %d are not reached; %d windows, %d notes, %d risen, %d jumps, %d battles (%d ransoms, %d sieges, %d for towns, %d taken), %d won, %u artifacts; memory at most %zu KB\n%d wrong\n", m.places, been, away, windows, notes, risen, jumps, fights, ransoms, besieged, stormed, taken, victories, world.relics(),
                memoryPeak >> 10, wrong );
    }
    else if ( const bool joins = !strcmp( argv[3], "-joins" ); joins || !strcmp( argv[3], "-lessons" ) ) {
        namespace sk = h4::skill;
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        std::set<std::string> bad;
        std::map<std::string, int> done;
        bool shown[64] = {};
        static h4::Lesson lesson;
        view.rest();
        panel.close();
        size_t resting = memoryNow;
        double slowest = 0;
        size_t most = 0;
        int clicks = 0, learnt = 0, none = 0;
        const auto educate = [&]( const int who, const int steps ) {
            h4::Hero & h = m.hero[who];
            h4::Deeds & d = const_cast<h4::Deeds &>( world.deeds( who ) );
            memset( h.skill, 0, sizeof h.skill );
            const int basic = rand() % 11;
            h.trade = static_cast<uint8_t>( basic );
            h.first = static_cast<uint8_t>( basic + 1 );
            sk::begins( basic, h.skill );
            d.dead = rand() % 9 == 0;
            d.level = static_cast<uint8_t>( 1 + steps );
            for ( int i = 0; i < steps * 4; ++i )
                if ( const int k = rand() % sk::SKILLS; sk::ripe( h.skill, k ) )
                    ++h.skill[k];
        };
        const auto window = [&]( const std::string & name ) { /* clicked at random; what was decided */
            lesson.all();
            h4::Notice::count( pack, canvas );
            h3::paletteEnd( true );
            lesson.all();
            if ( const char * const w = lesson.wrong() )
                bad.insert( name + ": " + w );
            bool & was = shown[( name.size() * 7 + static_cast<size_t>( name[0] ) ) % 64]; /* a set of them would count as memory of the window's */
            const bool shows = folder && !was;
            was = true;
            if ( shows )
                picture( ( std::string( folder ) + "/" + name + ".ppm" ).c_str() );
            h4::Lesson::Did did = h4::Lesson::STAYS;
            for ( int i = 0; i < 40 && did == h4::Lesson::STAYS; ++i, ++clicks ) {
                int x = rand() % 640, y = rand() % 480;
                const int seats = lesson.seats();
                const h4::Box b = rand() % 2 && seats ? lesson.seat( rand() % seats ) : lesson.button( rand() % ( i < 25 ? 5 : 7 ) );
                if ( rand() % 4 && !b.empty() )
                    x = ( b.x0 + b.x1 ) / 2, y = ( b.y0 + b.y1 ) / 2;
                lesson.point( x, y );
                switch ( rand() % 5 ) {
                case 0:
                    lesson.ask( x, y );
                    break;
                case 1:
                    did = lesson.key( static_cast<uint8_t>( "1234<>b"[rand() % 7] ) );
                    break;
                default:
                    wrong += tipped( store, lesson );
                    did = lesson.click( x, y );
                }
                if ( const char * const w = lesson.wrong() )
                    bad.insert( name + ": " + w );
                memcpy( again, screen, sizeof screen );
                lesson.all();
                if ( did == h4::Lesson::STAYS && memcmp( again, screen, sizeof screen ) )
                    bad.insert( name + ": the window is another when drawn anew" );
                if ( shows && i == 5 )
                    picture( ( std::string( folder ) + "/" + name + "_b.ppm" ).c_str() );
            }
            for ( int i = 0; i < 2 && did == h4::Lesson::STAYS; ++i )
                did = lesson.key( 27 );
            if ( did == h4::Lesson::STAYS )
                bad.insert( name + ": it does not close" );
            most = std::max( most, memoryPeak - resting );
            lesson.close();
            if ( memoryNow > resting + 4096 ) /* the lists of who was where may grow */
                bad.insert( name + ": the window keeps memory" );
            return did;
        };
        const auto person = world.nextArmy( -1 );
        std::vector<uint32_t> places;
        for ( uint32_t i = 0; i < m.places; ++i )
            if ( h4::KIND[m.place[i].kind].is == h4::IS_SCHOOL || h4::KIND[m.place[i].kind].is == h4::IS_ALTAR )
                places.push_back( i );
        const size_t onMap = places.size();
        for ( int i = 0; i < world.towns(); ++i )
            if ( h4::Class c; world.lessons( i, c ) )
                places.push_back( i );
        if ( person < 0 || !m.heroes || ( !joins && places.empty() ) )
            return printf( "nothing to do\n0 wrong\n" ), 0;
        h4::Army & mine = const_cast<h4::Army &>( world.army( person ) );
        /* who has not come from the map before has no face, and must not be there; the others are taught */
        std::vector<int> known;
        for ( uint32_t i = 0; i < m.heroes; ++i )
            if ( m.hero[i].face )
                known.push_back( static_cast<int>( i ) );
        for ( int i = 0; i < world.armies() + world.towns(); ++i )
            for ( const h4::Stack & k : i < world.armies() ? world.army( i ).stack : world.town( i - world.armies() ).stack )
                if ( ( i >= world.armies() || world.army( i ).there ) && k.what != h4::NONE && k.what & h4::HERO && !m.hero[k.what & ~h4::HERO].face )
                    bad.insert( "a hero of an army has no face" );
        const auto stands = [&]( h4::Stack ( &to )[h4::STACKS], const int from, const int kinds ) { /* heroes, creatures, both */
            for ( int i = 0; i < h4::STACKS; ++i ) {
                to[i] = { h4::NONE, 0 };
                if ( rand() % 5 < 2 && i )
                    continue;
                const int who = known.empty() ? 0 : known[static_cast<size_t>( from + i ) % known.size()];
                if ( kinds == 1 || ( kinds == 2 && rand() % 2 ) || i >= static_cast<int>( known.size() ) )
                    to[i] = { static_cast<uint16_t>( rand() % 60 ), static_cast<uint16_t>( 1 + rand() % 60 ) };
                else
                    educate( who, rand() % 30 ), to[i] = { static_cast<uint16_t>( h4::HERO | who ), 1 };
            }
        };
        int32_t before[h4::MATERIALS];
        for ( int n = 0; n < number( 4, 100 ); ++n ) {
            const h4::Army was = mine;
            world.choose( person );
            world.funds[world.me][h4::GOLD] = rand() % 3 ? 2000 * ( rand() % 12 ) : 1000000;
            memcpy( before, world.funds[world.me], sizeof before );
            stands( mine.stack, rand(), joins ? 2 : rand() % 8 ? 2 * ( rand() % 2 ) : 1 );
            if ( joins ) {
                int other = rand() % world.armies();
                for ( int i = 0; i < world.armies() && ( !world.army( other ).there || world.friends( world.army( other ).owner, world.me ) || world.army( other ).empty() ); ++i )
                    other = ( other + 1 ) % world.armies();
                if ( !world.army( other ).there || world.friends( world.army( other ).owner, world.me ) || world.army( other ).empty() )
                    break;
                h4::Army & foe = const_cast<h4::Army &>( world.army( other ) );
                const h4::Army kept = foe;
                stands( foe.stack, rand(), 1 );
                for ( h4::Stack & k : foe.stack )
                    k.many = static_cast<uint16_t>( ( k.many + 5 ) / 6 );
                if ( rand() % 3 )
                    mine.stack[6] = { static_cast<uint16_t>( rand() % 60 ), 900 };
                world.met = other;
                const auto count = [&]( const h4::Stack ( &s )[h4::STACKS], std::map<int, int> & to ) {
                    for ( const h4::Stack & k : s )
                        if ( k.what != h4::NONE && !( k.what & h4::HERO ) )
                            to[k.what] += k.many;
                };
                std::map<int, int> had, has, own, now_;
                count( mine.stack, had ), count( foe.stack, had ), count( mine.stack, own );
                h4::Sway s;
                if ( !world.challenge() )
                    bad.insert( "no battle" );
                if ( !world.sways( s ) ) {
                    /* wild ones who are weak would rather run; the window, and what comes of each answer */
                    if ( rand() % 2 )
                        foe.owner = h4::NOBODY;
                    const int32_t strong = world.strength( mine.stack ), weak = world.strength( foe.stack );
                    const bool should = foe.owner == h4::NOBODY && strong >= 5ll * weak && !h4::habits.quick;
                    std::vector<uint32_t> knew;
                    for ( const h4::Stack & k : mine.stack )
                        knew.push_back( k.what != h4::NONE && k.what & h4::HERO ? world.deeds( k.what & ~h4::HERO ).experience : 0 );
                    if ( world.shies() != should )
                        bad.insert( should ? "they do not run" : "they run though they need not" );
                    else if ( should ) {
                        static h4::Notice asks;
                        const size_t resting_ = memoryNow;
                        world.say->x = 320, world.say->y = 400;
                        memset( screen, 0, sizeof screen );
                        if ( !asks.open( pack, prose, *world.say, 0, 0 ) )
                            return printf( "WRONG: the window: %s\n", h4::lastError ), 1;
                        const h4::Box w = asks.box();
                        const auto paint = [&]( const h4::Box & b ) {
                            for ( int y = b.y0; y < b.y1; y += 12 ) {
                                const h4::Canvas c{ canvas, b.x0, y, b.x1 - b.x0, std::min( 12, b.y1 - y ) };
                                memset( canvas, 0, c.w * c.h * sizeof *canvas );
                                asks.draw( c );
                                h4::toPalette( c, screen + y * 640 + c.x, 640 );
                            }
                        };
                        if ( w.x0 < 0 || w.y0 < 0 || w.x1 > 640 || w.y1 > 480 || w.empty() )
                            return printf( "WRONG: the window is not on the screen\n" ), 1;
                        paint( w );
                        int choice = -1;
                        for ( int i = 0; choice < 0 && i < 4000; ++i ) {
                            h4::Box c;
                            const int x = w.x0 + rand() % ( w.x1 - w.x0 ), y = w.y0 + rand() % ( w.y1 - w.y0 );
                            if ( asks.point( x, y, c ) )
                                paint( c );
                            if ( i > 20 )
                                choice = asks.click( x, y, c );
                            if ( asks.key( rand() % 2, c ) >= 0 )
                                bad.insert( "a key answers for whoever is asked" );
                        }
                        memcpy( again, screen, sizeof screen );
                        paint( w );
                        if ( memcmp( again, screen, sizeof screen ) )
                            bad.insert( "running: the window is another when drawn anew" );
                        if ( folder && !done.count( "running " + std::to_string( choice ) ) )
                            picture( ( std::string( folder ) + "/runs" + std::to_string( choice ) + ".ppm" ).c_str() );
                        asks.close();
                        if ( memoryNow != resting_ )
                            bad.insert( "running: the window keeps memory" );
                        if ( choice < 1 || choice > 3 )
                            bad.insert( "running: nothing to click" );
                        ++done["running " + std::to_string( choice )];
                        world.answer( choice );
                        if ( world.shies() )
                            bad.insert( "it is asked twice" );
                        if ( ( world.against() == h4::World::PEACE ) != ( choice == 1 ) || foe.there == ( choice == 1 ) || world.hasty() != ( choice == 3 ) )
                            bad.insert( "running: another answer is heard" );
                        if ( world.strength( mine.stack ) < strong )
                            bad.insert( "running: it costs something" );
                        for ( int i = 0; i < h4::STACKS; ++i )
                            if ( const h4::Stack & k = mine.stack[i]; k.what != h4::NONE && k.what & h4::HERO && world.deeds( k.what & ~h4::HERO ).experience != knew[static_cast<size_t>( i )] )
                                bad.insert( "running: it teaches something" );
                    }
                    else
                        ++none;
                    world.spare();
                    if ( world.hasty() )
                        bad.insert( "the next battle is a quick one, too" );
                    world.say->kind = h4::Say::NOTHING;
                }
                else {
                    memoryPeak = resting = memoryNow;
                    h3::paletteBegin();
                    const double t0 = now();
                    if ( !lesson.open( pack, world, s, screen, canvas ) )
                        return printf( "WRONG: the window: %s\n", h4::lastError ), 1;
                    slowest = std::max( slowest, now() - t0 );
                    const h4::Lesson::Did did = window( s.any( 0 ) && s.any( 1 ) ? "both" : s.any( 0 ) ? "charm" : "diplomacy" );
                    const int how = did == h4::Lesson::CHARMS ? 0 : did == h4::Lesson::BRIBES ? 1 : -1;
                    if ( ( did == h4::Lesson::CHARMS && !s.any( 0 ) ) || ( did == h4::Lesson::BRIBES && ( !s.any( 1 ) || before[h4::GOLD] < s.cost ) ) )
                        bad.insert( "what was not offered is chosen" );
                    if ( how >= 0 && !world.sway( s, how ) )
                        bad.insert( "they do not come" );
                    ++done[how < 0 ? "refused" : how ? "bribed" : "charmed"];
                    count( mine.stack, has ), count( mine.stack, now_ );
                    if ( foe.there )
                        count( foe.stack, has );
                    if ( has != had )
                        bad.insert( "creatures are lost or made" );
                    if ( ( how >= 0 ) != ( now_ != own ) )
                        bad.insert( "nobody came, or somebody unasked" );
                    if ( world.funds[world.me][h4::GOLD] != before[h4::GOLD] - ( how == 1 ? s.cost : 0 ) )
                        bad.insert( "another price" );
                    if ( ( world.against() == h4::World::PEACE ) != foe.empty() || foe.there == foe.empty() )
                        bad.insert( "the battle and who is left do not agree" );
                    world.spare();
                }
                foe = kept;
            }
            else {
                const size_t at = static_cast<size_t>( rand() ) % places.size();
                int town = -1;
                h4::Class c;
                h4::Thing * const t = at < onMap ? &m.thing[m.place[places[at]].thing] : nullptr;
                const h4::Thing kept = t ? *t : h4::Thing{};
                if ( t ) {
                    const h4::Head * const h = view.headOf( *t );
                    bool found = false;
                    for ( int r = -1; h && r <= h->rows && !found; ++r )
                        for ( int k = -1; k <= h->columns && !found; ++k ) {
                            world.entered = { static_cast<int16_t>( t->row + r ), static_cast<int16_t>( t->column + k ), t->level, false };
                            found = m.index( world.entered.row, world.entered.column ) >= 0 && world.thingAt( world.entered ) == t;
                        }
                    if ( !found ) {
                        ++none;
                        mine = was;
                        continue;
                    }
                    world.visit();
                    ++done[std::string( "said " ) + std::to_string( world.say->kind )];
                    if ( !world.say->text[0] || strchr( world.say->text, '%' ) || !world.say->title[0] )
                        bad.insert( std::string( "its words: " ) + world.say->title + ": " + world.say->text );
                    char name[160];
                    world.nameOf( *t, name, sizeof name );
                    if ( strchr( name, '%' ) || strchr( name, '\n' ) )
                        bad.insert( std::string( "its name: " ) + name );
                }
                else {
                    town = static_cast<int>( places[at] );
                    const_cast<h4::Thing &>( world.where( world.town( town ) ) ).owner = static_cast<uint8_t>( world.me );
                    stands( const_cast<h4::Town &>( world.town( town ) ).stack, rand(), rand() % 3 );
                }
                if ( ( !t || world.say->kind == h4::Say::LEARNS ) && world.lessons( town, c ) ) {
                    std::map<int, std::vector<uint8_t>> knew;
                    for ( int i = 0; i < c.pupils; ++i )
                        knew[c.pupil[i]].assign( m.hero[c.pupil[i]].skill, m.hero[c.pupil[i]].skill + sk::SKILLS );
                    memoryPeak = resting = memoryNow;
                    h3::paletteBegin();
                    const double t0 = now();
                    if ( !lesson.open( pack, world, town, screen, canvas ) )
                        return printf( "WRONG: the window: %s\n", h4::lastError ), 1;
                    slowest = std::max( slowest, now() - t0 );
                    static const char * const FORM[] = { "university", "school", "guild", "hut", "altar" };
                    window( std::string( town < 0 ? "" : "town_" ) + FORM[c.form] );
                    int32_t steps = 0;
                    for ( const auto & k : knew ) {
                        const h4::Hero & h = m.hero[k.first];
                        for ( int i = 0; i < sk::SKILLS; ++i ) {
                            steps += h.skill[i] > k.second[i];
                            if ( h.skill[i] < k.second[i] || h.skill[i] > sk::MOST )
                                bad.insert( "a skill is lost" );
                            if ( i >= sk::FAMILIES && h.skill[i] && !h.skill[sk::familyOf( i )] )
                                bad.insert( std::string( "taught before what it needs: " ) + sk::WORD[i] );
                        }
                        if ( sk::families( h.skill ) > sk::MOST )
                            bad.insert( "too many families" );
                    }
                    learnt += steps;
                    done[std::string( "taught by " ) + FORM[c.form]] += steps;
                    const int32_t paid = before[h4::GOLD] - world.funds[world.me][h4::GOLD];
                    if ( c.form == h4::Class::UNIVERSITY ? paid % c.price || paid < steps * c.price || paid > 4 * c.pupils * c.price /* two courses may lead to one skill */ : paid != steps * c.price )
                        bad.insert( std::string( "another price: " ) + FORM[c.form] );
                    if ( t && c.form == h4::Class::ALTAR && ( t->kind == h4::GONE ) != ( steps > 0 ) )
                        bad.insert( "the altar" );
                    if ( ( c.form == h4::Class::ALTAR && steps > 1 ) || ( c.form == h4::Class::SCHOOL && steps > c.pupils ) )
                        bad.insert( "it taught too much" );
                }
                if ( t )
                    *t = kept;
                static h4::Say told;
                while ( world.tidings( told ) )
                    if ( !told.text[0] || letters( told.text ) || ( !told.icons && !told.lives ) )
                        bad.insert( std::string( "what is told: " ) + told.text );
            }
            mine = was;
        }
        for ( const std::string & w : bad )
            printf( "WRONG: %s\n", w.c_str() ), ++wrong;
        for ( const auto & d : done )
            printf( "%s: %d; ", d.first.c_str(), d.second );
        printf( "\n%d clicks, %d skills learnt, %d times nothing; opened in %.0f ms, %zu KB at most\n", clicks, learnt, none, slowest, most >> 10 );
    }
    else if ( !strcmp( argv[3], "-shops" ) ) { /* -shops WINDOWS SEED [FOLDER]: the smiths of the towns and of the map and the conservatories, clicked at random: what is paid is what was got */
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        h4::Show show;
        show.open( view, m, screen, canvas );
        framed( show );
        static h4::Smith smith;
        std::vector<int> all;
        for ( int i = 0; i < world.towns() && !getenv( "SHELF" ); ++i ) /* SHELF=1: conservatories only */
            all.push_back( i );
        for ( uint32_t i = 0; i < m.places; ++i )
            if ( ( h4::KIND[m.place[i].kind].is == h4::IS_SMITH && !getenv( "SHELF" ) ) || h4::KIND[m.place[i].kind].is == h4::IS_SHELF )
                all.push_back( h4::World::SITE | static_cast<int>( i ) );
        std::set<std::string> bad;
        int windows = 0, clicks = 0, bought = 0, places = 0;
        double slowest = 0;
        size_t most = 0;
        view.rest();
        panel.close();
        for ( int k = 0; k < number( 4, 40 ) && !all.empty() && bad.empty(); ++k ) {
            const int where = all[static_cast<size_t>( k ) < all.size() ? static_cast<size_t>( k ) : rand() % all.size()];
            const size_t before = memoryNow;
            memoryPeak = memoryNow;
            places += ( where & h4::World::SITE ) != 0;
            for ( int i = 0; i < world.armies(); ++i )
                if ( where & h4::World::SITE && world.army( i ).there && !world.army( i ).empty() && ( world.chosen < 0 || rand() % 3 == 0 ) )
                    world.chosen = i;
            if ( !( where & h4::World::SITE ) ) {
                h4::Town & t = const_cast<h4::Town &>( world.town( where ) );
                const int hero = m.heroes ? rand() % static_cast<int>( m.heroes ) : -1;
                if ( t.stack[0].what == h4::NONE && rand() % 4 )
                    t.stack[0] = { static_cast<uint16_t>( rand() % 4 && hero >= 0 && m.hero[hero].face ? h4::HERO | hero : 3 ), 1 }; /* who is on no place of the map has no face */
            }
            world.funds[world.me][0] = rand() % 30000;
            t = now();
            h3::paletteBegin();
            if ( !smith.open( pack, world, where, screen, canvas ) ) {
                bad.insert( std::string( "it does not open: " ) + ( h4::lastError ? h4::lastError : "?" ) );
                h3::paletteEnd( true );
                break;
            }
            slowest = std::max( slowest, now() - t );
            smith.all();
            h3::paletteEnd( true );
            smith.all();
            ++windows;
            for ( int i = 0; i < 60 && bad.empty(); ++i, ++clicks ) {
                wrong += tipped( store, smith );
                if ( const char * const w = smith.wrong() )
                    bad.insert( std::string( "the window: " ) + w );
                const int32_t gold = world.funds[world.me][0], sum = smith.sum();
                const uint32_t had = world.relics();
                const int how = rand() % 12;
                if ( how == 0 )
                    smith.ask( rand() % 640, rand() % 480 );
                else if ( how == 1 )
                    smith.key( "<>"[rand() % 2] );
                else if ( how == 2 )
                    smith.key( 'b' );
                else
                    smith.click( rand() % 640, rand() % 480 );
                const int32_t paid = gold - world.funds[world.me][0];
                if ( paid ? paid != sum || smith.sum() || paid > gold : world.relics() != had )
                    bad.insert( "paid " + std::to_string( paid ) + " for " + std::to_string( sum ) );
                bought += paid > 0;
                memcpy( again, screen, sizeof screen );
                smith.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    bad.insert( "the window is another when drawn anew, after " + std::to_string( how ) );
            }
            if ( folder && ( k < 12 || ( where & h4::World::SITE && places < 8 ) ) )
                picture( ( std::string( folder ) + "/shop" + std::to_string( k ) + ".ppm" ).c_str() );
            most = std::max( most, memoryPeak - before );
            smith.close();
            if ( memoryNow > before + 20000 )
                bad.insert( "it keeps memory: " + std::to_string( memoryNow - before ) );
        }
        for ( const std::string & s : bad )
            printf( "WRONG: %s\n", s.c_str() ), ++wrong;
        printf( "%d windows, %d of the map, %d clicks, %d times something bought, open in %.0f ms, %zu KB; %d wrong\n", windows, places, clicks, bought, slowest, most >> 10, wrong );
        return wrong;
    }
    else if ( !strcmp( argv[3], "-sounds" ) ) { /* -sounds 0, or SONG OUT.raw SECONDS: every sound that may be asked for is there and can be heard, songs go round, tunes end and give way */
        int16_t frames[h4::SOUND_BLOCK * 2];
        double loud = 0;
        FILE * const out = argc > 5 ? fopen( argv[5], "wb" ) : nullptr;
        const auto mix = [&]( const double seconds ) {
            double sum = 0;
            const int n = static_cast<int>( seconds * h4::SOUND_RATE / h4::SOUND_BLOCK );
            for ( int i = 0; i < n; ++i ) {
                h4::soundFeed();
                h4::soundMix( frames );
                if ( out )
                    fwrite( frames, 1, sizeof frames, out );
                for ( const int16_t v : frames )
                    sum += double( v ) * v;
            }
            loud = sqrt( sum / ( std::max( n, 1 ) * h4::SOUND_BLOCK * 2.0 ) );
        };
        h4::soundLevel( 10, 10 );
        if ( argc > 5 ) {
            h4::musicPlay( argv[4] );
            mix( number( 6, 10 ) );
            fclose( out );
            printf( "%s: loud %.0f, dry %u\n", argv[4], loud, h4::soundCount().dry );
            return 0;
        }
        const auto heard = [&]( const std::string & s ) {
            const bool tune = !s.compare( 0, 9, "dialogue." );
            const uint32_t was = h4::soundCount().missing;
            if ( tune )
                h4::musicTune( s.c_str() );
            else
                h4::sound( s.c_str() );
            const bool lacks = h4::soundCount().missing != was;
            mix( 0.4 );
            h4::soundQuiet();
            mix( tune ? 0.01 : 0.05 );
            if ( lacks || loud > 32000 )
                printf( "%s: WRONG: %s\n", s.c_str(), lacks ? "not there" : "too loud" ), ++wrong;
        };
        int n = 0, silent = 0;
        for ( int c = 0; c < world.creatures(); ++c ) {
            const std::string is = world.creature( c ).word;
            int some = 0;
            for ( const char * const does : { "walk", "melee", "flinch", "die", "ranged", "cast_spell", "block", "fidget", "prewalk", "postwalk" } )
                if ( h4::soundThere( h4::soundName( ( is + "." + does ).c_str() ) ) )
                    heard( is + "." + does ), ++some, ++n;
            if ( some < 4 && !is.empty() )
                printf( "%s has %d sounds\n", is.c_str(), some ), ++silent;
        }
        for ( const char * const side : { "life", "order", "death", "chaos", "nature", "might" } )
            for ( const char * const as : { "fighter", "mage", "archer" } )
                for ( const char * const sex : { "male", "female" } )
                    if ( const std::string is = std::string( "hero." ) + side + "_" + as + "_" + sex; !h4::soundThere( h4::soundName( ( is + ".walk" ).c_str() ) ) )
                        printf( "%s has none\n", is.c_str() ), ++silent;
                    else
                        for ( const char * const does : { "walk", "flinch", "die" } )
                            heard( is + "." + does ), ++n;
        int cursed = 0;
        for ( int s = 0; s < world.spells(); ++s )
            if ( const std::string is = std::string( "spell." ) + world.spell( s ).word; h4::soundThere( h4::soundName( is.c_str() ) ) )
                heard( is ), ++n;
            else
                ++cursed, printf( "%s sounds like a curse\n", is.c_str() );
        for ( uint32_t p = 0; p < m.places; ++p )
            if ( const char * const t = world.tuneOf( static_cast<int>( p ) ); t && !strncmp( t, "dialogue.", 9 ) && !h4::soundThere( h4::soundName( t ) ) )
                printf( "%s: WRONG: no such tune\n", t ), ++wrong;
        for ( const char * const s : { "dialogue.level_up", "dialogue.new_class", "dialogue.recruit", "dialogue.treasure", "miscellaneous.button", "miscellaneous.dig", "miscellaneous.flag_mine", "miscellaneous.town_build", "miscellaneous.teleport_in",
                                       "miscellaneous.teleport_out", "castle.garrison.open", "castle.life.flinch", "hero ship.walk" } )
            heard( s ), ++n;
        uint32_t voices = 0;
        for ( uint32_t i = 0; i < m.things; ++i )
            voices += m.voiceOf( m.thing[i] ) != 0;
        /* the music: each goes on, another one comes after it, a tune comes at once and gives way */
        int songs = 0;
        for ( const char * const s : { "terrain.grass", "terrain.water", "terrain.rough", "terrain.swamp", "terrain.volcanic", "terrain.snow", "terrain.sand", "terrain.dirt", "terrain.subterranean", "town.life", "town.order", "town.death", "town.chaos",
                                       "town.nature", "town.might", "combat.music.1", "combat.music.2", "combat.music.3", "combat.music.4", "combat.music.5", "combat.music.6", "end_turn", "main_menu" } ) {
            h4::musicPlay( s );
            mix( 1 );
            mix( 12 );
            if ( loud < 50 )
                printf( "%s: WRONG: it is not heard: %.1f\n", s, loud ), ++wrong;
            ++songs;
        }
        for ( const char * const s : { "combat.win", "dialogue.level_up", "combat.lose", "combat.start" } ) {
            h4::musicTune( s );
            mix( 1 );
            const double tune = loud;
            h4::musicPlay( "town.life" );
            mix( 12 );
            mix( 1 );
            if ( tune < 50 || loud < 50 )
                printf( "%s: WRONG: %.1f, then %.1f\n", s, tune, loud ), ++wrong;
        }
        h4::musicPlay( "main_menu" ); /* 97 seconds: round it goes */
        mix( 100 );
        mix( 3 );
        if ( loud < 50 )
            printf( "WRONG: the song does not begin again\n" ), ++wrong;
        h4::musicPlay( nullptr );
        mix( 1 );
        mix( 0.1 );
        if ( loud > 0 || h4::soundCount().dry )
            printf( "WRONG: silence is %.1f loud, dry %u\n", loud, h4::soundCount().dry ), ++wrong;
        printf( "%d sounds heard, %d of creatures or heroes lack some, %d spells without one, %u things of the map have a voice, %d songs, %d wrong\n", n, silent, cursed, voices, songs, wrong );
    }
    else if ( !strcmp( argv[3], "-realm" ) ) { /* -realm CLICKS SEED [FOLDER]: the quest log and the kingdom's window, clicked at random; and the income is what the next morning brings */
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        h4::Show show;
        show.open( view, m, screen, canvas );
        framed( show );
        world.lift( number( 5, 1 ) % 2 );
        std::set<std::string> bad;
        /* a kingdom */
        const auto mine_ = [&]( const h4::Thing & t ) { const_cast<h4::Thing &>( t ).owner = static_cast<uint8_t>( world.me ); };
        const int share = rand() % 5; /* 0: only what one has at first */
        for ( int i = 0; i < world.towns(); ++i )
            if ( rand() % 5 < share )
                mine_( world.where( world.town( i ) ) );
        for ( int i = 0; i < world.armies(); ++i )
            if ( rand() % 20 < share )
                const_cast<h4::Army &>( world.army( i ) ).owner = static_cast<uint8_t>( world.me );
        int asked_ = 0;
        for ( uint32_t i = 0; i < m.places; ++i ) {
            const h4::Thing & t = m.thing[m.place[i].thing];
            const h4::Is is = h4::KIND[m.place[i].kind].is;
            if ( ( is == h4::IS_MINE || is == h4::IS_GARRISON ) && rand() % 5 < share )
                mine_( t );
            if ( ( is == h4::IS_HUT || is == h4::IS_QUEST_GATE || is == h4::IS_QUEST_GUARD ) && world.questOf( m.place[i].thing ) )
                const_cast<h4::State *>( world.stateOf( t ) )->many = static_cast<uint16_t>( rand() % 3 ? 1 << world.me : rand() % 2 ? 0x101 << world.me : 0 );
            if ( is != h4::IS_TENT || rand() % 3 == 0 )
                continue;
            const h4::Head * const h = view.headOf( t );
            h4::Spot s{ 0, 0, t.level, false };
            bool found = false;
            for ( int r = -1; h && r <= h->rows && !found; ++r )
                for ( int c = -1; c <= h->columns && !found; ++c ) {
                    s.row = static_cast<int16_t>( t.row + r ), s.column = static_cast<int16_t>( t.column + c );
                    found = m.index( s.row, s.column ) >= 0 && world.thingAt( s ) == &t;
                }
            world.choose( world.nextArmy( -1 ) );
            if ( !found || world.chosen < 0 )
                continue;
            world.entered = s;
            world.visit();
            for ( int n = 0; n < 9 && world.say->kind != h4::Say::NOTHING; ++n )
                world.answer( 0 );
        }
        for ( uint32_t i = 0; getenv( "ERRANDS" ) && i < m.quests; ++i ) {
            const h4::Quest & q = m.quest[i];
            const auto text = [&]( const uint32_t at ) { return at ? std::string( reinterpret_cast<const char *>( m.code + at + 2 ), m.code[at] | m.code[at + 1] << 8 ) : std::string(); };
            printf( "ERRAND %zu name %s | log %s | offer %s\n", text( q.log ).size(), text( q.name ).c_str(), text( q.log ).c_str(), text( q.offer ).c_str() );
        }
        static h4::Realm realm;
        int clicks = 0, windows = 0, left = 0;
        size_t most = 0;
        double slowest = 0;
        view.rest();
        panel.close();
        const size_t before = memoryNow;
        for ( int turn = 0; turn < 6 && bad.size() < 6; ++turn ) {
            const h4::Realm::Kind kind = static_cast<h4::Realm::Kind>( turn % 4 );
            memoryPeak = memoryNow;
            t = now();
            h3::paletteBegin();
            const bool is = realm.open( pack, world, panel, kind, screen, canvas );
            if ( !is ) {
                bad.insert( std::string( "it does not open: " ) + ( h4::lastError ? h4::lastError : "?" ) );
                h3::paletteEnd( true );
                continue;
            }
            slowest = std::max( slowest, now() - t );
            realm.all();
            h3::paletteEnd( true );
            realm.all();
            ++windows;
            asked_ = kind == h4::Realm::LOG ? realm.listed() : asked_;
            if ( folder && turn < 4 )
                picture( ( std::string( folder ) + "/realm" + std::to_string( turn ) + ".ppm" ).c_str() );
            uint32_t ms = 1000;
            h4::Realm::Did did = h4::Realm::STAYS;
            for ( int i = 0; i < number( 4, 60 ) && bad.empty(); ++i, ++clicks ) {
                if ( did != h4::Realm::STAYS ) { /* it goes on */
                    ++left;
                    if ( did == h4::Realm::ENTERS && ( realm.town() < 0 || world.where( world.town( realm.town() ) ).owner != world.me ) )
                        bad.insert( "it enters a town of others" );
                    if ( did == h4::Realm::LEADS && ( realm.army() < 0 || world.army( realm.army() ).owner != world.me ) )
                        bad.insert( "it leads an army of others" );
                }
                h4::Box b = realm.spot( rand() % realm.spots() );
                if ( b.empty() || rand() % 6 == 0 )
                    b = { 0, 0, 640, 480 };
                const int x = b.x0 + rand() % ( b.x1 - b.x0 ), y = b.y0 + rand() % ( b.y1 - b.y0 ), how = rand() % 12;
                did = h4::Realm::STAYS;
                if ( how < 7 ) {
                    did = realm.click( x, y, ms += 200 + rand() % 600 );
                    if ( did == h4::Realm::STAYS && rand() % 4 == 0 )
                        did = realm.click( x, y, ms += 100 );
                }
                else if ( how < 9 )
                    realm.ask( x, y );
                else if ( how == 9 )
                    realm.wheel( rand() % 3 - 1 );
                else if ( how == 10 )
                    realm.drag( x, y );
                else
                    did = realm.key( "<>thaa\n\33"[rand() % 8] );
                wrong += tipped( store, realm );
                if ( const char * const why = realm.wrong() )
                    bad.insert( why );
                if ( i % 5 == 0 ) {
                    memcpy( again, screen, sizeof screen );
                    realm.all();
                    if ( memcmp( again, screen, sizeof screen ) )
                        bad.insert( "it is another when drawn anew, kind " + std::to_string( realm.kind() ) );
                    if ( folder && i % 10 == 0 )
                        picture( ( std::string( folder ) + "/click" + std::to_string( turn ) + "_" + std::to_string( i ) + ".ppm" ).c_str() );
                }
            }
            most = std::max( most, memoryPeak - before );
            realm.close();
            if ( memoryNow != before )
                bad.insert( "it keeps memory: " + std::to_string( memoryNow - before ) );
        }
        /* the money */
        int32_t from[h4::World::SOURCES][h4::MATERIALS], had[h4::MATERIALS];
        int days = 0;
        for ( ; days < 9; ++days ) {
            world.income( from );
            memcpy( had, world.funds[world.me], sizeof had );
            for ( uint32_t i = 0; i < m.places; ++i ) { /* mills pay by the week */
                const h4::Thing & t = m.thing[m.place[i].thing];
                if ( const h4::Is is = h4::KIND[m.place[i].kind].is; is == h4::IS_WINDMILL || is == h4::IS_WEEKLY || is == h4::IS_REFUGE || is == h4::IS_HAVEN )
                    const_cast<h4::Thing &>( t ).owner = h4::NOBODY;
            }
            world.endDay();
            for ( int k = 0; k < h4::MATERIALS; ++k ) {
                int32_t all_ = 0;
                for ( const auto & f : from )
                    all_ += f[k];
                if ( world.funds[world.me][k] - had[k] != all_ )
                    bad.insert( "of " + std::to_string( k ) + " there came " + std::to_string( world.funds[world.me][k] - had[k] ) + ", and " + std::to_string( all_ ) + " were told" );
            }
        }
        for ( const std::string & s : bad )
            printf( "WRONG: %s\n", s.c_str() ), ++wrong;
        printf( "%d windows, %d clicks, %d errands, %d times left, open in %.0f ms, %zu KB\n%d wrong\n", windows, clicks, asked_, left, slowest, most >> 10, wrong );
    }
    else if ( !strcmp( argv[3], "-renown" ) ) { /* -renown CLICKS SEED [FOLDER]: the scenario's information, the thieves' guild, what a game was worth and the table of the best; clicked at random */
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        h4::Show show;
        show.open( view, m, screen, canvas );
        framed( show );
        static h4::MapWords told;
        h4::MapHead head;
        std::set<std::string> bad;
        if ( !head.open( argv[2], &told ) )
            bad.insert( "the map's words are not read" );
        /* some time later */
        int who = 0;
        for ( uint32_t i = 0; i < m.things; ++i )
            if ( h4::Thing & t = m.thing[i]; ( world.townOf( t ) >= 0 || ( world.stateOf( t ) && t.owner >= h4::PLAYERS ) ) && rand() % 2 ) {
                do
                    who = rand() % h4::PLAYERS;
                while ( !( m.playing >> who & 1 ) );
                t.owner = static_cast<uint8_t>( who );
            }
        world.day = 1 + rand() % 200;
        world.setup.level = static_cast<uint8_t>( rand() % 5 );
        for ( auto & f : world.fame )
            f = { static_cast<uint16_t>( rand() % 60 ), static_cast<uint16_t>( rand() % 90 ), static_cast<uint16_t>( rand() % 5 ) };
        if ( rand() % 4 == 0 )
            world.lift( true );
        static h4::Annals best;
        best.first( world );
        if ( !best.good() || best.line[0][0].score > 1000 )
            bad.insert( "the first table is not good" );
        view.rest();
        panel.close();
        static h4::Renown renown;
        const size_t before = memoryNow;
        size_t most = 0;
        double slowest = 0;
        int clicks = 0, windows = 0, kept = 0, line = -1, total = 0;
        for ( int turn = 0; turn < 9 && bad.size() < 6; ++turn ) {
            const h4::Renown::Kind kind = static_cast<h4::Renown::Kind>( turn % 4 );
            world.cheated = turn == 6;
            memoryPeak = memoryNow;
            t = now();
            h3::paletteBegin();
            const bool tour = turn == 7; /* the second table: a campaign was won, and the name is typed there */
            if ( tour )
                line = best.put( "A campaign", "", 1000 + rand() % 500, 77, true );
            if ( !renown.open( pack, world, kind, { &head, &told, &best, line, tour }, screen, canvas ) ) {
                bad.insert( std::string( "it does not open: " ) + ( h4::lastError ? h4::lastError : "?" ) );
                h3::paletteEnd( true );
                continue;
            }
            slowest = std::max( slowest, now() - t );
            renown.all();
            h3::paletteEnd( true );
            renown.all();
            ++windows;
            wrong += tipped( store, renown );
            if ( const char * const why = renown.wrong() )
                bad.insert( why );
            if ( folder && turn < 8 )
                picture( ( std::string( folder ) + "/renown" + std::to_string( turn ) + ".ppm" ).c_str() );
            if ( kind == h4::Renown::SCORE ) {
                const h4::World::Score & s = renown.score();
                static const int MOST[] = { 0, 0, 1500, 72, 24, 48, 96, 76, 12, 76, 120 };
                int all_ = 0;
                for ( int i = h4::World::Score::TIME; i < h4::World::Score::PARTS; ++i ) {
                    all_ += s.points[i];
                    if ( s.points[i] < 0 || s.points[i] > MOST[i] || s.many[i] < 0 )
                        bad.insert( "part " + std::to_string( i ) + " of the score is " + std::to_string( s.points[i] ) + " for " + std::to_string( s.many[i] ) );
                }
                if ( all_ != s.all || ( world.cheated && s.all ) || ( !world.cheated && !s.all ) )
                    bad.insert( "the score is " + std::to_string( s.all ) + ", its parts " + std::to_string( all_ ) );
                total = std::max( total, static_cast<int>( s.all ) );
            }
            h4::Renown::Did did = h4::Renown::STAYS;
            std::string typed = kind == h4::Renown::SCORE ? renown.name() : "";
            for ( int i = 0; i < number( 4, 60 ) && bad.empty(); ++i, ++clicks ) {
                h4::Box b = renown.spot( rand() % h4::Renown::SPOTS );
                if ( b.empty() || rand() % 6 == 0 )
                    b = { 0, 0, 640, 480 };
                const int x = b.x0 + rand() % ( b.x1 - b.x0 ), y = b.y0 + rand() % ( b.y1 - b.y0 ), how = rand() % 12;
                did = h4::Renown::STAYS;
                if ( how < 5 )
                    did = renown.click( x, y );
                else if ( how < 6 )
                    renown.ask( x, y );
                else if ( how == 6 )
                    renown.wheel( rand() % 3 - 1 );
                else if ( how == 7 )
                    renown.drag( x, y );
                else
                    did = renown.key( static_cast<uint8_t>( "\1\2\n\33\10 aZ9W%~\200"[rand() % 13] ) );
                kept += did == h4::Renown::KEEPS;
                if ( did == h4::Renown::KEEPS && ( !best.good() || !renown.is() ) )
                    bad.insert( "the table is not good after it was made anew" );
                if ( const char * const why = renown.wrong() )
                    bad.insert( why );
                if ( kind == h4::Renown::SCORE && strlen( renown.name() ) >= h4::Annals::NAME )
                    bad.insert( "the name is too long" );
                if ( i % 5 == 0 ) {
                    memcpy( again, screen, sizeof screen );
                    renown.all();
                    if ( memcmp( again, screen, sizeof screen ) )
                        bad.insert( "it is another when drawn anew, kind " + std::to_string( kind ) );
                }
            }
            if ( kind == h4::Renown::SCORE && bad.empty() ) {
                const int score = turn == 6 ? 0 : renown.score().all, had = best.line[0][9].score;
                line = best.put( m.name, renown.name()[0] ? renown.name() : "?", score, static_cast<int>( renown.score().days ) );
                if ( ( line >= 0 ) != ( score > had ) || !best.good() || ( line >= 0 && best.line[0][line].score != score ) )
                    bad.insert( "it stands at the wrong place of the table" );
            }
            if ( const int named = renown.named(); named >= 0 && bad.empty() ) {
                const int was = best.line[1][named].score;
                best.names( named, true, renown.name()[0] ? renown.name() : "?" );
                if ( !best.good() || ( renown.name()[0] && strcmp( best.line[1][named].name, renown.name() ) ) || best.line[1][named].score != was )
                    bad.insert( "the name is not the one that was typed" );
            }
            most = std::max( most, memoryPeak - before );
            renown.close();
            if ( memoryNow != before )
                bad.insert( "it keeps memory: " + std::to_string( memoryNow - before ) );
        }
        for ( const std::string & s : bad )
            printf( "WRONG: %s\n", s.c_str() ), ++wrong;
        printf( "%d windows, %d clicks, %d times anew, at most %d points, open in %.0f ms, %zu KB\n%d wrong\n", windows, clicks, kept, total, slowest, most >> 10, wrong );
    }
    else if ( !strcmp( argv[3], "-muster" ) ) { /* -muster WINDOWS SEED [FOLDER]: the window of an army, alone or with another one, clicked at random: nobody and nothing gets lost */
        uint32_t living_ = 1000;
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        h4::Show show;
        show.open( view, m, screen, canvas );
        framed( show );
        world.lift( true );
        static h4::Muster muster;
        for ( int i = 0; getenv( "NUMBERS" ) && i < 255; ++i ) {
            char name[60] = "";
            if ( const int is = world.relicNumbered( i, 0 ); is >= 0 )
                world.nameOf( is, false, name, sizeof name );
            printf( "NUMBER %d %s\n", i, name );
        }
        std::set<std::string> bad;
        int windows = 0, clicks = 0, twos = 0, news = 0, given = 0, worn = 0, read = 0;
        size_t most = 0;
        double slowest = 0;
        const auto army = [&]( const int i ) -> h4::Army & { return const_cast<h4::Army &>( world.army( i ) ); };
        const auto count = [&]( std::map<int, int> & all ) {
            all.clear();
            for ( int i = 0; i < world.armies(); ++i )
                for ( const h4::Stack & s : world.army( i ).stack )
                    if ( s.what != h4::NONE && ( world.army( i ).there || i == world.paired( 1 ) ) )
                        all[s.what] += s.what & h4::HERO ? 1 : s.many;
        };
        for ( int k = 0; k < number( 4, 40 ) && bad.size() < 6; ++k ) {
            int a = -1, b = -1;
            for ( int t = 0; t < 400 && a < 0; ++t )
                if ( const int i = rand() % world.armies(); world.army( i ).there && !world.army( i ).empty() && ( t > 200 || k % 2 || ( world.army( i ).stack[world.leaderOf( world.army( i ) )].what & h4::HERO && world.army( i ).stack[world.leaderOf( world.army( i ) )].what != h4::NONE ) ) )
                    a = i;
            for ( int t = 0; t < 40 && a >= 0 && b < 0 && k % 3 == 0; ++t )
                if ( const int i = rand() % world.armies(); i != a && world.army( i ).there && !world.army( i ).empty() && world.army( i ).boat == world.army( a ).boat )
                    b = i;
            if ( a < 0 )
                break;
            for ( const int i : { a, b } )
                if ( i >= 0 ) {
                    army( i ).owner = static_cast<uint8_t>( world.me );
                    army( i ).left = rand() % 2000;
                    for ( int n = 0; n < 6; ++n ) {
                        uint8_t from, to;
                        const int relic = n ? rand() % 230 : ( rand() % 2 ? h4::A_SCROLL : h4::A_PARCHMENT ) | rand() % world.spells();
                        if ( world.places( relic, from, to ) && ( n ? world.common( relic ) : world.spell( relic & 0xFF ).school < 5 && world.spell( relic & 0xFF ).level && world.spell( relic & 0xFF ).is( h4::TEACHABLE ) ) )
                            world.hand( relic, static_cast<uint16_t>( i ) ), ++given;
                    }
                }
            twos += b >= 0;
            std::map<int, int> had, has;
            count( had );
            const auto parchments = [&]() {
                int n = 0;
                for ( uint32_t i = 0; i < world.relics(); ++i )
                    n += ( world.gift( i ).relic & h4::A_PARCHMENT ) != 0;
                return n;
            };
            const uint32_t things = world.relics() - parchments();
            view.rest();
            panel.close();
            const size_t before = memoryNow;
            memoryPeak = memoryNow;
            t = now();
            h3::paletteBegin();
            const int slot = rand() % 9 - 1;
            world.lean( h4::Muster::WANTS );
            if ( !muster.open( pack, world, a, b, slot, screen, canvas ) ) {
                bad.insert( std::string( "it does not open: " ) + ( h4::lastError ? h4::lastError : "?" ) );
                h3::paletteEnd( true );
            }
            else {
                slowest = std::max( slowest, now() - t );
                muster.all();
                h3::paletteEnd( true );
                muster.all();
                ++windows;
                if ( folder && k < 12 )
                    picture( ( std::string( folder ) + "/muster" + std::to_string( k ) + ".ppm" ).c_str() );
                h4::Muster::Did did = h4::Muster::STAYS;
                for ( int i = 0; i < 40 && did == h4::Muster::STAYS && bad.empty(); ++i, ++clicks ) {
                    if ( const char * const w = muster.wrong() )
                        bad.insert( std::string( "the window: " ) + w );
                    for ( int n = rand() % 60; n--; )
                        muster.step( living_ += 40 );
                    const h4::Box in = muster.box();
                    int x[2], y[2];
                    for ( int n = 0; n < 2; ++n ) {
                        x[n] = in.x0 + rand() % ( in.x1 - in.x0 ), y[n] = in.y0 + rand() % ( in.y1 - in.y0 );
                        if ( rand() % 2 && in.x1 - in.x0 == 640 ) {
                            const h4::Box s = muster.seat( rand() % 2, rand() % h4::STACKS );
                            x[n] = ( s.x0 + s.x1 ) / 2, y[n] = ( s.y0 + s.y1 ) / 2;
                        }
                    }
                    const int how = rand() % 12;
                    hinted( [&]( const bool held, char * const to, const uint32_t room ) { muster.hint( x[0], y[0], held, to, room ); }, [&]() { muster.all(); }, x[0], y[0] );
                    if ( how == 0 )
                        muster.ask( x[0], y[0] );
                    else if ( how == 1 )
                        did = muster.key( "<>"[rand() % 2] );
                    else if ( how == 2 )
                        muster.wheel( rand() % 2 ? 1 : -1 );
                    else {
                        wrong += heard( "muster", muster );
                        did = muster.click( x[0], y[0], rand() % 6 == 0 );
                        if ( did == h4::Muster::STAYS && how > 6 ) {
                            muster.hold( true, x[1], y[1] );
                            muster.hold( false, x[1], y[1] );
                        }
                    }
                    if ( did == h4::Muster::READS )
                        did = h4::Muster::STAYS;
                    memcpy( again, screen, sizeof screen );
                    muster.all();
                    if ( memcmp( again, screen, sizeof screen ) ) {
                        size_t from = 0, to = sizeof screen - 1;
                        while ( again[from] == screen[from] )
                            ++from;
                        while ( again[to] == screen[to] )
                            --to;
                        bad.insert( "the window is another when drawn anew: " + std::to_string( from % 640 ) + "," + std::to_string( from / 640 ) + " to " + std::to_string( to % 640 ) + "," + std::to_string( to / 640 ) + " after " + std::to_string( how ) + " at " + std::to_string( x[0] ) + "," + std::to_string( y[0] ) );
                    }
                    if ( folder && i == 39 && k < 12 )
                        picture( ( std::string( folder ) + "/muster" + std::to_string( k ) + "b.ppm" ).c_str() );
                }
                count( has );
                for ( const auto & h : had )
                    if ( h.first & h4::HERO ? has[h.first] != h.second : has[h.first] > h.second )
                        bad.insert( "who was there: " + std::to_string( h.first ) + " " + std::to_string( h.second ) + " -> " + std::to_string( has[h.first] ) );
            }
            most = std::max( most, memoryPeak - before );
            muster.close();
            if ( memoryNow > before + 150000 ) /* the pictures of who goes there now stay */
                bad.insert( "it keeps memory: " + std::to_string( memoryNow - before ) );
            read += static_cast<int>( things + parchments() ) - static_cast<int>( world.relics() );
            if ( world.relics() - parchments() != things )
                bad.insert( "artifacts: " + std::to_string( things ) + " -> " + std::to_string( world.relics() - parchments() ) );
            count( has );
            for ( const auto & h : had )
                if ( h.first & h4::HERO ? has[h.first] != h.second : has[h.first] > h.second )
                    bad.insert( "who is there then: " + std::to_string( h.first ) );
            for ( int i = 0; i < world.armies(); ++i )
                if ( world.army( i ).there && world.army( i ).empty() && world.army( i ).boat == 255 )
                    bad.insert( "an army is empty" );
            for ( uint32_t i = 0; i < world.relics(); ++i ) {
                const h4::Gift & g = world.gift( i );
                worn += g.at != h4::SACK;
                for ( uint32_t j = 0; j < i; ++j )
                    if ( g.at != h4::SACK && world.gift( j ).of == g.of && world.gift( j ).at == g.at )
                        bad.insert( "two artifacts in one place" );
                if ( !( g.of & h4::OF_ALL ) && !world.army( g.of ).there )
                    bad.insert( "artifacts of nobody" );
            }
            news += world.chosen >= 0;
            if ( !panel.open( pack, m, view, world ) || !view.wake( groundKb * 1024, ringKb * 1024 ) )
                bad.insert( std::string( "the map: " ) + h4::lastError );
        }
        for ( const std::string & s : bad )
            printf( "WRONG: %s\n", s.c_str() ), ++wrong;
        printf( "%d windows, %d with two, %d clicks, %d artifacts given, %d parchments, open in %.0f ms, %zu KB; %d wrong\n", windows, twos, clicks, given, read, slowest, most >> 10, wrong );
        return wrong;
    }
    else if ( !strcmp( argv[3], "-caravans" ) ) { /* -caravans WINDOWS SEED [FOLDER]: the caravans and who governs, clicked at random: nobody gets lost; then they arrive */
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        h4::Show show;
        show.open( view, m, screen, canvas );
        framed( show );
        world.lift( true );
        world.eye = world.me;
        static h4::Yard yard;
        std::set<std::string> bad;
        int windows = 0, clicks = 0, sent = 0, came = 0, told = 0, lords = 0, kinds[8] = {}, refused = 0;
        size_t most = 0;
        double slowest = 0;
        uint32_t clock = 1000;
        const auto thing = [&]( const uint32_t i ) -> h4::Thing & { return const_cast<h4::Thing &>( m.thing[i] ); };
        const auto town = [&]( const int i ) -> h4::Town & { return const_cast<h4::Town &>( world.town( i ) ); };
        const auto count = [&]( std::map<int, int> & all ) {
            all.clear();
            const auto add = [&]( const h4::Stack & s ) {
                if ( s.what != h4::NONE )
                    all[s.what] += s.what & h4::HERO ? 1 : s.many;
            };
            for ( int i = 0; i < world.armies(); ++i )
                for ( int k = 0; k < h4::STACKS && world.army( i ).there; ++k )
                    add( world.army( i ).stack[k] );
            for ( int i = 0; i < world.towns(); ++i )
                for ( const h4::Stack & s : world.town( i ).stack )
                    add( s );
            for ( int i = 0; i < h4::STACKS; ++i )
                add( world.stackOf( 0, 2, i ) );
            for ( int i = 0; i < world.caravans(); ++i )
                for ( const h4::Stack & s : world.caravan( i ).stack )
                    add( s );
            for ( uint32_t i = 0; i < m.places; ++i )
                if ( h4::KIND[m.place[i].kind].is == h4::IS_DWELLING )
                    if ( const int who = world.livesIn( h4::World::SITE | static_cast<int>( i ), 0 ); who >= 0 )
                        all[who] += world.waiting( h4::World::SITE | static_cast<int>( i ), 0 );
            uint16_t cells[200];
            for ( int i = 0; i < world.towns(); ++i )
                for ( int k = 0, n = world.captives( i, cells, 200 ); k < n; ++k )
                    ++all[h4::HERO | world.captive( cells[k] ).hero];
            for ( auto i = all.begin(); i != all.end(); )
                i = i->second ? std::next( i ) : all.erase( i );
        };
        /* the first towns are the player's, with a caravan's building, and so are most dwellings */
        std::vector<int> mine;
        for ( int i = 0; i < world.towns(); ++i ) {
            h4::Thing & t = thing( world.town( i ).thing );
            if ( t.owner != world.me && ( mine.size() > 5 || rand() % 3 == 0 ) )
                continue;
            t.owner = static_cast<uint8_t>( world.me );
            town( i ).built |= uint64_t( 1 ) << h4::CARAVAN;
            mine.push_back( i );
        }
        for ( uint32_t i = 0; i < m.places; ++i )
            if ( h4::KIND[m.place[i].kind].is == h4::IS_DWELLING && rand() % 3 )
                thing( m.place[i].thing ).owner = static_cast<uint8_t>( world.me );
        std::vector<int> idle; /* heroes who are nowhere */
        {
            std::map<int, int> all;
            count( all );
            for ( uint32_t i = 0; i < m.heroes; ++i )
                if ( m.hero[i].face && !all.count( static_cast<int>( h4::HERO | i ) ) && !world.deeds( static_cast<int>( i ) ).dead )
                    idle.push_back( static_cast<int>( i ) );
        }
        for ( const int i : mine )
            for ( h4::Stack & s : town( i ).stack ) {
                if ( s.what != h4::NONE || rand() % 3 == 0 )
                    continue;
                if ( rand() % 4 == 0 && !idle.empty() ) {
                    const_cast<uint8_t &>( m.hero[idle.back()].skill[h4::skill::NOBILITY] ) = static_cast<uint8_t>( rand() % 6 );
                    s = { static_cast<uint16_t>( h4::HERO | idle.back() ), 1 };
                    idle.pop_back();
                }
                else
                    s = { static_cast<uint16_t>( rand() % 60 ), static_cast<uint16_t>( 1 + rand() % 300 ) };
            }
        world.choose( -1 );
        int jailed = 0, locked = 0;
        std::vector<int> taken; /* for the prisons: out of armies that keep somebody */
        for ( int i = 0; i < world.armies(); ++i ) {
            h4::Army & a = const_cast<h4::Army &>( world.army( i ) );
            int n = 0;
            for ( const h4::Stack & s : a.stack )
                n += s.what != h4::NONE;
            for ( h4::Stack & s : a.stack )
                if ( a.there && n > 1 && s.what != h4::NONE && s.what & h4::HERO ) {
                    taken.push_back( s.what & ~h4::HERO );
                    s = { h4::NONE, 0 };
                    --n;
                }
        }
        int roads[4] = {}; /* between towns: open, held, none; on another level */
        for ( int a = 0; a < world.towns(); ++a )
            for ( int b = 0, days; b < world.towns(); ++b )
                if ( a != b )
                    ++roads[world.where( world.town( a ) ).level != world.where( world.town( b ) ).level ? 3 : world.road( world.town( a ).thing, b, days )];
        printf( "roads: %d open, %d held, %d none, %d to another level\n", roads[0], roads[1], roads[2], roads[3] );
        for ( int k = 0; k < number( 4, 40 ) && !mine.empty() && bad.empty() && world.ending == h4::World::GOES_ON; ++k ) {
            for ( int32_t & f : world.funds[world.me] )
                f = 20000;
            const int in = mine[rand() % mine.size()];
            const bool guest = getenv( "GUEST" ) != nullptr; /* it is an ally's now, with an army of ours at its gate or without one */
            const h4::Yard::Kind kind = guest ? rand() % 3 ? h4::Yard::CREATE : h4::Yard::MENU : static_cast<h4::Yard::Kind>( rand() % 6 );
            const int of = kind == h4::Yard::VIEW && rand() % 2 ? -1 : in;
            char why[200] = "";
            const size_t before = memoryNow;
            if ( world.where( world.town( in ) ).owner != world.me )
                continue;
            h4::Stack garrison[h4::STACKS];
            const int stations_ = world.caravans();
            if ( guest ) {
                if ( rand() % 5 )
                    for ( int i = 0; i < h4::STACKS && world.gateOf( in ) < 0; ++i )
                        world.move( in, 0, i, 1, i, 0 );
                h4::Thing & t = thing( world.town( in ).thing );
                t.owner = static_cast<uint8_t>( ( world.me + 1 ) % h4::PLAYERS );
                const_cast<uint8_t &>( m.team[t.owner] ) = m.team[world.me];
                memcpy( static_cast<void *>( garrison ), world.town( in ).stack, sizeof garrison );
            }
            if ( kind == h4::Yard::CELLS ) { /* somebody is brought there; who is the player's comes out if there is room */
                for ( int i = rand() % 12; i-- && !taken.empty(); taken.pop_back() ) {
                    h4::Stack s[h4::STACKS];
                    for ( h4::Stack & x : s )
                        x = { h4::NONE, 0 };
                    s[0] = { static_cast<uint16_t>( h4::HERO | taken.back() ), 1 };
                    world.jails( s, rand() % h4::PLAYERS, world.me, rand() % 3 ? in : -1, world.where( world.town( in ) ) .level ? h4::Spot{ 0, 0, 1, false } : h4::Spot{} );
                    ++jailed;
                }
                std::map<int, int> was, is;
                count( was );
                world.releases( in );
                count( is );
                if ( was != is )
                    bad.insert( "somebody is lost in a prison" );
                uint16_t cells[200];
                const int n = world.captives( in, cells, 200 );
                locked = std::max( locked, n );
                h4::Say news;
                while ( world.unheard( news ) )
                    if ( strchr( news.text, '%' ) || !news.text[0] )
                        bad.insert( std::string( "the news of a prison: " ) + news.text );
            }
            if ( !h4::Yard::may( world, kind, of, why, sizeof why ) ) {
                ++refused;
                if ( !why[0] || strchr( why, '%' ) )
                    bad.insert( std::string( "why not: " ) + why );
            }
            else {
                std::map<int, int> had, has;
                count( had );
                memoryPeak = memoryNow;
                view.rest();
                panel.close();
                t = now();
                h3::paletteBegin();
                if ( !yard.open( pack, world, panel, kind, of, screen, canvas ) ) {
                    bad.insert( std::string( "it does not open: " ) + std::to_string( kind ) + ": " + ( h4::lastError ? h4::lastError : "?" ) );
                    h3::paletteEnd( true );
                    break;
                }
                slowest = std::max( slowest, now() - t );
                yard.all();
                h3::paletteEnd( true );
                yard.all();
                ++windows;
                h4::Yard::Did did = h4::Yard::STAYS;
                const int were = world.caravans();
                for ( int i = 0; i < 80 && did == h4::Yard::STAYS && bad.empty(); ++i, ++clicks ) {
                    if ( folder && kinds[yard.kind()]++ % 40 == 0 && kinds[yard.kind()] < 400 )
                        picture( ( std::string( folder ) + "/yard" + std::to_string( yard.kind() ) + "-" + std::to_string( kinds[yard.kind()] ) + ".ppm" ).c_str() );
                    wrong += tipped( store, yard );
                    if ( const char * const w = yard.wrong() )
                        bad.insert( std::string( "window " ) + std::to_string( yard.kind() ) + ": " + w );
                    lords += yard.kind() == h4::Yard::LORD;
                    const int how = rand() % 24;
                    if ( how == 0 )
                        did = yard.key( "\n\n<>cvmb"[rand() % 8] );
                    else if ( how < 5 && rand() % 2 )
                        did = yard.key( how == 3 ? 'l' : 's' );
                    else if ( how == 1 )
                        did = yard.wheel( rand() % 3 - 1 );
                    else if ( how == 2 )
                        did = yard.drag( rand() % 640, rand() % 480 );
                    else if ( how < 6 )
                        did = yard.click( rand() % 640, rand() % 480 );
                    else {
                        h4::Box b{};
                        for ( int n = 0; n < 50 && b.empty(); ++n )
                            b = yard.spot( rand() % yard.spots() );
                        if ( how == 6 ) /* what lies over it */
                            did = yard.key( rand() % 3 ? '\n' : 27 );
                        else if ( !b.empty() )
                            did = yard.click( ( b.x0 + b.x1 ) / 2, ( b.y0 + b.y1 ) / 2, rand() % 5 == 0 );
                    }
                    count( has );
                    if ( has != had )
                        bad.insert( "somebody is lost or doubled after " + std::to_string( how ) );
                    if ( did != h4::Yard::STAYS )
                        break;
                    memcpy( again, screen, sizeof screen );
                    yard.all();
                    if ( memcmp( again, screen, sizeof screen ) )
                        bad.insert( "window " + std::to_string( yard.kind() ) + " is another when drawn anew, after " + std::to_string( how ) );
                }
                sent += std::max( 0, world.caravans() - were );
                most = std::max( most, memoryPeak - before );
                yard.close();
                count( has );
                if ( has != had )
                    bad.insert( "somebody is lost once it is closed" );
                if ( world.loaded() )
                    bad.insert( "a load is left" );
                if ( memoryNow > before + 900000 ) /* pictures of the map that the ways needed stay, and the ways' own room comes back after lean() */
                    bad.insert( "it keeps memory: " + std::to_string( memoryNow - before ) );
            }
            if ( guest ) {
                if ( memcmp( garrison, world.town( in ).stack, sizeof garrison ) )
                    bad.insert( "a guest took from the garrison" );
                for ( int i = stations_; i < world.caravans(); ++i )
                    if ( world.where( world.town( world.caravan( i ).town ) ).owner != world.me || world.caravan( i ).owner != world.me )
                        bad.insert( "a guest's caravan to a strange town" );
                thing( world.town( in ).thing ).owner = static_cast<uint8_t>( world.me );
            }
            if ( const int to = mine[rand() % mine.size()]; k % 2 && to != in && bad.empty() ) { /* by hand: few towns have an open road between them */
                std::map<int, int> had, has;
                count( had );
                if ( world.moveRow( in, 0, 2 ) && !world.send( world.town( in ).thing, to, 1 + rand() % 3 ) )
                    bad.insert( "it does not go" );
                count( has );
                sent += has == had;
                if ( has != had || world.loaded() )
                    bad.insert( "somebody is lost when it goes" );
            }
            if ( k % 6 == 5 ) { /* a day later */
                const int were = world.caravans(), me = world.me;
                const auto due = [&]() {
                    int n = 0;
                    for ( int i = 0; i < world.caravans(); ++i )
                        n += world.caravan( i ).owner == me && world.caravan( i ).day <= world.day;
                    return n;
                };
                const auto ours = [&]() {
                    int n = 0;
                    for ( int i = 0; i < world.armies(); ++i )
                        n += world.army( i ).there && world.army( i ).owner == me && !world.army( i ).empty();
                    return n;
                };
                const int had = ours();
                world.yield();
                for ( h4::World::Turn is; ( is = world.rival( clock += 40 ) ) != h4::World::DONE; )
                    if ( is == h4::World::FIGHTS )
                        fight( false );
                came += std::max( 0, were - world.caravans() );
                for ( int i = 0; i < world.caravans(); ++i )
                    if ( const h4::Caravan & c = world.caravan( i ); world.arrived( c ) && c.owner == me && world.where( world.town( c.town ) ).owner == me && std::any_of( world.town( c.town ).stack, world.town( c.town ).stack + h4::STACKS, []( const h4::Stack & s ) { return s.what == h4::NONE; } ) && due() )
                        bad.insert( "one waits though there is room" );
                h4::Say s;
                int heard = 0;
                for ( int n = 0; n < 40 && world.tidings( s ); ++n ) {
                    told += strstr( s.text, "aravan" ) != nullptr;
                    ++heard;
                    if ( strstr( s.text, "%town" ) || strstr( s.text, "%count" ) || strstr( s.text, "%hero" ) || strstr( s.text, "%days" ) || strstr( s.text, "%Count" ) )
                        bad.insert( std::string( "what is told: " ) + s.text );
                }
                if ( !heard && ( due() || ours() > had ) && world.ending == h4::World::GOES_ON ) /* they camp as an army or wait before the town: that is told in the morning */
                    bad.insert( "they camp or wait, and nothing is told" );
            }
        }
        for ( const std::string & s : bad )
            printf( "WRONG: %s\n", s.c_str() ), ++wrong;
        printf( "%zu towns, %d windows, %d refused, %d clicks, %d brought to prison, %d in one, %d of governors, %d sent, %d arrived, %d times told, %d on the way; open in %.0f ms, %zu KB; %d wrong\n", mine.size(), windows, refused, clicks, jailed, locked, lords, sent, came, told, world.caravans(), slowest, most >> 10, wrong );
        return wrong;
    }
    else if ( !strcmp( argv[3], "-posts" ) ) { /* -posts WINDOWS SEED [FOLDER]: who guards mines and passes, clicked at random: nobody gets lost, nothing is taken from allies and the sworn */
        std::set<int> hollow; /* in the campaigns: a hero who was brought along stands there later */
        for ( int i = 0; i < world.armies(); ++i )
            if ( world.army( i ).there && world.army( i ).empty() )
                hollow.insert( i );
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        h4::Show show;
        show.open( view, m, screen, canvas );
        framed( show );
        world.lift( true );
        world.eye = world.me;
        static h4::Yard yard;
        std::set<std::string> bad;
        std::vector<uint32_t> posts;
        for ( uint32_t i = 0; i < m.places; ++i )
            if ( const auto is = h4::KIND[m.place[i].kind].is; ( is == h4::IS_MINE || is == h4::IS_GARRISON ) && m.thing[m.place[i].thing].kind != h4::GONE )
                posts.push_back( i );
        using Lot = std::map<std::pair<int, int>, int>;
        const auto add = []( Lot & all, const h4::Stack ( &s )[h4::STACKS], const int where ) {
            for ( const h4::Stack & k : s )
                if ( k.what != h4::NONE )
                    all[{ where, k.what }] += k.what & h4::HERO ? 1 : k.many;
        };
        const auto count = [&]( const int where = 0 ) {
            Lot all;
            for ( int i = 0; i < world.armies(); ++i )
                if ( world.army( i ).there )
                    add( all, world.army( i ).stack, where );
            for ( uint32_t i = 0; i < m.bands; ++i )
                add( all, m.band[i].stack, where );
            return all;
        };
        const auto carried = [&]() {
            int n = 0;
            for ( uint32_t i = 0; i < world.relics(); ++i )
                n += ( world.gift( i ).of & h4::OF_ALL ) != 0 || ( world.gift( i ).of < world.armies() && world.army( world.gift( i ).of ).there );
            return n;
        };
        int windows = 0, clicks = 0, alone = 0, allied = 0, sworn = 0, came = 0, left = 0, moved = 0, passes = 0, shots = 0;
        double slowest = 0;
        size_t most = 0;
        for ( int k = 0; k < number( 4, 40 ) && !posts.empty() && bad.empty(); ++k ) {
            const uint32_t at = posts[rand() % posts.size()];
            const h4::Thing & t = m.thing[m.place[at].thing];
            h4::Place & p = const_cast<h4::Place &>( m.place[at] );
            const bool ally = rand() % 4 == 0;
            const int army = ally || rand() % 3 ? world.nextArmy( rand() % std::max( 1, world.armies() ) ) : -1;
            if ( ( ally && army < 0 ) || ( army >= 0 && world.army( army ).boat != 255 ) )
                continue;
            const_cast<h4::Thing &>( t ).owner = static_cast<uint8_t>( ally ? ( world.me + 1 ) % h4::PLAYERS : world.me );
            if ( ally )
                const_cast<uint8_t &>( m.team[t.owner] ) = m.team[world.me];
            p.stays = rand() % 4 == 0;
            if ( army >= 0 )
                world.choose( army );
            if ( !world.lodges( t, army ) ) {
                bad.insert( "nobody is let in" );
                break;
            }
            const int site = world.inn;
            world.inn = -1;
            h4::Stack ( &in )[h4::STACKS] = m.band[p.band].stack;
            if ( rand() % 2 )
                for ( h4::Stack & s : in )
                    if ( s.what == h4::NONE && rand() % 3 == 0 )
                        s = { static_cast<uint16_t>( rand() % 60 ), static_cast<uint16_t>( 1 + rand() % 90 ) };
            const Lot had = count();
            const int bags = carried();
            Lot guards;
            add( guards, in, 0 );
            const size_t before = memoryNow;
            memoryPeak = memoryNow;
            view.rest();
            panel.close();
            const double t0 = now();
            h3::paletteBegin();
            if ( !yard.open( pack, world, panel, h4::Yard::POST, site, screen, canvas ) ) {
                bad.insert( std::string( "it does not open: " ) + ( h4::lastError ? h4::lastError : "?" ) );
                h3::paletteEnd( true );
                break;
            }
            slowest = std::max( slowest, now() - t0 );
            yard.all();
            h3::paletteEnd( true );
            yard.all();
            ++windows;
            alone += army < 0, allied += ally, sworn += p.stays, passes += h4::KIND[p.kind].is == h4::IS_GARRISON;
            if ( folder && shots < 12 )
                picture( ( std::string( folder ) + "/post" + std::to_string( shots++ ) + ".ppm" ).c_str() );
            const int days = army >= 0 ? world.army( army ).left : -1, atMost = army >= 0 ? world.mostOf( world.army( army ), false ) : 0;
            h4::Yard::Did did = h4::Yard::STAYS;
            for ( int i = 0; i < 60 && did == h4::Yard::STAYS && bad.empty(); ++i, ++clicks ) {
                wrong += tipped( store, yard );
                if ( const char * const w = yard.wrong() )
                    bad.insert( std::string( "the window: " ) + w );
                h4::Box b{};
                for ( int n = 0; n < 50 && b.empty(); ++n )
                    b = yard.spot( rand() % yard.spots() );
                const int how = rand() % 20;
                Lot was;
                add( was, in, 0 );
                did = how == 0 ? yard.key( rand() % 2 ? '\n' : 27 ) : how == 1 ? yard.click( rand() % 640, rand() % 480 ) : how == 2 ? yard.drag( rand() % 640, rand() % 480 ) : b.empty() ? did : yard.click( ( b.x0 + b.x1 ) / 2, ( b.y0 + b.y1 ) / 2, rand() % 5 == 0 );
                Lot is;
                add( is, in, 0 );
                moved += is != was;
                if ( count() != had )
                    bad.insert( "somebody is lost or doubled" );
                for ( const auto & [who, n] : guards )
                    if ( ( ally || p.stays ) && ( !is.count( who ) || is[who] < n ) )
                        bad.insert( ally ? "something is taken from an ally" : "who has sworn has left" );
                for ( const auto & [who, n] : is )
                    if ( ( ally || p.stays ) && who.second & h4::HERO && !guards.count( who ) )
                        bad.insert( "a hero has joined them" );
                if ( p.guarded != !is.empty() && is != was )
                    bad.insert( "guarded or not" );
                if ( world.lodger() >= 0 && ( !world.army( world.lodger() ).there || world.army( world.lodger() ).empty() ) )
                    bad.insert( "an empty army" );
                /* in parts of all it could: other creatures go at another pace. A slower one that comes along for a while makes some of it good again, as in a town */
                if ( army >= 0 && world.lodger() == army && world.army( army ).left > days && world.army( army ).left * 100.0 / std::max( 1, world.mostOf( world.army( army ), false ) ) > days * 100.0 / std::max( 1, atMost ) + 15 )
                    bad.insert( "it can go further than before: " + std::to_string( days ) + " of " + std::to_string( atMost ) + ", now " + std::to_string( world.army( army ).left ) + " of " + std::to_string( world.mostOf( world.army( army ), false ) ) );
                if ( did != h4::Yard::STAYS )
                    break;
                memcpy( again, screen, sizeof screen );
                yard.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    bad.insert( "another when drawn anew" );
            }
            most = std::max( most, memoryPeak - before );
            yard.close();
            came += army < 0 && world.lodger() >= 0;
            left += army >= 0 && world.lodger() < 0;
            if ( carried() != bags )
                bad.insert( "artifacts of nobody" );
            if ( memoryNow > before + 100000 )
                bad.insert( "it keeps memory: " + std::to_string( memoryNow - before ) );
            for ( int i = 0; i < world.armies(); ++i )
                if ( const h4::Army & a = world.army( i ); a.there && !hollow.count( i ) && a.owner == world.me && ( a.empty() || a.figure < 0 || a.left < 0 ) )
                    bad.insert( "an army that is none: " + std::to_string( i ) + ( a.empty() ? " is empty" : "" ) + ", figure " + std::to_string( a.figure ) + ", " + std::to_string( a.left ) + " left, lodger " + std::to_string( world.lodger() ) + ", first " + std::to_string( a.stack[0].what ) );
            if ( rand() % 5 == 0 )
                world.endDay();
        }
        for ( const std::string & s : bad )
            printf( "WRONG: %s\n", s.c_str() ), ++wrong;
        printf( "%zu places, %d windows (%d passes, %d without an army, %d of allies, %d sworn), %d clicks, %d moves, %d came out, %d stayed there; open in %.0f ms, %zu KB; %d wrong\n", posts.size(), windows, passes, alone, allied, sworn, clicks, moved, came, left, slowest, most >> 10, wrong );
        return wrong;
    }
    else if ( !strcmp( argv[3], "-shade" ) ) { /* -shade ROUNDS SEED: Stealth: who is seen, whose cells are kept, what is learnt by slipping by, and who waits hidden */
        srand( number( 5, 1 ) );
        world.lift( true );
        std::set<std::string> bad;
        int by = 0, kept = 0, hidden = 0, found = 0, learnt = 0, caught = 0;
        uint32_t clock = 1000;
        const auto army = [&]( const int i ) -> h4::Army & { return const_cast<h4::Army &>( world.army( i ) ); };
        const auto deeds = [&]( const int i ) -> h4::Deeds & { return const_cast<h4::Deeds &>( world.deeds( i ) ); };
        for ( int n = 0; n < number( 4, 40 ) && m.heroes; ++n ) {
            const int mine = world.nextArmy( rand() % std::max( 1, world.armies() ) );
            std::vector<int> wild;
            for ( int i = 0; i < world.armies(); ++i )
                if ( const h4::Army & b = world.army( i ); b.there && b.owner >= h4::PLAYERS && !b.empty() && b.boat == 255 && !b.at.up )
                    wild.push_back( i );
            if ( mine < 0 || wild.empty() || army( mine ).boat != 255 )
                break;
            const int foe = wild[rand() % wild.size()];
            h4::Army & a = army( mine );
            h4::Army & b = army( foe );
            /* two cells from it, where it comes to in one step after another */
            std::vector<h4::Spot> near;
            for ( int r = -2; r <= 2; ++r )
                for ( int c = -2; c <= 2; ++c )
                    if ( const h4::Spot s{ static_cast<int16_t>( b.at.row + r ), static_cast<int16_t>( b.at.column + c ), b.at.level, false };
                         m.index( s.row, s.column ) >= 0 && world.ways().there( s ) && !world.ways().sea( s ) && world.ways().held( s ) == h4::Ways::FREE && !world.ways().enters( s ) && !world.ways().blocked( s ) && world.ways().reaches( b.at, s ) )
                        near.push_back( s );
            if ( near.size() < 2 )
                continue;
            const int hero = rand() % static_cast<int>( m.heroes ), sly = rand() % 6, scouts = rand() % 6;
            for ( h4::Stack & s : a.stack )
                s = { h4::NONE, 0 };
            a.stack[0] = { static_cast<uint16_t>( h4::HERO | hero ), 1 };
            deeds( hero ).dead = false;
            deeds( hero ).spells = 0;
            m.hero[hero].trade = static_cast<uint8_t>( rand() % 48 );
            m.hero[hero].skill[h4::skill::STEALTH] = static_cast<uint8_t>( sly );
            m.hero[hero].skill[h4::skill::SCOUTING] = static_cast<uint8_t>( scouts );
            const bool bandits = rand() % 3 == 0;
            for ( h4::Stack & s : b.stack )
                if ( s.what != h4::NONE && bandits )
                    s = { h4::NONE, 0 };
            for ( int c = 0; c < world.creatures() && bandits; ++c )
                if ( !strcasecmp( world.creature( c ).word, "bandit" ) )
                    b.stack[0] = { static_cast<uint16_t>( c ), 30 };
            const h4::Spot from = near[rand() % near.size()], to = near[rand() % near.size()];
            if ( from.is( to ) )
                continue;
            if ( rand() % 2 ) { /* far away it is not found, but by who sees that far */
                const int far = 5 + rand() % 14;
                const h4::Spot was = a.at;
                a.at = { static_cast<int16_t>( b.at.row + far ), b.at.column, b.at.level, false };
                bool others = false;
                for ( int i = 0; i < world.armies(); ++i )
                    others = others || ( i != mine && world.army( i ).there && world.army( i ).owner == world.me );
                const int is = world.hides( b.stack );
                const bool none = is && !( far <= world.farthest( a ) && world.spies( a.stack ) >= is );
                if ( !others && !world.unseen( foe, world.me ) != !none && std::none_of( &world.town( 0 ), &world.town( 0 ) + world.towns(), [&]( const h4::Town & t ) { return m.thing[t.thing].owner == world.me; } ) )
                    bad.insert( "it is seen where it is not, or the other way round" );
                a.at = was;
                hidden += none;
            }
            world.moves( mine, from, 255 );
            world.choose( mine );
            a.left = 3000;
            const int spies = world.spies( b.stack ), is = world.hides( b.stack );
            const bool veiled = is > scouts + 1;
            bool alone = std::none_of( &world.town( 0 ), &world.town( 0 ) + world.towns(), [&]( const h4::Town & t ) { return m.thing[t.thing].owner == world.me; } );
            for ( int i = 0; i < world.armies(); ++i )
                alone = alone && !( i != mine && world.army( i ).there && world.army( i ).owner == world.me && !world.army( i ).empty() );
            if ( !alone && veiled )
                continue;
            if ( bandits && world.unseen( foe, world.me ) != veiled )
                bad.insert( "bandits beside it" );
            const uint32_t before = world.deeds( hero ).experience;
            if ( !world.plan( to ) )
                continue;
            if ( !world.ways().reaches( b.at, to ) ) /* the army itself is in between */
                continue;
            const bool keeps = world.ways().guarded( to ) >= 0, passes = sly > 1 && spies + 1 < sly;
            int around = 0; /* another one may keep it too */
            for ( int i = 0; i < world.armies(); ++i )
                around += i != foe && world.army( i ).there && !world.army( i ).empty() && world.army( i ).owner != world.me && world.army( i ).at.level == to.level && abs( world.army( i ).at.row - b.at.row ) < 6 && abs( world.army( i ).at.column - b.at.column ) < 6; /* near any cell of the way, not only its end */
            if ( world.ways().costTo( to ) > 1000 ) /* a long way round: who knows whom it passes */
                ++around;
            if ( !around && !veiled && keeps == passes )
                bad.insert( passes ? "it is kept though nobody sees it" : "it slips by though it is seen" );
            if ( !around && veiled && keeps )
                bad.insert( "it knows of whom it does not see" );
            ( keeps ? kept : by )++;
            if ( !world.go( clock ) )
                continue;
            h4::World::Event e;
            while ( ( e = world.walk( clock ) ) == h4::World::NOTHING )
                clock += 40;
            if ( e == h4::World::MET )
                ++caught;
            else {
                const uint32_t now_ = world.deeds( hero ).experience;
                learnt += now_ > before;
                if ( now_ > before && ( !passes && !around ) )
                    bad.insert( "it learns though it was seen" );
                if ( passes && world.say->kind != h4::Say::TELLS && now_ > before )
                    bad.insert( "it is not told of it" );
                if ( world.say->kind == h4::Say::TELLS && ( !world.say->text[0] || strchr( world.say->text, '%' ) || !world.say->icons ) )
                    bad.insert( std::string( "the words: " ) + world.say->text );
                world.say->kind = h4::Say::NOTHING;
                world.say->icons = 0;
                if ( bandits && !veiled )
                    ++found;
            }
        }
        printf( "%d ways past, %d kept, %d not seen from afar, %d found, %d times learnt, %d ran into one\n", by, kept, hidden, found, learnt, caught );
        for ( const auto & s : bad )
            printf( "WRONG: %s\n", s.c_str() );
        printf( "%zu wrong\n", bad.size() );
        return !bad.empty();
    }
    else if ( !strcmp( argv[3], "-charms" ) ) { /* -charms SPELLS SEED [FOLDER]: the spells on the map, chosen at random, do what they say and nothing else; and their windows */
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        h4::Show show;
        show.open( view, m, screen, canvas );
        framed( show );
        world.lift( true );
        tell( show );
        show.go( 0, 0, 0 );
        static h4::Sheet sheet;
        std::map<std::string, int> done;
        std::set<std::string> bad;
        int windows = 0, refused = 0, clicks = 0, halves = 0, called = 0;
        double slowest = 0;
        size_t most = 0;
        uint32_t clock = 1000;
        const auto deeds = [&]( const int i ) -> h4::Deeds & { return const_cast<h4::Deeds &>( world.deeds( i ) ); };
        const auto march = [&]( const int i ) -> h4::March & { return const_cast<h4::March &>( world.march( i ) ); };
        const auto army = [&]( const int i ) -> h4::Army & { return const_cast<h4::Army &>( world.army( i ) ); };
        const auto window = [&]( const std::string & name ) {
            h3::paletteBegin();
            sheet.all();
            h3::paletteEnd( true );
            sheet.all();
            static bool shown[3][8];
            bool & was = shown[name[0] == 'h' ? 1 : name[0] == 'b' ? 2 : 0][std::min( 7, name[0] == 'h' ? sheet.seats() : atoi( name.c_str() + 1 ) )];
            if ( folder && !was )
                picture( ( std::string( folder ) + "/" + name + ".ppm" ).c_str() );
            was = true;
            h4::Sheet::Did did = h4::Sheet::STAYS;
            for ( int i = 0; i < 30 && did == h4::Sheet::STAYS; ++i, ++clicks ) {
                if ( const char * const w = sheet.wrong() )
                    bad.insert( std::string( "a window: " ) + w );
                int x = rand() % 640, y = rand() % 480;
                if ( rand() % 2 && sheet.seats() )
                    if ( const h4::Box b = sheet.seat( rand() % sheet.seats() ); !b.empty() )
                        x = ( b.x0 + b.x1 ) / 2, y = ( b.y0 + b.y1 ) / 2;
                wrong += heard( "sheet", sheet );
                hinted( [&]( const bool held, char * const to, const uint32_t room ) { sheet.hint( x, y, held, to, room ); }, [&]() { sheet.all(); }, x, y );
                did = rand() % 4 ? sheet.click( x, y ) : sheet.key( "<>"[rand() % 2] );
                memcpy( again, screen, sizeof screen );
                sheet.all();
                if ( did == h4::Sheet::STAYS && memcmp( again, screen, sizeof screen ) )
                    bad.insert( "a window is another when drawn anew" );
            }
            if ( did == h4::Sheet::STAYS )
                did = sheet.key( rand() % 2 ? '\n' : 27 );
            ++windows;
            return did;
        };
        const auto aside = [&]( const auto & opens, const std::string & name, int & whom ) { /* instead of the map */
            view.rest();
            panel.close();
            const size_t before = memoryNow;
            memoryPeak = memoryNow;
            t = now();
            if ( !opens() )
                bad.insert( std::string( "a window: " ) + h4::lastError );
            else {
                slowest = std::max( slowest, now() - t );
                const h4::Sheet::Did did = window( name );
                whom = did == h4::Sheet::CHOSEN ? sheet.whom() : -1;
                most = std::max( most, memoryPeak - before );
                sheet.close();
            }
            if ( memoryNow > before + 4096 )
                bad.insert( "a window keeps memory: " + std::to_string( memoryNow - before ) );
            if ( !panel.open( pack, m, view, world ) || !view.wake( groundKb * 1024, ringKb * 1024 ) )
                bad.insert( std::string( "the map: " ) + h4::lastError );
            tell( show );
            show.all();
        };
        const char * const WORDS[] = { "bind wound", "heal", "regeneration", "mass healing", "divine intervention", "summon boat", "town gate", "mire", "pathfinding", "visions" };
        std::vector<h4::Spot> shore;
        for ( int l = 0; l < m.levels; ++l )
            for ( int r = 0; r < m.size; ++r )
                for ( int c = 0; c < m.size; ++c ) {
                    const h4::Spot s{ static_cast<int16_t>( r ), static_cast<int16_t>( c ), static_cast<uint8_t>( l ), false };
                    if ( m.index( r, c ) < 0 || world.ways().sea( s ) || !world.ways().there( s ) || world.ways().enters( s ) )
                        continue;
                    for ( int d = 0; d < h4::DIRECTIONS; ++d )
                        if ( h4::Spot to; world.ways().next( s, d, to ) && world.ways().there( to ) && world.ways().sea( to ) ) {
                            shore.push_back( s );
                            break;
                        }
                }
        for ( int n = 0; n < number( 4, 60 ) && m.heroes; ++n ) {
            world.choose( world.nextArmy( rand() % std::max( 1, world.armies() ) ) );
            if ( world.chosen < 0 )
                break;
            const int mine = world.chosen;
            h4::Army & a = army( mine );
            /* some heroes and who else there is */
            const h4::Army kept = a;
            const int first = rand() % static_cast<int>( m.heroes ), heroes = 1 + rand() % std::min<int>( 7, static_cast<int>( m.heroes ) );
            std::vector<int> who;
            for ( int i = 0; i < h4::STACKS; ++i )
                if ( i < heroes ) {
                    const int h = ( first + i ) % static_cast<int>( m.heroes );
                    who.push_back( h );
                    a.stack[i] = { static_cast<uint16_t>( h4::HERO | h ), 1 };
                    h4::Deeds & d = deeds( h );
                    std::fill( std::begin( m.hero[h].skill ), std::end( m.hero[h].skill ), static_cast<uint8_t>( rand() % 3 ? 5 : rand() % 6 ) );
                    for ( int s = 0; s < world.spells(); ++s )
                        if ( world.spell( s ).is( h4::TEACHABLE ) )
                            world.learnSpell( h, s );
                    d.dead = i && rand() % 5 == 0;
                    d.level = static_cast<uint8_t>( 1 + rand() % 25 );
                    d.hurt = static_cast<int16_t>( rand() % 3 ? rand() % world.healthOf( h ) : 0 );
                    d.points = static_cast<int16_t>( rand() % 40 );
                }
                else
                    a.stack[i] = rand() % 2 ? h4::Stack{ static_cast<uint16_t>( rand() % world.creatures() ), static_cast<uint16_t>( 1 + rand() % 60 ) } : h4::Stack{ h4::NONE, 0 };
            for ( int i = 0; i < world.armies(); ++i )
                if ( world.army( i ).there && world.army( i ).empty() && rand() % 2 )
                    march( i ).sailor = static_cast<uint8_t>( 1 + rand() % 2 * world.me );
            a.left = 1500;
            const int hero = who[0], spell = h4::spellOf( world, WORDS[rand() % 10] );
            const std::string word = world.spell( spell ).word;
            if ( ( word == "summon boat" && !shore.empty() ) || rand() % 4 == 0 ) /* to the water, when there is a way */
                for ( int tries = 0; tries < 12 && !shore.empty(); ++tries ) {
                    const h4::Spot & s = shore[rand() % shore.size()];
                    if ( s.level != a.at.level || !world.plan( s ) )
                        continue;
                    for ( int legs = 0; legs < 40 && world.chosen == mine; ++legs ) {
                        a.left = 3000;
                        if ( !world.go( clock ) )
                            break;
                        h4::World::Event e = h4::World::NOTHING;
                        while ( world.walking() )
                            e = world.walk( clock += 5000 );
                        if ( e != h4::World::TIRED )
                            break;
                    }
                    break;
                }
            const int points = deeds( hero ).points, cost = world.asks( hero, spell );
            const bool can = world.castable( hero, spell );
            if ( can != ( world.knows( hero, spell ) && points >= cost && !deeds( hero ).dead ) )
                bad.insert( word + ": whether it can be cast" );
            std::vector<int> hurt;
            for ( const int h : who )
                hurt.push_back( deeds( h ).hurt );
            uint16_t needy[h4::STACKS];
            const int many = world.needy( needy );
            int ships = 0, whom = -1;
            for ( int i = 0; i < world.armies(); ++i )
                ships += world.army( i ).there && world.army( i ).empty();
            const h4::Spot at = a.at;
            h4::World::Cast is = world.cast( hero, spell );
            if ( !can ) {
                if ( is != h4::World::REFUSED || deeds( hero ).points != points )
                    bad.insert( word + ": it is cast all the same" );
            }
            else if ( is == h4::World::WHOM ) {
                if ( many < 2 )
                    bad.insert( word + ": a question with one answer" );
                aside( [&] { return sheet.open( pack, world, spell, screen, canvas ); }, "h" + std::to_string( many ), whom );
                if ( whom >= 0 )
                    is = world.cast( hero, spell, whom );
                if ( whom >= 0 && is != h4::World::WORKED )
                    bad.insert( word + ": the one who was chosen" );
            }
            const h4::Say & s = *world.say;
            if ( can && is == h4::World::REFUSED ) {
                ++refused;
                if ( s.kind != h4::Say::TELLS || !s.text[0] || strchr( s.text, '%' ) )
                    bad.insert( word + ": why not: " + s.text );
            }
            else if ( is != h4::World::REFUSED )
                ++done[word + ( is == h4::World::WHOM ? ": no" : "" )];
            const bool works = is == h4::World::WORKED || is == h4::World::GATED;
            if ( deeds( hero ).points != points - ( works ? cost : 0 ) )
                bad.insert( word + ": the points" );
            const int power = word == "regeneration" ? 9999 : world.powerOf( hero, spell );
            const bool all = word == "mass healing" || word == "divine intervention", one = word == "bind wound" || word == "heal" || word == "regeneration";
            int healed = 0;
            for ( size_t i = 0; i < who.size(); ++i ) {
                const h4::Deeds & d = deeds( who[i] );
                healed += d.hurt != hurt[i];
                if ( d.hurt != hurt[i] && ( d.dead || d.hurt != std::max( 0, hurt[i] - power ) || !( all || one ) ) )
                    bad.insert( word + ": the wounds" );
            }
            if ( works && ( all ? healed != many : one ? healed != 1 : healed ) )
                bad.insert( word + ": how many are healed" );
            int now_ = 0;
            for ( int i = 0; i < world.armies(); ++i )
                now_ += world.army( i ).there && world.army( i ).empty();
            if ( now_ != ships )
                bad.insert( word + ": how many ships there are" );
            if ( word == "summon boat" && works ) {
                int beside = 0;
                for ( int i = 0; i < world.armies(); ++i )
                    if ( const h4::Army & b = world.army( i ); b.there && b.empty() && b.at.level == a.at.level && std::max( abs( b.at.row - a.at.row ), abs( b.at.column - a.at.column ) ) == 1 && world.march( i ).sailor == world.me + 1 )
                        beside += world.ways().sea( b.at ) && world.ways().held( b.at ) == h4::Ways::SHIP;
                if ( !beside )
                    bad.insert( "the ship did not come" );
                called += beside > 0;
            }
            else if ( word == "town gate" && is == h4::World::GATED ) {
                if ( world.gate < 0 || world.where( world.town( world.gate ) ).owner != world.me || world.gateOf( world.gate ) != mine || a.boat != 255 || !world.ways().there( a.at ) || world.ways().held( a.at ) != h4::Ways::OWN )
                    bad.insert( "the army is not at the town" );
                if ( !at.is( a.at ) && world.ways().held( at ) != h4::Ways::FREE )
                    bad.insert( "the army is still where it was" );
            }
            else if ( !at.is( a.at ) )
                bad.insert( word + ": the army is elsewhere" );
            else if ( word == "pathfinding" && works ) {
                if ( !world.march( mine ).finds )
                    bad.insert( "the ways are not found" );
                if ( world.castable( hero, spell ) && world.cast( hero, spell ) != h4::World::REFUSED )
                    bad.insert( "pathfinding twice" );
            }
            else if ( word == "visions" && works ) {
                for ( int i = 0; i < world.armies(); ++i )
                    if ( const h4::Army & b = world.army( i ); b.there && b.at.level == a.at.level && abs( b.at.row - a.at.row ) + abs( b.at.column - a.at.column ) < 10 && world.insight( i ) < 4 )
                        bad.insert( "an army is not seen through" );
            }
            else if ( word == "mire" && is == h4::World::WHERE ) {
                int hit = -1, targets = 0;
                for ( int i = 0; i < world.armies(); ++i )
                    if ( world.mires( hero, i ) && !( rand() % ++targets ) )
                        hit = i;
                if ( hit >= 0 ) {
                    const uint8_t was_ = world.march( hit ).mired;
                    const bool some = world.mire( hero, hit );
                    ++done[some ? "in the mire" : "resisted"];
                    if ( deeds( hero ).points != points - cost || some != ( world.march( hit ).mired != was_ ) || world.army( hit ).owner == world.me )
                        bad.insert( "the mire" );
                    int frames = 0;
                    while ( show.step( 0, 1000000 ) ) /* what the day before has changed */
                        ;
                    for ( show.go( m.x( world.army( hit ).at.row, world.army( hit ).at.column ) - 320, m.y( world.army( hit ).at.row, world.army( hit ).at.column ) - 240, a.at.level ); world.shines( clock += 40 ); ++frames ) {
                        while ( show.step( clock, 1000000 ) )
                            ;
                        if ( frames == 12 && folder )
                            picture( ( std::string( folder ) + ( some ? "/mire.ppm" : "/resisted.ppm" ) ).c_str() );
                    }
                    while ( show.step( 0, 1000000 ) )
                        ;
                    tell( show );
                    memcpy( again, screen, sizeof screen );
                    show.all();
                    if ( memcmp( again, screen, sizeof screen ) )
{
                        size_t k = 0, many_ = 0;
                        for ( size_t q = sizeof screen; q--; )
                            if ( again[q] != screen[q] )
                                k = q, ++many_;
                        bad.insert( "the map after a spell: " + std::to_string( many_ ) + " at " + std::to_string( k % 640 ) + "," + std::to_string( k / 640 ) );
                    }
                    if ( frames < 5 )
                        bad.insert( "the mire is not seen " + std::to_string( frames ) + ( some ? " mire" : " resisted" ) );
                }
            }
            if ( can && is == h4::World::REFUSED )
                hear( show, nullptr, false );
            if ( rand() % 6 == 0 ) { /* what is known of somebody */
                int i = rand() % world.armies(), no;
                for ( int k = 0; k < world.armies() && ( !world.army( i ).there || world.army( i ).empty() ); ++k )
                    i = ( i + 1 ) % world.armies();
                if ( world.army( i ).there && !world.army( i ).empty() )
                    aside( [&] { return sheet.look( pack, world, i, screen, canvas ); }, "a" + std::to_string( world.insight( i ) ), no );
                const int first = rand() % static_cast<int>( m.things ); /* or of who is inside of something */
                for ( int k = 0, held = -1; k < static_cast<int>( m.things ) && held < 0; ++k )
                    if ( ( held = world.heldAt( m.thing[( first + k ) % m.things] ) ) >= 0 )
                        aside( [&] { return sheet.look( pack, world, held, screen, canvas ); }, "b" + std::to_string( world.insight( held ) ), no );
            }
            if ( rand() % 8 == 0 ) { /* the next day: half as far, and nothing lasts */
                for ( int i = 0; i < world.armies(); ++i )
                    march( i ).mired = 0;
                march( mine ).mired = 127;
                world.endDay();
                const int full = a.left;
                world.eye = world.me;
                world.yield( true );
                const int day = world.day;
                for ( int k = 0; k < 40000 && world.rival( clock += 5000 ) != h4::World::DONE; ++k )
                    if ( world.against() != h4::World::PEACE )
                        world.spare();
                if ( world.ending != h4::World::GOES_ON )
                    break;
                if ( !a.there || world.day != day )
                    break;
                ++halves;
                if ( march( mine ).mired || a.left * 2 > full + 2 || a.left * 2 < full - 2 - full / 2 )
                    bad.insert( "the mire: " + std::to_string( a.left ) + " of " + std::to_string( full ) );
                if ( march( mine ).finds || deeds( hero ).spells & h4::SIGHT )
                    bad.insert( "a spell lasts" );
            }
            if ( !a.there )
                break;
            if ( rand() % 2 ) /* those again who were there */
                memcpy( a.stack, kept.stack, sizeof a.stack );
        }
        for ( const auto & d : done )
            printf( "%s %d, ", d.first.c_str(), d.second );
        printf( "refused %d; %d ships beside, %d days; %d windows, %d clicks, %.0f ms, %zu KB\n", refused, called, halves, windows, clicks, slowest, most >> 10 );
        for ( const std::string & w : bad )
            printf( "WRONG: %s\n", w.c_str() ), ++wrong;
        printf( "%d wrong\n", wrong );
    }
    else if ( !strcmp( argv[3], "-skills" ) ) { /* -skills HEROES SEED [FOLDER]: heroes rise from the first level to the last, by what is offered; now and then in the window */
        namespace sk = h4::skill;
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        std::set<std::string> bad;
        std::map<int, int> trades, kinds;
        if ( !m.heroes )
            return printf( "no heroes\n0 wrong\n" ), 0;
        view.rest();
        panel.close();
        static h4::Choice choice;
        const size_t resting = memoryNow;
        int windows = 0, clicks = 0, none = 0;
        double slowest = 0, drawn = 0;
        size_t most = 0;
        for ( int n = 0; n < number( 4, 100 ); ++n ) {
            const int who = rand() % static_cast<int>( m.heroes );
            h4::Hero & h = m.hero[who];
            h4::Deeds & d = const_cast<h4::Deeds &>( world.deeds( who ) );
            memset( h.skill, 0, sizeof h.skill );
            const int basic = rand() % 11;
            h.trade = static_cast<uint8_t>( basic );
            h.first = static_cast<uint8_t>( basic + 1 );
            h.offered = 0;
            sk::begins( basic, h.skill );
            d.level = 1;
            d.hurt = 0;
            memset( d.known, 0, sizeof d.known );
            const int until = 1 + rand() % sk::LAST_LEVEL;
            for ( int level = 1; level < until; ++level ) {
                uint8_t was[sk::SKILLS], offer[sk::OFFERS];
                memcpy( was, h.skill, sizeof was );
                int many, k;
                const auto valid = [&]( const int one ) {
                    if ( one < 0 || one >= sk::SKILLS )
                        return false;
                    return was[one] < sk::MOST && sk::ripe( was, one ) && ( was[one] || m.mayLearn( one ) ) && ( was[sk::familyOf( one )] || one < sk::FAMILIES );
                };
                if ( rand() % 60 == 0 || ( folder && n < 12 && level == until - 1 ) ) {
                    ++windows;
                    memoryPeak = memoryNow;
                    h3::paletteBegin();
                    double t0 = now();
                    if ( !choice.open( pack, world, who, screen, canvas ) )
                        return printf( "WRONG: the window: %s\n", h4::lastError ), 1;
                    slowest = std::max( slowest, now() - t0 );
                    choice.all();
                    h4::Notice::count( pack, canvas );
                    h3::paletteEnd( true );
                    t0 = now();
                    choice.all();
                    drawn = std::max( drawn, now() - t0 );
                    many = choice.many();
                    for ( int i = 0; i < many; ++i )
                        offer[i] = static_cast<uint8_t>( choice.offer( i ) );
                    if ( const char * const w = choice.wrong() )
                        bad.insert( w );
                    if ( folder )
                        picture( ( std::string( folder ) + "/skills" + std::to_string( windows ) + ".ppm" ).c_str() );
                    bool done = false;
                    for ( int i = 0; i < 25 && !done; ++i, ++clicks ) {
                        int x = rand() % 640, y = rand() % 480;
                        if ( many && rand() % 3 == 0 ) {
                            const int on = rand() % many;
                            const h4::Box b = choice.at( on );
                            x = ( b.x0 + b.x1 ) / 2, y = ( b.y0 + b.y1 ) / 2;
                        }
                        choice.point( x, y );
                        wrong += tipped( store, choice );
                        switch ( rand() % 4 ) {
                        case 0:
                            choice.ask( x, y );
                            break;
                        case 1:
                            done = choice.key( static_cast<uint8_t>( "123<>\033"[rand() % 6] ) );
                            break;
                        default:
                            done = choice.click( x, y );
                        }
                        if ( const char * const w = choice.wrong() )
                            bad.insert( w );
                        memcpy( again, screen, sizeof screen );
                        choice.all();
                        if ( memcmp( again, screen, sizeof screen ) ) {
                            h4::Box d{ 640, 480, 0, 0 };
                            for ( int at = 0; at < 640 * 480; ++at )
                                if ( again[at] != screen[at] )
                                    d = { std::min<int>( d.x0, at % 640 ), std::min<int>( d.y0, at / 640 ), std::max<int>( d.x1, at % 640 + 1 ), std::max<int>( d.y1, at / 640 + 1 ) };
                            bad.insert( "the window is another when drawn anew: " + std::to_string( d.x0 ) + "," + std::to_string( d.y0 ) + "-" + std::to_string( d.x1 ) + "," + std::to_string( d.y1 ) );
                        }
                        if ( folder && i == 6 )
                            picture( ( std::string( folder ) + "/skills" + std::to_string( windows ) + "b.ppm" ).c_str() );
                    }
                    for ( int i = 0; i < 2 && !done; ++i ) /* the first may only close what was told */
                        done = choice.key( '\n' );
                    if ( !done )
                        bad.insert( "Enter does not decide" );
                    k = choice.chosen();
                    most = std::max( most, memoryPeak - resting );
                    choice.close();
                    if ( memoryNow != resting )
                        bad.insert( "the window keeps memory" );
                }
                else {
                    many = world.choices( who, offer );
                    k = many ? offer[rand() % many] : -1;
                }
                ++kinds[many];
                if ( many < 0 || many > sk::OFFERS )
                    bad.insert( "too many offers" );
                for ( int i = 0; i < many; ++i ) {
                    if ( !valid( offer[i] ) )
                        bad.insert( std::string( "offered but not ripe: " ) + sk::WORD[offer[i]] );
                    for ( int j = 0; j < i; ++j )
                        if ( offer[i] == offer[j] )
                            bad.insert( "offered twice" );
                }
                int may_ = 0;
                for ( int i = 0; i < sk::SKILLS; ++i )
                    may_ += valid( i );
                if ( many < std::min( may_, 2 ) )
                    bad.insert( "less is offered than there is" );
                none += !many;
                world.levelUp( who, k, rand() % 4 == 0 );
                static h4::Say told;
                while ( world.tidings( told ) ) { /* the spells that came with it */
                    ++tidings;
                    if ( !told.text[0] || letters( told.text ) || ( !told.icons && !told.lives ) )
                        bad.insert( std::string( "what is told: " ) + told.text );
                    else if ( told.lives )
                        classed( told );
                    else if ( folder && tidings == 1 ) {
                        h4::Notice notice;
                        h3::paletteBegin();
                        memset( screen, 0, sizeof screen );
                        told.x = 320, told.y = 240;
                        if ( !notice.open( pack, prose, told, 0, 0 ) )
                            return printf( "WRONG: %s\n", h4::lastError ), 1;
                        h4::Notice::count( pack, canvas );
                        h3::paletteEnd( true );
                        h4::pieces( notice.box(), screen, canvas, [&]( const h4::Canvas & c ) { memset( c.px, 0, c.w * c.h * sizeof *c.px ); notice.draw( c ); } );
                        picture( ( std::string( folder ) + "/told.ppm" ).c_str() );
                        notice.close();
                    }
                }
                int changed = 0;
                for ( int i = 0; i < sk::SKILLS; ++i )
                    changed += h.skill[i] != was[i] + ( i == k );
                if ( changed || d.level != level + 1 )
                    bad.insert( "it learned something else" );
                if ( sk::families( h.skill ) > sk::MOST )
                    bad.insert( "too many families" );
                if ( h.trade >= sk::CLASSES )
                    bad.insert( "no such class" );
            }
            ++trades[h.trade];
        }
        for ( const auto & [trade, n] : trades )
            printf( "%s %d, ", sk::CLASS[trade], n );
        printf( "\noffers:" );
        for ( const auto & [many, n] : kinds )
            printf( " %d: %d times;", many, n );
        for ( const std::string & s : bad )
            printf( "\nWRONG: %s", s.c_str() ), ++wrong;
        printf( "\n%d windows, %zu KB, opened in %.0f ms, drawn in %.1f ms, %d clicks, %d times spells\n%d wrong\n", windows, most >> 10, slowest, drawn, clicks, tidings, wrong );
        return wrong;
    }
    else if ( !strcmp( argv[3], "-files" ) ) { /* -files CLICKS SEED [FOLDER]: the menu that rolls out, and the windows of saved games, clicked at random */
        srand( number( 5, 1 ) );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        std::set<std::string> bad;
        for ( int k = 0; k < 2000; ++k ) { /* a name to the card and back, in both tables */
            const bool russian = k & 1;
            char name[40] = {}, file[82], back[40];
            const int n = 1 + rand() % 39;
            for ( int i = 0; i < n; ++i ) {
                const int c = rand() % 40;
                name[i] = static_cast<char>( russian ? ( c == 0 ? 0xA8 : c == 1 ? 0xB8 : c < 8 ? 'a' + c : 0xC0 + rand() % 64 ) : ( c < 20 ? 'a' + c : 0xA1 + rand() % 95 ) );
            }
            if ( !h4::fileName( name, russian, file, sizeof file ) || !h4::nameOfFile( file, strlen( file ), russian, back, sizeof back ) || strcmp( name, back ) )
                bad.insert( "a name on the card" );
        }
        if ( char file[82]; !h4::fileName( "\xD2\xE5\xEA a/b?", true, file, sizeof file ) || strcmp( file, "\xD0\xA2\xD0\xB5\xD0\xBA a_b_" ) )
            bad.insert( "a name for the card" );
        const auto keep = [&]( const std::string & name ) {
            if ( folder )
                picture( ( std::string( folder ) + "/" + name + ".ppm" ).c_str() );
        };
        const size_t before = memoryNow;
        {
            h3::paletteBegin();
            view.count();
            h4::Notice::count( pack, canvas );
            h4::Scroll::count( pack, canvas );
            panel.count( canvas );
            h3::paletteEnd( true );
            h4::Show show;
            show.open( view, m, screen, canvas );
            show.letters( &prose );
            framed( show );
            show.go( m.size * 16 - 320, m.size * 8 - 240, 0 );
            show.all();
            static h4::Scroll menu;
            const auto whole = [&]( const char * const what ) {
                memcpy( again, screen, sizeof screen );
                show.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    bad.insert( what );
            };
            memoryPeak = memoryNow;
            const size_t beside = memoryNow;
            if ( !menu.open( pack, world, 591, 17 ) )
                return printf( "menu: %s\n", h4::lastError ), 1;
            show.menu( &menu );
            const h4::Box b = menu.box();
            if ( b.x0 < 0 || b.y0 < 0 || b.x1 > 640 || b.y1 > 480 )
                bad.insert( "the menu is not on the screen" );
            show.screen( b );
            int steps = 0;
            h4::Box changed;
            for ( uint32_t ms = 1000; ms < 2000; ms += 7 )
                if ( menu.step( ms, changed ) ) {
                    show.screen( changed );
                    whole( "the menu rolls out: another picture" );
                    if ( ++steps == 2 )
                        keep( "menu2" );
                }
            int found = 0;
            for ( int i = 0; i < 300; ++i ) {
                const int x = b.x0 + rand() % ( b.x1 - b.x0 ), y = b.y0 + rand() % ( b.y1 - b.y0 );
                if ( menu.point( x, y, changed ) ) {
                    show.screen( changed );
                    if ( i % 5 == 0 )
                        whole( "the menu is pointed at: another picture" );
                }
                if ( menu.at( x, y ) >= 0 )
                    found |= 1 << menu.at( x, y );
            }
            if ( found != ( 1 << h4::Scroll::INFORMATION ) - 1 ) /* the market and digging are in the other menu */
                bad.insert( "a row of the menu is not found" );
            menu.point( ( b.x0 + b.x1 ) / 2, b.y0 + 115, changed );
            show.screen( changed );
            keep( "menu" );
            printf( "menu %d,%d-%d,%d: %d steps, %zu KB\n", b.x0, b.y0, b.x1, b.y1, steps, ( memoryPeak - beside ) >> 10 );
            menu.close();
            show.menu( nullptr );
        }
        view.rest(); /* as beside a book */
        panel.close();
        const size_t resting = memoryNow;
        static h4::Files files;
        static h4::SaveCard card[100];
        const char * const NAME[] = { "Autosave This Turn", "Autosave Last Turn", "Three Queens 12", "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "a", "Before the great battle with Red" };
        int taken = 0, clicks = 0;
        for ( const int many : { 0, 1, 5, 11, 12, 40, 100 } )
            for ( const bool saving : { false, true } ) {
                for ( int i = 0; i < many; ++i ) {
                    if ( i < 6 )
                        snprintf( card[i].name, sizeof card[i].name, "%s", NAME[i] );
                    else
                        snprintf( card[i].name, sizeof card[i].name, "%s %d", m.name[0] ? "A saved game" : "?", i );
                    card[i].when = 1000 - i;
                    card[i].day = i == 3 ? 28 * 24 : 1 + i * 13;
                }
                memoryPeak = memoryNow;
                h3::paletteBegin();
                t = now();
                if ( !files.open( pack, world, card, many, saving, m.name, screen, canvas ) )
                    return printf( "files: %s\n", h4::lastError ), 1;
                const double opened = now() - t;
                files.all();
                h4::Notice::count( pack, canvas );
                h3::paletteEnd( true );
                t = now();
                files.all();
                printf( "%s, %d games: opened in %.0f ms, %zu KB, drawn in %.1f ms, %.1f dB, proposed '%s'\n", saving ? "save" : "load", many, opened, ( memoryPeak - resting ) >> 10, now() - t, h3::palettePsnr(), files.name() );
                const std::string id = ( saving ? "save" : "load" ) + std::to_string( many );
                keep( id );
                uint32_t ms = 1000;
                for ( int n = 0; n < number( 4, 100 ); ++n, ++clicks ) {
                    int x = rand() % 640, y = rand() % 480;
                    if ( rand() % 4 == 0 )
                        x = 590 + rand() % 24, y = 66 + rand() % 318; /* the bar */
                    ms += rand() % 900;
                    h4::Files::Did is = h4::Files::STAYS;
                    files.point( x, y );
                    wrong += tipped( store, files );
                    switch ( rand() % 5 ) {
                    case 0:
                    case 1:
                        is = files.click( x, y, ms );
                        break;
                    case 2: {
                        static const uint8_t KEYS[] = { h4::Files::UP, h4::Files::DOWN, h4::Files::EARLIER, h4::Files::LATER, h4::Files::BACK, h4::Files::ENTER, h4::Files::ESC };
                        is = files.key( KEYS[rand() % 7] );
                        break;
                    }
                    case 3:
                        is = files.key( static_cast<uint8_t>( 32 + rand() % 224 ) );
                        break;
                    default:
                        rand() % 2 ? files.wheel( rand() % 5 - 2 ) : files.drag( x, y );
                    }
                    if ( is == h4::Files::TAKES ) {
                        ++taken;
                        files.all(); /* it would be closed now */
                        const char * const s = files.name();
                        bool fine = s[0] && s[0] != ' ' && strlen( s ) < h4::SaveCard::NAME;
                        for ( const char * q = s; *q; ++q )
                            fine = fine && h4::Files::allowed( *q );
                        if ( !fine )
                            bad.insert( std::string( "taken: '" ) + s + "'" );
                    }
                    if ( const char * const w = files.wrong() )
                        bad.insert( w );
                    memcpy( again, screen, sizeof screen );
                    files.all();
                    if ( memcmp( again, screen, sizeof screen ) )
                        bad.insert( id + ": the picture is another when drawn anew" );
                    if ( n == 40 || n == 80 )
                        keep( id + "-" + std::to_string( n ) );
                }
                files.close();
                if ( memoryNow != resting )
                    bad.insert( "it keeps memory" );
            }
        if ( memoryNow > before )
            bad.insert( "more memory than before" );
        for ( const std::string & s : bad )
            printf( "WRONG: %s\n", s.c_str() ), ++wrong;
        printf( "%d clicks, %d names taken\n%d wrong\n", clicks, taken, wrong );
        return wrong;
    }
    else if ( !strcmp( argv[3], "-events" ) ) { /* -events ROUNDS SEED [FOLDER]: all that the map's scripts say happens, and its quests are heard and answered */
        h4::Show show;
        show.open( view, m, screen, canvas );
        show.letters( &prose );
        framed( show );
        world.lift( true );
        const int seed = number( 5, 1 );
        srand( static_cast<unsigned>( seed ) );
        show.go( 0, 0, 0 );
        const char * const folder = argc > 6 ? argv[6] : nullptr;
        /* whom and what the scripts name */
        int unknown = 0;
        {
            std::vector<uint32_t> heroes, towns, events, marks;
            const auto add = []( std::vector<uint32_t> & to, const char * const s ) { to.push_back( h4::script::named( s, static_cast<uint32_t>( strlen( s ) ) ) ); };
            for ( uint32_t i = 0; i < m.heroes; ++i )
                add( heroes, m.hero[i].name );
            for ( int i = 0; i < world.towns(); ++i )
                add( towns, world.town( i ).name );
            for ( uint32_t i = 0; i < m.events; ++i )
                if ( m.event[i].kind == h4::Event::CALLED )
                    events.push_back( m.event[i].name );
            for ( uint32_t i = 0; i < m.places; ++i )
                if ( h4::KIND[m.place[i].kind].is == h4::IS_DELETER )
                    add( marks, m.text + m.place[i].text );
            namesWanted.clear();
            scriptsWalk( m );
            for ( const auto & [kind, name] : namesWanted ) {
                const auto & in = kind == 'h' ? heroes : kind == 't' ? towns : kind == 'e' ? events : marks;
                if ( std::find( in.begin(), in.end(), name ) == in.end() )
                    ++unknown, printf( "  nobody is called so: %c %08x\n", kind, name );
            }
        }
        int done = 0, asked = 0, reached = 0;
        const auto fine = [&]( const char * const what, const uint32_t i ) {
            for ( int p = 0; p < h4::PLAYERS; ++p )
                for ( const int32_t f : world.funds[p] )
                    if ( f < 0 )
                        printf( "WRONG: funds of %d after %s %u\n", p, what, i ), ++wrong;
            for ( int k = 0; k < world.armies(); ++k ) {
                const h4::Army & a = world.army( k );
                if ( a.there && a.empty() && a.boat == 255 )
                    printf( "WRONG: army %d is empty after %s %u\n", k, what, i ), ++wrong;
                for ( const h4::Stack & s : a.stack )
                    if ( a.there && s.what != h4::NONE && ( !s.many || ( s.what & h4::HERO ? ( s.what & ~h4::HERO ) >= static_cast<int>( m.heroes ) : s.what >= world.creatures() ) ) )
                        printf( "WRONG: a stack of army %d after %s %u\n", k, what, i ), ++wrong;
            }
            if ( world.tale.circles )
                printf( "WRONG: %s %u runs in a circle\n", what, i ), ++wrong, world.tale.circles = 0;
            world.ending = h4::World::GOES_ON;
        };
        const auto someone = [&] {
            world.choose( world.nextArmy( rand() % std::max( 1, world.armies() ) ) );
            return world.chosen >= 0;
        };
        for ( int round = 0; round < number( 4, 2 ); ++round ) {
            for ( uint32_t i = 0; i < m.events && world.plays( world.me ); ++i ) {
                if ( !someone() )
                    break;
                world.rouse( i );
                happen( show, folder );
                fine( "event", i );
                ++done;
            }
            for ( int again_ = 0; again_ < 2; ++again_ ) /* to hear it, and to come back */
                for ( uint32_t i = 0; i < m.places && world.plays( world.me ); ++i ) {
                    const h4::Thing & t = m.thing[m.place[i].thing];
                    const h4::Is is = h4::KIND[m.place[i].kind].is;
                    const h4::Head * const h = view.headOf( t );
                    if ( !h || !( is == h4::IS_HUT || is == h4::IS_QUEST_GATE || is == h4::IS_QUEST_GUARD || is == h4::IS_BOX || is == h4::IS_PRISON ) || !someone() )
                        continue;
                    bool found = false;
                    h4::Spot s{ 0, 0, t.level, false };
                    for ( int r = 0; r < h->rows && !found; ++r )
                        for ( int c = 0; c < h->columns && !found; ++c ) {
                            s.row = static_cast<int16_t>( t.row + r ), s.column = static_cast<int16_t>( t.column + c );
                            found = world.thingAt( s ) == &t;
                        }
                    if ( !found )
                        continue;
                    show.go( m.x( t.row, t.column ) - 320, m.y( t.row, t.column ) - 240, t.level );
                    world.entered = s;
                    hear( show, folder );
                    happen( show, folder );
                    fine( "place", i );
                    ++asked;
                }
            /* on foot to the marks that are near */
            for ( uint32_t i = 0; i < m.places && world.plays( world.me ); ++i )
                if ( const h4::Thing & t = m.thing[m.place[i].thing]; h4::KIND[m.place[i].kind].is == h4::IS_TRIGGER && someone() ) {
                    const h4::Spot to{ static_cast<int16_t>( t.row ), static_cast<int16_t>( t.column ), t.level, false };
                    if ( t.level != world.army( world.chosen ).at.level || !world.plan( to ) || !world.go( 0 ) )
                        continue;
                    uint32_t clock = 0;
                    const int who = world.chosen;
                    for ( int k = 0; k < 40 && world.walking(); ++k ) {
                        while ( world.walking() )
                            world.walk( clock += 5000 );
                        happen( show, folder );
                        if ( world.chosen == who )
                            world.resumes( clock );
                    }
                    reached += world.chosen == who && world.army( who ).at.is( to );
                    fine( "mark", i );
                }
            world.choose( -1 );
            world.endDay();
            for ( int k = 0; k < 60 && show.step( 0, 1000000 ); ++k )
                ;
            tell( show );
            memcpy( again, screen, sizeof screen );
            show.all();
            if ( memcmp( again, screen, sizeof screen ) )
                printf( "WRONG: the map after the events of round %d\n", round ), ++wrong;
        }
        printf( "%u events, %u quests: %d happened, %d visits, %d marks reached; %u in all, %u quests done, %d windows, %d battles, %d names unknown; memory at most %zu KB\n%d wrong\n", m.events, m.quests, done, asked, reached, world.tale.events,
                world.tale.quests, windows, fights, unknown, memoryPeak >> 10, wrong );
    }
    else if ( !strcmp( argv[3], "-yield" ) ) { /* -yield ROUNDS SEED: armies and towns are fought with, and one side retreats, surrenders, or its heroes come to prison */
        const int rounds = number( 4, 40 );
        srand( static_cast<unsigned>( number( 5, 1 ) ) );
        const size_t before = memoryNow;
        int fought_ = 0, towns_ = 0, brought = 0, let = 0;
        const auto thing = [&]( const uint32_t i ) -> h4::Thing & { return const_cast<h4::Thing &>( m.thing[i] ); };
        for ( int k = 0; k < rounds && world.ending == h4::World::GOES_ON; ++k ) {
            std::vector<int> all;
            for ( int i = 0; i < world.armies(); ++i )
                if ( const h4::Army & a = world.army( i ); a.there && !a.empty() && a.boat == 255 && world.ways().there( a.at ) )
                    all.push_back( i );
            if ( all.size() < 2 || !world.towns() )
                break;
            const int one = all[rand() % all.size()], other = all[rand() % all.size()], town = rand() % world.towns();
            int foe = 0;
            while ( foe < h4::PLAYERS && ( world.friends( foe, world.me ) || !world.plays( foe ) ) )
                ++foe;
            if ( one == other || foe == h4::PLAYERS )
                continue;
            for ( int i = 0; i < world.towns(); ++i ) /* both have somewhere to go */
                thing( world.town( i ).thing ).owner = static_cast<uint8_t>( i % 3 == 0 ? world.me : i % 3 == 1 ? foe : h4::NOBODY );
            h4::Army &a = const_cast<h4::Army &>( world.army( one ) ), &b = const_cast<h4::Army &>( world.army( other ) );
            a.owner = static_cast<uint8_t>( world.me );
            b.owner = static_cast<uint8_t>( rand() % 5 ? foe : h4::NOBODY );
            world.choose( one );
            gives = rand() % 3;
            const bool siege = rand() % 3 == 0;
            uint16_t cells[200];
            const auto held = [&]() {
                int n = 0;
                for ( int i = 0; i < world.towns(); ++i )
                    n += world.captives( i, cells, 200 );
                return n;
            };
            const int had = held();
            if ( siege ) {
                h4::Thing & t = thing( world.town( town ).thing );
                const h4::Head * const h = view.headOf( t );
                h4::Town & in = const_cast<h4::Town &>( world.town( town ) );
                t.owner = static_cast<uint8_t>( foe );
                if ( std::all_of( in.stack, in.stack + h4::STACKS, []( const h4::Stack & s ) { return s.what == h4::NONE; } ) )
                    in.stack[rand() % h4::STACKS] = { static_cast<uint16_t>( rand() % 60 ), static_cast<uint16_t>( 1 + rand() % 90 ) };
                bool found = false;
                h4::Spot s{ 0, 0, t.level, false };
                for ( int r = -1; h && r <= h->rows && !found; ++r )
                    for ( int c = -1; c <= h->columns && !found; ++c ) {
                        s.row = static_cast<int16_t>( t.row + r ), s.column = static_cast<int16_t>( t.column + c );
                        found = m.index( s.row, s.column ) >= 0 && world.thingAt( s ) == &t;
                    }
                if ( !found )
                    continue;
                world.entered = s;
                world.visit();
            }
            else {
                world.met = other;
                world.challenge();
            }
            if ( world.against() == h4::World::PEACE )
                continue;
            ++fought_, towns_ += siege;
            while ( world.heralds() )
                world.stir();
            if ( world.against() != h4::World::PEACE ) /* a script may have taken one of them away */
                fight( false );
            const int now_ = held();
            brought += std::max( 0, now_ - had ), let += std::max( 0, had - now_ );
            for ( int i = 0; i < world.towns(); ++i )
                for ( int j = 0, n = world.captives( i, cells, 200 ); j < n; ++j )
                    if ( const h4::Captive & c = world.captive( cells[j] ); world.playerOf( c.hero ) != h4::NOBODY || world.deeds( c.hero ).dead )
                        printf( "WRONG: hero %d is in a prison and elsewhere\n", c.hero ), ++wrong;
            for ( int i = 0; i < 60 && ( world.busy() || world.say->kind >= h4::Say::ASKS || world.against() != h4::World::PEACE ); ++i )
                if ( world.against() != h4::World::PEACE && !world.heralds() )
                    fight( true );
                else if ( world.busy() )
                    world.stir();
                else
                    world.answer( 0 );
            world.say->kind = h4::Say::NOTHING;
        }
        printf( "%d battles, %d for towns, %d fled, %d paid, %d brought to prison, %d let out; memory %lld\n%d wrong\n", fought_, towns_, fled, ransoms, brought, let, static_cast<long long>( memoryNow ) - static_cast<long long>( before ), wrong );
    }
    else if ( !strcmp( argv[3], "-save" ) ) { /* -save DAYS SEED: every other day the game is saved, played a day on, loaded again and played the same day: it is the same */
        h4::Show show;
        const auto shown = [&]() {
            show.open( view, m, screen, canvas );
            show.letters( &prose );
            framed( show );
        };
        shown();
        for ( int i = 0, in = 0; i < world.armies(); ++i ) { /* some sit in prisons */
            h4::Army & a = const_cast<h4::Army &>( world.army( i ) );
            int n = 0;
            for ( const h4::Stack & s : a.stack )
                n += s.what != h4::NONE;
            for ( h4::Stack & s : a.stack )
                if ( a.there && a.owner >= h4::PLAYERS && n > 1 && s.what != h4::NONE && s.what & h4::HERO && world.towns() ) {
                    h4::Stack one[h4::STACKS];
                    std::fill( one, one + h4::STACKS, h4::Stack{ h4::NONE, 0 } );
                    std::swap( one[0], s );
                    world.jails( one, rand() % h4::PLAYERS, world.me, in++ % world.towns(), a.at );
                    --n;
                }
        }
        static FILE * out;
        const std::string kept = std::string( file ) + ".h4s";
        uint32_t longest = 0;
        double wrote = 0, read = 0;
        const auto keep = [&]() {
            std::vector<uint8_t> all;
            out = fopen( kept.c_str(), "wb" );
            const double t0 = now();
            const uint32_t n = h4::gameSave( []( const uint32_t at, const void * p, const uint32_t many ) { return fseek( out, at, SEEK_SET ) == 0 && fwrite( p, 1, many, out ) == many; }, "a map.h4c", 7, m, world );
            fclose( out );
            wrote = std::max( wrote, now() - t0 );
            if ( !n )
                printf( "WRONG: not saved: %s (%d %d %d %d)\n", h4::lastError, world.walking(), world.turning(), world.acting(), world.against() ), ++wrong;
            longest = std::max( longest, n );
            if ( FILE * const f = fopen( kept.c_str(), "rb" ) ) {
                all.resize( n );
                if ( fread( all.data(), 1, n, f ) != n )
                    printf( "WRONG: the file is shorter\n" ), ++wrong;
                fclose( f );
            }
            return all;
        };
        const auto put = [&]( const std::vector<uint8_t> & all, const size_t n ) {
            if ( FILE * const f = fopen( kept.c_str(), "wb" ) )
                fwrite( all.data(), 1, n, f ), fclose( f );
        };
        const auto load = [&]() {
            const double t0 = now();
            if ( !h4::saveWhole( kept.c_str() ) )
                printf( "WRONG: not whole: %s\n", h4::lastError ), ++wrong;
            panel.close();
            view.close();
            world.close();
            m.close();
            if ( !m.open( argv[2] ) || !world.open( m, store, m.seed + 1, asked() ) || !h4::gameLoad( kept.c_str(), m, world ) || !view.open( pack, m ) || !world.dress( pack, view ) || !panel.open( pack, m, view, world ) || !view.wake( groundKb * 1024, ringKb * 1024 ) ) {
                printf( "WRONG: not loaded: %s\n", h4::lastError ), ++wrong;
                exit( 1 );
            }
            read = std::max( read, now() - t0 );
            shown();
        };
        uint32_t clock = 0;
        const auto plays = [&]( const int seed ) {
            srand( seed );
            clock = 1000;
            for ( int k = 0; k < 200 && world.busy(); ++k ) {
                world.stir();
                if ( world.against() != h4::World::PEACE && !world.busy() )
                    fight( rand() % 4 );
                else if ( world.say->kind >= h4::Say::ASKS )
                    world.answer( rand() % 2 );
            }
            world.say->kind = h4::Say::NOTHING;
            for ( int i = 0; i < world.armies() && i < 200; ++i ) {
                if ( !world.army( i ).there || world.army( i ).owner != world.me || world.army( i ).empty() )
                    continue;
                world.choose( i );
                for ( int n = 0; n < 12 && world.chosen == i && world.army( i ).there; ++n ) {
                    const h4::Spot at = world.army( i ).at;
                    const h4::Spot to{ static_cast<int16_t>( at.row + rand() % 17 - 8 ), static_cast<int16_t>( at.column + rand() % 17 - 8 ), at.level, false };
                    if ( m.index( to.row, to.column ) < 0 || !world.plan( to ) || !world.go( clock ) )
                        continue;
                    h4::World::Event e = h4::World::NOTHING;
                    while ( world.walking() )
                        e = world.walk( clock += 5000 );
                    if ( e == h4::World::MET )
                        world.challenge();
                    else if ( e == h4::World::ENTERED )
                        world.visit();
                    for ( int k = 0; k < 90; ++k ) {
                        if ( world.against() != h4::World::PEACE && world.heralds() )
                            world.stir();
                        else if ( world.against() != h4::World::PEACE )
                            fight( true );
                        else if ( world.busy() && world.say->kind < h4::Say::ASKS )
                            world.stir();
                        else if ( world.say->kind >= h4::Say::ASKS )
                            world.answer( rand() % ( 1 + std::max<int>( 1, world.say->kind == h4::Say::CHOOSES ? world.say->rows : 1 ) ) );
                        else
                            break;
                    }
                    world.say->kind = h4::Say::NOTHING;
                }
            }
            for ( int i = 0; i < world.towns(); ++i ) /* a caravan is on its way from there, and comes back */
                if ( world.where( world.town( i ) ).owner == world.me && rand() % 3 == 0 && world.moveRow( i, 0, 2 ) && world.loaded() )
                    world.send( world.town( i ).thing, i, 1 + rand() % 3 );
            world.choose( world.nextArmy( -1 ) );
            world.yield();
            for ( h4::World::Turn is; ( is = world.rival( clock += 40 ) ) != h4::World::DONE; )
                if ( is == h4::World::FIGHTS )
                    fight( false );
        };
        const auto looks = [&]( uint8_t * const to ) {
            const h4::Army & a = world.army( std::max( world.chosen, 0 ) );
            /* what stands still in the known parts forgets where it stopped once it is far away */
            show.go( m.x( a.at.row, a.at.column ) < m.size * 16 ? m.size * 32 : 0, m.y( a.at.row, a.at.column ) < m.size * 8 ? m.size * 16 : 0, a.at.level );
            show.go( m.x( a.at.row, a.at.column ) - 200, m.y( a.at.row, a.at.column ) - 200, a.at.level );
            for ( const uint32_t ms : { 5u, 20000000u } ) /* what moves by itself is in one phase then */
                for ( int i = 0; i < 400 && show.step( ms, 1000000 ); ++i )
                    ;
            tell( show );
            show.all();
            memcpy( to, screen, sizeof screen );
        };
        const auto same = [&]( const std::vector<uint8_t> & a, const std::vector<uint8_t> & b, const char * const what, const int day ) {
            size_t i = sizeof( h4::SaveHead );
            while ( i < a.size() && i < b.size() && a[i] == b[i] )
                ++i;
            if ( a.size() != b.size() || i < a.size() ) {
                std::string in; /* the last list that begins before it */
                for ( size_t k = std::min( i, a.size() - 12 ) + 1; k-- > sizeof( h4::SaveHead ) && in.empty(); )
                    for ( const char * const t : { "THNG", "PLCE", "BAND", "HERO", "MODL", "DEED", "STAT", "TOWN", "HIRE", "MRCH", "ARMY", "RAN ", "VALU", "RELC", "VIST", "GIFT", "BEEN", "SEEN", "KNOW", "CARA" } )
                        if ( !memcmp( &a[k], t, 4 ) )
                            in = std::string( t ) + " + " + std::to_string( i - k - 12 );
                printf( "WRONG: day %d, %s: %zu and %zu bytes, another one at %zu, in %s\n", day, what, a.size(), b.size(), i, in.c_str() ), ++wrong;
            }
        };
        const int days = number( 4, 12 ), seed = number( 5, 1 );
        static uint8_t first[sizeof screen], second[sizeof screen];
        int day = 1, loads = 0;
        size_t mine = 0;
        if ( const char * const old = getenv( "OLD" ) ) { /* a game an earlier version saved: it is read, and saved now it has the same in it */
            std::vector<uint8_t> was( 1 << 22 );
            FILE * const f = fopen( old, "rb" );
            was.resize( f ? fread( was.data(), 1, was.size(), f ) : 0 );
            if ( f )
                fclose( f );
            put( was, was.size() );
            load();
            const std::vector<uint8_t> is = keep();
            size_t i = sizeof( h4::SaveHead );
            while ( i < was.size() && i < is.size() && was[i] == is[i] )
                ++i;
            printf( "an old one of day %d: %zu bytes, %zu now, the same to %zu\n", world.day, was.size(), is.size(), i );
        }
        for ( ; day <= days && world.ending == h4::World::GOES_ON; ++day ) {
            plays( seed * 100 + day );
            if ( world.ending != h4::World::GOES_ON ) /* such a one is not saved */
                break;
            if ( day % 2 )
                continue;
            const std::vector<uint8_t> one = keep();
            looks( first );
            plays( seed * 1000 + day );
            if ( world.ending != h4::World::GOES_ON )
                break;
            const std::vector<uint8_t> on = keep();
            /* a damaged one is not taken */
            std::vector<uint8_t> bad = one;
            bad[sizeof( h4::SaveHead ) + static_cast<size_t>( rand() ) % ( bad.size() - sizeof( h4::SaveHead ) )] ^= 4;
            put( bad, bad.size() );
            if ( h4::saveWhole( kept.c_str() ) )
                printf( "WRONG: a damaged one is taken\n" ), ++wrong;
            put( one, one.size() - 1 );
            if ( h4::saveWhole( kept.c_str() ) )
                printf( "WRONG: a short one is taken\n" ), ++wrong;
            put( one, one.size() );
            load();
            ++loads;
            looks( second );
            if ( memcmp( first, second, sizeof first ) ) {
                size_t i = 0, many = 0;
                for ( size_t k = sizeof first; k--; )
                    if ( first[k] != second[k] )
                        i = k, ++many;
                printf( "WRONG: day %d looks another: %zu pixels, from %zu,%zu on\n", world.day, many, i % 640, i / 640 ), ++wrong;
                if ( argc > 6 ) {
                    picture( ( std::string( argv[6] ) + "/loaded.ppm" ).c_str() );
                    memcpy( screen, first, sizeof screen );
                    picture( ( std::string( argv[6] ) + "/saved.ppm" ).c_str() );
                }
            }
            same( one, keep(), "saved again", world.day );
            plays( seed * 1000 + day );
            same( on, keep(), "a day later", world.day );
            if ( !mine )
                mine = memoryNow;
        }
        printf( "%d days, %d loaded; %u KB at most, written in %.0f ms, loaded in %.0f; memory %zu KB, at most %zu\n%d wrong\n", day, loads, longest >> 10, wrote, read, memoryNow >> 10, memoryPeak >> 10, wrong );
        remove( kept.c_str() );
    }
    else if ( !strcmp( argv[3], "-persons" ) ) { /* -persons TURNS SEED: with PERSONS=63: they play by turns, walk about and fight, also each other; each sees what is his */
        h4::Show show;
        show.open( view, m, screen, canvas );
        show.letters( &prose );
        framed( show );
        const int turns = number( 4, 60 );
        srand( number( 5, 1 ) );
        const uint8_t all = world.setup.persons;
        if ( !all ) {
            printf( "one person only\n0 wrong\n" );
            return 0;
        }
        const uint32_t cells = m.cells() * m.levels;
        std::vector<std::vector<uint8_t>> knew( h4::PLAYERS );
        const auto sight = [&]() {
            std::vector<uint8_t> v( cells );
            for ( int l = 0; l < m.levels; ++l )
                for ( int r = 0; r < m.size; ++r )
                    for ( int c = 0; c < m.size; ++c )
                        if ( const int i = m.index( r, c ); i >= 0 )
                            v[m.cells() * l + i] = world.fog().at( r, c, l );
            return v;
        };
        const auto settle_ = [&]() { /* windows, scripts, battles */
            for ( int k = 0; k < 200; ++k ) {
                if ( world.against() != h4::World::PEACE && world.heralds() )
                    world.stir();
                else if ( world.against() != h4::World::PEACE )
                    fight( false );
                else if ( world.busy() && world.say->kind < h4::Say::ASKS )
                    world.stir();
                else if ( world.say->kind >= h4::Say::ASKS )
                    world.answer( rand() % 2 );
                else
                    break;
            }
            world.say->kind = h4::Say::NOTHING;
        };
        uint32_t clock = 1000;
        int taken = 0, between = 0, last = -1, told = 0, attacked = 0, lost = 0;
        for ( int turn = 0; turn <= turns && world.ending == h4::World::GOES_ON; ++turn ) {
            const int was = world.eye, day = world.day;
            world.yield( !turn );
            for ( h4::World::Turn is; ( is = world.rival( clock += 40 ) ) != h4::World::DONE; )
                if ( is == h4::World::FIGHTS ) {
                    h4::World::Host h[2];
                    h4::Spot at;
                    bool sea;
                    if ( !world.hosts( h, at, sea ) || h[1].player != world.eye )
                        printf( "WRONG: turn %d: %d is attacked, %d looks\n", turn, h[1].player, world.eye ), ++wrong;
                    ++attacked;
                    fight( false );
                }
            const int who = world.eye;
            if ( world.ending != h4::World::GOES_ON )
                break;
            if ( !( all >> who & 1 ) || world.me != who || !world.plays( who ) )
                printf( "WRONG: turn %d: %d has the turn, %d looks\n", turn, world.me, who ), ++wrong;
            int next = -1, days = 0; /* the next of them who still plays */
            for ( int k = 1; k <= h4::PLAYERS && next < 0; ++k )
                if ( const int p = ( ( turn ? was : -1 ) + k ) % h4::PLAYERS; all >> p & 1 && world.plays( p ) )
                    next = p, days = turn && p <= was;
            if ( next != who || world.day != day + days )
                printf( "WRONG: turn %d: after %d on day %d comes %d on day %d, not %d on day %d\n", turn, was, day, who, world.day, next, day + days ), ++wrong;
            if ( turn % 3 == 0 )
                past_( show, clock );
            std::vector<uint8_t> now_ = sight();
            if ( !knew[who].empty() ) {
                int more_ = 0, less = 0;
                for ( uint32_t i = 0; i < cells; ++i )
                    more_ += now_[i] == h4::Fog::KNOWN && !knew[who][i], less += now_[i] == h4::Fog::DARK && knew[who][i];
                if ( more_ || less )
                    printf( "WRONG: turn %d: %d knows %d cells he never saw, has forgotten %d\n", turn, who, more_, less ), ++wrong;
            }
            else
                for ( uint32_t i = 0; i < cells; ++i )
                    if ( now_[i] == h4::Fog::KNOWN ) {
                        printf( "WRONG: turn %d: %d begins with cells he does not see\n", turn, who ), ++wrong;
                        break;
                    }
            ++taken;
            last = who;
            if ( char text[600]; world.news( text, sizeof text ) ) {
                ++told;
                if ( strchr( text, '%' ) )
                    printf( "WRONG: words: %s\n", text ), ++wrong;
            }
            h4::Say say;
            while ( world.tidings( say ) )
                ++told;
            settle_();
            for ( int i = 0; i < world.armies() && i < 200 && world.ending == h4::World::GOES_ON; ++i ) {
                if ( !world.army( i ).there || world.army( i ).owner != who || world.army( i ).empty() )
                    continue;
                world.choose( i );
                h4::Spot enemy{ -1, -1, 0, false }; /* the nearest of another person's */
                int far = 1 << 30;
                for ( int k = 0; k < world.armies(); ++k )
                    if ( const h4::Army & b = world.army( k ); b.there && !b.empty() && b.owner != who && world.human( b.owner ) && !world.friends( b.owner, who ) && b.at.level == world.army( i ).at.level )
                        if ( const int d = std::abs( b.at.row - world.army( i ).at.row ) + std::abs( b.at.column - world.army( i ).at.column ); d < far )
                            far = d, enemy = b.at;
                for ( int n = 0; n < 8 && world.chosen == i && world.army( i ).there && world.ending == h4::World::GOES_ON; ++n ) {
                    const h4::Spot at = world.army( i ).at;
                    h4::Spot to{ static_cast<int16_t>( at.row + rand() % 17 - 8 ), static_cast<int16_t>( at.column + rand() % 17 - 8 ), at.level, false };
                    if ( enemy.row >= 0 && !n )
                        to = enemy;
                    if ( m.index( to.row, to.column ) < 0 || !world.plan( to ) || !world.go( clock ) )
                        continue;
                    h4::World::Event e = h4::World::NOTHING;
                    while ( world.walking() )
                        e = world.walk( clock += 5000 );
                    if ( e == h4::World::MET ) {
                        const bool person = world.met >= 0 && world.army( world.met ).owner != who && world.human( world.army( world.met ).owner );
                        between += world.challenge() && person;
                    }
                    else if ( e == h4::World::ENTERED )
                        world.visit();
                    settle_();
                }
            }
            if ( rand() % 97 == 0 ) /* what a map's script does: at once, in his turn */
                world.beaten( who );
            else if ( rand() % 3 == 0 && world.ending == h4::World::GOES_ON && !world.fell() ) { /* they live far from each other: some are brought together */
                std::vector<int> own_, other_;
                for ( int i = 0; i < world.armies(); ++i )
                    if ( const h4::Army & a = world.army( i ); a.there && !a.empty() && a.boat == 255 ) {
                        if ( a.owner == who )
                            own_.push_back( i );
                        else if ( world.human( a.owner ) && !world.friends( a.owner, who ) )
                            other_.push_back( i );
                    }
                if ( !own_.empty() && !other_.empty() ) {
                    world.choose( own_[rand() % own_.size()] );
                    world.met = other_[rand() % other_.size()];
                    if ( taken > 20 && own_.size() == 1 && rand() % 3 == 0 ) { /* his last army goes against a much stronger one */
                        for ( int i = 0; i < world.towns(); ++i )
                            if ( h4::Thing & t = const_cast<h4::Thing &>( world.where( world.town( i ) ) ); t.owner == who )
                                t.owner = world.army( world.met ).owner;
                        for ( uint32_t i = 0; i < m.places; ++i )
                            if ( h4::Thing & t = m.thing[m.place[i].thing]; t.owner == who )
                                t.owner = h4::NOBODY;
                        for ( int i = 0; i < world.armies(); ++i )
                            if ( h4::Army & a = const_cast<h4::Army &>( world.army( i ) ); a.there && a.owner == who )
                                for ( int k = i == world.chosen; k < h4::STACKS; ++k )
                                    a.stack[k] = { h4::NONE, 0 };
                        const_cast<h4::Army &>( world.army( world.chosen ) ).stack[0] = { 0, 1 };
                        const_cast<h4::Army &>( world.army( world.met ) ).stack[0] = { 1, 900 };
                    }
                    if ( world.challenge() )
                        ++between;
                    settle_();
                }
            }
            if ( world.fell() )
                ++lost;
            if ( world.eye != who && world.ending == h4::World::GOES_ON )
                printf( "WRONG: turn %d: %d looks in the turn of %d\n", turn, world.eye, who ), ++wrong;
            knew[who] = sight();
            if ( turn % 5 == 0 ) {
                const h4::Spot at = world.army( std::max( world.chosen, 0 ) ).at;
                show.go( m.x( at.row, at.column ) - 200, m.y( at.row, at.column ) - 200, at.level );
                for ( int i = 0; i < 40 && show.step( clock, 1000000 ); ++i )
                    ;
                tell( show );
                memcpy( again, screen, sizeof screen );
                show.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    printf( "WRONG: the map in turn %d\n", turn ), ++wrong;
            }
            h3::alive();
        }
        int out_ = 0;
        for ( int p = 0; p < h4::PLAYERS; ++p )
            out_ += ( all >> p & 1 ) && !world.plays( p );
        if ( world.ending == h4::World::WON && !( world.human( world.eye ) && world.plays( world.eye ) ) )
            printf( "WRONG: %d has won and is out\n", world.eye ), ++wrong;
        printf( "%d turns of persons 0x%x, day %d, last %d, ending %d; %d battles between them, %d by others, %d of them out, %d in their turn, %d times told; %d turns shown again, %d walks, %d steps, the longest %.1f ms; memory at most %zu KB\n%d wrong\n", taken, all, world.day, last, world.ending, between, attacked, out_, lost, told, pasts, pastMoves, pastSteps, pastWorst, memoryPeak >> 10, wrong );
    }
    else if ( !strcmp( argv[3], "-rivals" ) ) { /* -rivals DAYS SEED: the computer's players; an odd seed: one player is a person who only defends himself */
        h4::Show show;
        show.open( view, m, screen, canvas );
        show.letters( &prose );
        framed( show );
        const int days = number( 4, 28 ), seed = number( 5, 1 );
        srand( seed );
        if ( !( seed & 1 ) )
            world.eye = h4::NOBODY;
        show.go( 0, 0, 0 );
        const int eye = world.eye;
        static h4::Spot began[512]; /* the map maker put some on barred cells */
        for ( int i = 0; i < std::min( 511, world.armies() ); ++i )
            began[i] = world.army( i ).at;
        const auto inGate = [&]( const h4::Spot & s ) { /* it is open for one and shut for the others */
            for ( uint32_t i = 0; i < m.places; ++i )
                if ( const h4::Thing & t = m.thing[m.place[i].thing]; t.level == s.level && t.kind != h4::GONE )
                    if ( const h4::Head * const h = view.headOf( t ); h && ( h->rows == 1 || h->columns == 1 ) && s.row >= t.row && s.row < t.row + h->rows && s.column >= t.column && s.column < t.column + h->columns )
                        return true;
            return false;
        };
        int seen = 0, mineFights = 0, flown = 0, led = 0, lost = 0, leaders = 0;
        {
            std::set<int> taken; /* LED: every army of nobody that has room gets a hero */
            for ( int i = 0; i < world.armies(); ++i )
                for ( const h4::Stack & s : world.army( i ).stack )
                    if ( world.army( i ).there && s.what != h4::NONE && s.what & h4::HERO )
                        taken.insert( s.what );
            for ( int i = 0; i < world.towns(); ++i )
                for ( const h4::Stack & s : world.town( i ).stack )
                    taken.insert( s.what );
            for ( int i = 0; i < world.armies(); ++i ) {
                h4::Army & a = const_cast<h4::Army &>( world.army( i ) );
                if ( !a.there || a.owner < h4::PLAYERS || a.empty() )
                    continue;
                bool has = std::any_of( a.stack, a.stack + h4::STACKS, []( const h4::Stack & s ) { return s.what != h4::NONE && s.what & h4::HERO; } );
                if ( h4::Stack * const free = std::find_if( a.stack, a.stack + h4::STACKS, []( const h4::Stack & s ) { return s.what == h4::NONE; } ); !has && getenv( "LED" ) && free < a.stack + h4::STACKS )
                    for ( ; leaders < static_cast<int>( m.heroes ) && !has; ++leaders )
                        if ( taken.insert( h4::HERO | leaders ).second )
                            *free = { static_cast<uint16_t>( h4::HERO | leaders ), 1 }, has = true;
                led += has;
            }
        }
        double worst = 0, all = 0;
        uint32_t clock = 0, steps = 0;
        std::vector<uint8_t> whose( m.places );
        const auto owners = [&]( const int day_ ) { /* what is an ally's stays his */
            for ( uint32_t i = 0; i < m.places; ++i ) {
                const uint8_t is = m.thing[m.place[i].thing].owner, was = whose[i];
                lost += was < h4::PLAYERS && is >= h4::PLAYERS && world.plays( was ) && m.thing[m.place[i].thing].kind != h4::GONE && world.me >= h4::PLAYERS;
                if ( was != is && was < h4::PLAYERS && is < h4::PLAYERS && world.friends( was, is ) && world.plays( was ) )
                    printf( "WRONG: day %d: place %u of %d was taken by a friend, %d\n", day_, i, was, is ), ++wrong;
                whose[i] = is;
            }
        };
        const size_t mine = memoryNow;
        for ( uint32_t i = 0; i < m.places; ++i )
            whose[i] = m.thing[m.place[i].thing].owner;
        for ( int day = eye < h4::PLAYERS ? 0 : 1; day <= days && world.ending == h4::World::GOES_ON; ++day ) { /* 0: who comes before the person on the first day */
            const double from = now();
            double fighting = 0;
            world.yield( !day );
            int n = 0;
            for ( h4::World::Turn is; ( is = world.rival( clock += 40 ) ) != h4::World::DONE; ++n ) {
                owners( day );
                if ( n > 200000 ) {
                    printf( "WRONG: day %d never ends\n", day ), ++wrong;
                    break;
                }
                if ( is == h4::World::WALKS ) {
                    ++seen;
                    if ( seen % 16 == 0 ) {
                        const h4::Army & a = world.army( world.chosen );
                        show.go( m.x( a.at.row, a.at.column ) - 320, m.y( a.at.row, a.at.column ) - 240, a.at.level );
                        show.step( clock, 100000 );
                    }
                }
                if ( is == h4::World::FIGHTS ) {
                    const double t0 = now();
                    ++mineFights;
                    fight( false );
                    fighting += now() - t0;
                }
            }
            steps += static_cast<uint32_t>( n );
            const double took = now() - from - fighting;
            worst = std::max( worst, took ), all += took;
            if ( world.me != eye && eye < h4::PLAYERS )
                printf( "WRONG: it is the turn of %d\n", world.me ), ++wrong;
            if ( world.day != day + 1 && world.ending == h4::World::GOES_ON )
                printf( "WRONG: it is day %d and not %d\n", world.day, day + 1 ), ++wrong;
            if ( world.say->kind != h4::Say::NOTHING || world.against() != h4::World::PEACE || world.walking() )
                printf( "WRONG: something is left of the others' turns\n" ), ++wrong;
            for ( int p = 0; p < h4::PLAYERS; ++p )
                for ( const int32_t f : world.funds[p] )
                    if ( f < 0 )
                        printf( "WRONG: funds of %d\n", p ), ++wrong;
            for ( int i = 0; i < world.armies(); ++i ) {
                const h4::Army & a = world.army( i );
                if ( !a.there )
                    continue;
                if ( a.empty() && a.boat == 255 )
                    printf( "WRONG: army %d is empty\n", i ), ++wrong;
                if ( a.owner < h4::PLAYERS && !inGate( a.at ) && !a.at.is( began[i < 512 ? i : 511] ) && ( !world.ways().there( a.at ) || ( world.ways().sea( a.at ) != ( a.boat != 255 ) && !a.at.up ) ) )
                    printf( "WRONG: army %d stands nowhere, day %d: %d %d %d%s, of %d, boat %d, there %d, sea %d\n", i, day, a.at.row, a.at.column, a.at.level, a.at.up ? " up" : "", a.owner, a.boat, world.ways().there( a.at ), world.ways().sea( a.at ) ), ++wrong;

                if ( a.owner < h4::PLAYERS && !world.plays( a.owner ) )
                    printf( "WRONG: army %d is of one who is out\n", i ), ++wrong;
                for ( int k = 0; k < i; ++k )
                    if ( world.army( k ).there && world.army( k ).at.is( a.at ) && !a.at.is( began[std::min( i, 511 )] ) )
                        printf( "WRONG: armies %d and %d in one place, day %d\n", k, i, day ), ++wrong;
                for ( const h4::Stack & s : a.stack )
                    if ( s.what != h4::NONE && ( !s.many || ( !( s.what & h4::HERO ) && s.what >= world.creatures() ) ) )
                        printf( "WRONG: a stack of army %d\n", i ), ++wrong;
            }
            if ( eye < h4::PLAYERS && world.ending == h4::World::GOES_ON ) {
                if ( const int i = world.nextArmy( -1 ); i >= 0 )
                    show.go( m.x( world.army( i ).at.row, world.army( i ).at.column ) - 320, m.y( world.army( i ).at.row, world.army( i ).at.column ) - 240, world.army( i ).at.level );
                past_( show, clock );
            }
            for ( int i = 0; i < world.armies(); ++i ) {
                const h4::Army & a = world.army( i );
                const h4::March & w = world.march( i );
                if ( !a.there || a.owner < h4::PLAYERS || a.empty() || ( !w.homeRow && !w.homeColumn ) || w.patrol == h4::WANDERS )
                    continue;
                const int r = a.at.row - w.homeRow, c = a.at.column - w.homeColumn, far = w.patrol == h4::GUARDS ? world.setup.roams ? 100 : 0 : w.patrol + 8;
                if ( r * r + c * c > far * far )
                    printf( "WRONG: day %d: army %d is %d %d away from its place, it may go %d\n", day, i, r, c, w.patrol ), ++wrong;
            }
            {
                uint16_t cells[200];
                for ( int i = 0; i < world.towns(); ++i )
                    for ( int k = 0, n = world.captives( i, cells, 200 ); k < n; ++k )
                        if ( const h4::Captive & c = world.captive( cells[k] ); world.playerOf( c.hero ) != h4::NOBODY || world.deeds( c.hero ).dead )
                            printf( "WRONG: day %d: hero %d is in a prison and elsewhere\n", day, c.hero ), ++wrong;
            }
            for ( int i = 0; i < world.towns(); ++i )
                if ( const uint8_t p = world.where( world.town( i ) ).owner; p < h4::PLAYERS && !world.plays( p ) )
                    printf( "WRONG: town %d is of one who is out\n", i ), ++wrong;
            if ( char s[400]; world.news( s, sizeof s ) ) {
                printf( "  day %d: %s\n", world.day, s );
                if ( strchr( s, '%' ) )
                    printf( "WRONG: words\n" ), ++wrong;
            }
            if ( day % 4 == 0 ) {
                for ( int i = 0; i < 40 && show.step( clock, 1000000 ); ++i )
                    ;
                tell( show );
                memcpy( again, screen, sizeof screen );
                show.all();
                if ( memcmp( again, screen, sizeof screen ) )
                    printf( "WRONG: the map on day %d\n", day ), ++wrong;
            }
            h3::alive();
        }
        for ( int i = 0; i < world.armies(); ++i )
            flown += world.army( i ).there && world.army( i ).owner < h4::PLAYERS && world.army( i ).boat != 255;
        for ( int p = 0; p < h4::PLAYERS; ++p ) {
            if ( !( m.playing >> p & 1 ) )
                continue;
            int have = 0, armies = 0, places = 0;
            int64_t strong = 0;
            for ( int i = 0; i < world.towns(); ++i )
                if ( world.where( world.town( i ) ).owner == p )
                    ++have, strong += world.strength( world.town( i ).stack );
            for ( int i = 0; i < world.armies(); ++i )
                if ( const h4::Army & a = world.army( i ); a.there && a.owner == p && !a.empty() )
                    ++armies, strong += world.strength( a.stack );
            for ( uint32_t i = 0; i < m.places; ++i )
                places += m.thing[m.place[i].thing].owner == p;
            printf( "  %d%s: %d towns, %d armies, %lld strong, %d places, %d gold%s\n", p, p == eye ? " (the person)" : "", have, armies, static_cast<long long>( strong ), places, world.funds[p][0], world.plays( p ) ? "" : ", out" );
        }
        printf( "%s, day %d: %u battles, %d with the person, %u towns taken, %u visits, %u buildings, %u heroes, %d at sea, %d steps seen; %u prowled, %u attacks, %u places to take, %d taken, %d led by a hero, %u caravans, %u to prison, %u out of it; %d days shown again, %d walks, %d steps, the longest %.1f ms; a day %.0f ms, the worst %.0f, %u steps; memory %zu KB more, at most %zu KB\n%d wrong\n",
                world.ending == h4::World::WON ? "won" : world.ending == h4::World::LOST ? "lost" : "goes on", world.day, world.tale.battles, mineFights, world.tale.towns, world.tale.visits, world.tale.buildings, world.tale.heroes, flown, seen, world.tale.prowls, world.tale.hunts, world.tale.seizes, lost, led, world.tale.carts, world.tale.jailed, world.tale.freed, pasts, pastMoves, pastSteps, pastWorst,
                all / std::max( 1, world.day - 1 ), worst, steps, ( memoryNow - std::min( memoryNow, mine ) ) >> 10, memoryPeak >> 10, wrong );
    }
    else if ( !strcmp( argv[3], "-view" ) ) {
        const int level = number( 9, 0 );
        int x = number( 5, -1 ), y = number( 6, -1 );
        world.choose( world.nextArmy( -1 ) );
        const bool from = x == -2 && world.chosen >= 0;
        if ( from ) /* where the first army is */
            x = std::max( 0, m.x( world.army( world.chosen ).at.row, world.army( world.chosen ).at.column ) - 320 ), y = std::max( 0, m.y( world.army( world.chosen ).at.row, world.army( world.chosen ).at.column ) - 240 );
        if ( from ) { /* and the longest way there is from it to what is seen */
            const h4::Army & a = world.army( world.chosen );
            h4::Spot to{}, best = a.at;
            for ( int i = 0, far = 0; i < 160; ++i )
                if ( world.cellAt( x + 40 + i * 97 % 560, y + 40 + i * 41 % 400, a.at.level, to ) )
                    if ( const int is = std::abs( to.row - a.at.row ) + std::abs( to.column - a.at.column ); is > far && world.plan( to ) )
                        far = is, best = to;
            world.plan( best );
        }
        for ( uint32_t i = 0; x == -3 && i < m.things; ++i ) /* the first town the map left open */
            if ( m.thing[i].kind == h4::ANY_TOWN && m.thing[i].level == level )
                x = std::max( 0, m.x( m.thing[i].row, m.thing[i].column ) - 320 ), y = std::max( 0, m.y( m.thing[i].row, m.thing[i].column ) - 280 );
        if ( x < 0 )
            x = ( m.size * 32 - h4::SHOW_W ) / 2, y = ( m.size * 16 - h4::SHOW_H ) / 2;
        for ( int i = 0; getenv( "BUILT" ) && i < world.towns(); ++i ) { /* and what stands in the towns */
            const h4::Town & is = world.town( i );
            printf( "%s of %d, a town of %d, walls %d:", is.name, m.thing[is.thing].owner, is.type, m.thing[is.thing].boat );
            for ( int k = 0; k < h4::BUILDINGS; ++k )
                if ( is.built >> k & 1 )
                    printf( " %s,", h4::World::wordOf( is.type, k ) );
            for ( const h4::Stack & k : is.stack )
                if ( k.what != h4::NONE )
                    printf( " %d %s", k.many, k.what & h4::HERO ? world.hero( k.what & ~h4::HERO ).name : world.creature( k.what ).name );
            printf( "\n" );
        }
        h4::Show show;
        show.open( view, m, screen, canvas );
        if ( getenv( "LIFT" ) )
            world.lift( true );
        if ( !getenv( "BARE" ) )
            x += 100, framed( show ); /* the window is narrower */
        for ( int turn = 0; turn < 2; ++turn ) {
            view.loads = view.loadedBytes = view.tiles = 0;
            const uint32_t reads = view.ring().reads, bytes = view.ring().readBytes;
            t = now();
            turn ? show.all() : show.go( x, y, level );
            printf( "%s: %.1f ms, tiles %u, objects %u, grounds read %u, %u KB, layers read %u, %u KB, missing %u\n", turn ? "again" : "first", now() - t, view.tiles, view.seen(), view.loads, view.loadedBytes >> 10,
                    view.ring().reads - reads, ( view.ring().readBytes - bytes ) >> 10, view.missing );
        }
        t = now();
        tell( show );
        printf( "the panel: %.1f ms\n", now() - t );
        picture( argv[4] );
    }
    else if ( !strcmp( argv[3], "-walk" ) ) { /* -walk STEPS SEED: scrolled at random and moving by itself, against pictures drawn anew */
        h4::Show show;
        show.open( view, m, screen, canvas );
        srand( number( 5, 1 ) );
        h4::Font font;
        if ( !font.open( store, "font.prose_antique.14" ) )
            printf( "WRONG: %s\n", h4::lastError ), ++wrong;
        show.letters( &font );
        framed( show );
        world.lift( number( 5, 1 ) % 3 == 0 );
        int x = m.size * 16, y = m.size * 8, dx = 16, dy = 0, level = 0;
        uint32_t most = 0, all = 0, was = 0, mostReads = 0, wasReads = 0;
        const int steps = number( 4, 600 );
        for ( int i = 0; i < steps; ++i ) {
            if ( rand() % 24 == 0 )
                dx = rand() % 49 - 24, dy = rand() % 33 - 16;
            if ( rand() % 200 == 0 )
                level = rand() % m.levels, x = rand() % ( m.size * 32 ), y = rand() % ( m.size * 16 );
            if ( i % 30 == 7 )
                show.say( rand() % h4::Show::LINES, rand() % 3 ? "Day 1. Movement 1992" : "" );
            show.go( x + dx, y + dy, level );
            x = show.x();
            y = show.y();
            show.step( i * 60, 1000000 );
            tell( show );
            const uint32_t read = view.ring().readBytes + view.loadedBytes, reads = view.ring().reads + view.loads;
            if ( i > 3 ) {
                most = std::max( most, read - was );
                mostReads = std::max( mostReads, reads - wasReads );
                all += read - was;
            }
            was = read;
            wasReads = reads;
            if ( i % 20 == 19 ) {
                memcpy( again, screen, sizeof screen );
                show.all();
                was = view.ring().readBytes + view.loadedBytes;
                wasReads = view.ring().reads + view.loads;
                int n = 0, at = -1;
                for ( size_t k = 0; k < sizeof screen; ++k )
                    if ( screen[k] != again[k] )
                        ++n, at = at < 0 ? static_cast<int>( k ) : at;
                if ( n )
                    printf( "WRONG: step %d, %d pixels, the first at %d,%d\n", i, n, at % 640, at / 640 ), ++wrong;
            }
        }
        show.letters( nullptr );
        font.close();
        printf( "%d steps: read %.1f KB a step, %u KB and %u reads at most, missing %u, memory at most %zu KB\n%d wrong\n", steps, all / 1024.0 / steps, most >> 10, mostReads, view.missing, memoryPeak >> 10, wrong );
    }
    else if ( !strcmp( argv[3], "-army" ) ) { /* -army DAYS SEED [OUT] */
        h4::Show show;
        show.open( view, m, screen, canvas );
        srand( number( 5, 1 ) );
        framed( show );
        const auto whole = [&]( const char * const when ) { /* the picture on the screen is as one drawn anew */
            panel.point( rand() % 640, rand() % 480 );
            tell( show );
            for ( int i = 0; i < world.armies(); ++i ) { /* and nobody is told of who is hidden */
                const h4::Army & a = world.army( i );
                if ( a.there && a.owner != world.me && !a.empty() && world.fog().at( a.at.row, a.at.column, a.at.level ) != h4::Fog::SEEN && !world.boxOf( i ).empty() )
                    printf( "WRONG: %s, army %d is seen in the fog\n", when, i ), ++wrong;
                if ( a.there && a.owner == world.me && !a.empty() && world.fog().at( a.at.row, a.at.column, a.at.level ) != h4::Fog::SEEN ) /* an empty ship sees nothing */
                    printf( "WRONG: %s, army %d does not see itself\n", when, i ), ++wrong;
            }
            for ( ; show.step( 0, 1000000 ); )
                ;
            memcpy( again, screen, sizeof screen );
            show.all();
            int n = 0, at = -1;
            for ( size_t k = 0; k < sizeof screen; ++k )
                if ( screen[k] != again[k] )
                    ++n, at = at < 0 ? static_cast<int>( k ) : at;
            if ( n )
                printf( "WRONG: %s, %d pixels, the first at %d,%d\n", when, n, at % 640, at / 640 ), ++wrong;
        };
        int goes = 0, none = 0, met = 0, entered = 0, tired = 0, sailed = 0, landed = 0, cells = 0, moved = 0;
        double slowest = 0;
        uint32_t clock = 1000, looked = 0;
        for ( int day = 0; day < number( 4, 10 ); ++day ) {
            if ( day * 2 == number( 4, 10 ) ) {
                world.lift( true );
                show.all();
            }
            for ( int turn = 0; turn < 3; ++turn ) {
                int i = world.nextArmy( rand() % std::max( 1, world.armies() ) );
                if ( i < 0 )
                    break;
                world.choose( i );
                const h4::Army & a = world.army( i );
                show.go( m.x( a.at.row, a.at.column ) - 320, m.y( a.at.row, a.at.column ) - 240, a.at.level );
                for ( int tries = 0; tries < 12; ++tries ) {
                    h4::Spot to;
                    if ( !world.cellAt( show.x() + rand() % 640, show.y() + rand() % 480, a.at.level, to ) )
                        continue;
                    if ( day * 2 >= number( 4, 10 ) && tries < 6 ) /* to somebody else */
                        if ( const h4::Army & b = world.army( rand() % world.armies() ); b.there && b.owner != world.me && b.at.level == a.at.level )
                            to = b.at;
                    t = now();
                    const bool is = world.plan( to );
                    slowest = std::max( slowest, now() - t );
                    looked = std::max( looked, world.ways().looked );
                    if ( !is ) {
                        ++none;
                        continue;
                    }
                    if ( rand() % 4 == 0 )
                        whole( "arrows" );
                    const bool ship = a.boat != 255;
                    const int left = a.left;
                    if ( !world.go( clock ) )
                        break;
                    ++goes;
                    h4::World::Event e = h4::World::NOTHING;
                    for ( int frames = 0; world.walking(); ++frames ) {
                        e = world.walk( clock += 20 + rand() % 60 );
                        ++moved;
                        if ( const h4::Box b = world.boxOf( i ); world.walking() && !b.empty() ) { /* who walks is seen in each frame */
                            for ( int k = 0; k < view.actorsMost(); ++k )
                                if ( const h4::Actor & who = view.actor( k ); who.head && who.about == i ) {
                                    bool seen = false;
                                    for ( int r = 0; r < who.head->refs; ++r )
                                        seen |= who.head->ref()[r].what == h4::PICTURE && ( !who.head->ref()[r].frame || who.head->ref()[r].frame == who.frame + 1 );
                                    if ( !seen )
                                        printf( "WRONG: army %d walks unseen: frame %d of %d, to %d\n", i, who.frame, who.head->frames, a.facing ), ++wrong;
                                }
                        }
                        while ( show.step( 0, 1000000 ) )
                            ;
                        if ( frames % 16 == 5 )
                            whole( "a walk" );
                    }
                    cells += left - a.left;
                    met += e == h4::World::MET;
                    entered += e == h4::World::ENTERED;
                    if ( e == h4::World::MET && !world.challenge() && !world.friends( world.army( world.met ).owner, world.me ) && !world.army( world.met ).empty() ) /* a ship is */
                        printf( "WRONG: army %d cannot be fought\n", world.met ), ++wrong;
                    if ( e == h4::World::ENTERED )
                        hear( show, nullptr );
                    if ( world.against() != h4::World::PEACE ) {
                        happen( show, nullptr );
                        if ( world.chosen < 0 ) {
                            whole( "a lost battle" );
                            break;
                        }
                    }
                    else
                        happen( show, nullptr );
                    tired += e == h4::World::TIRED;
                    sailed += !ship && a.boat != 255;
                    landed += ship && a.boat == 255;
                    if ( !world.ways().there( a.at ) || world.ways().sea( a.at ) != ( a.boat != 255 ) || a.left < 0 )
                        printf( "WRONG: army %d stands at %d %d %d, ship %d, movement %d\n", i, a.at.row, a.at.column, a.at.up, a.boat, a.left ), ++wrong;
                    whole( "the end of a walk" );
                    break;
                }
            }
            world.choose( -1 );
            world.endDay();
        }
        panel.point( -1, -1 );
        tell( show );
        /* into a town and back: is there memory for both */
        show.go( show.x(), show.y(), show.level() );
        show.all();
        memcpy( again, screen, sizeof screen );
        view.rest();
        panel.close();
        {
            static h4::TownScreen town;
            const size_t before = memoryPeak;
            memoryPeak = memoryNow;
            printf( "kept beside a town %zu KB; ", memoryNow >> 10 );
            bool is = rand() % 4 && town.open( pack, number( 5, 1 ) % h4::TOWNS, 1, "Town", screen, canvas );
            if ( !is ) {
                world.lean();
                printf( "lean %zu KB; ", memoryNow >> 10 );
                is = town.open( pack, number( 5, 1 ) % h4::TOWNS, 1, "Town", screen, canvas );
            }
            if ( !is )
                printf( "WRONG: the town: %s\n", h4::lastError ), ++wrong;
            else
                town.all();
            printf( "with a town %zu KB at most; ", memoryPeak >> 10 );
            memoryPeak = std::max( before, memoryPeak );
            town.close();
        }
        world.dressed();
        if ( !panel.open( pack, m, view, world ) || !view.wake( groundKb * 1024, ringKb * 1024 ) )
            printf( "WRONG: back: %s\n", h4::lastError ), ++wrong;
        tell( show );
        show.all();
        if ( memcmp( again, screen, sizeof screen ) ) {
            const int k = static_cast<int>( std::mismatch( screen, screen + sizeof screen, again ).first - screen );
            printf( "WRONG: another picture after a town: from %d,%d on\n", k % 640, k / 640 ), ++wrong;
        }
        if ( world.chosen < 0 && world.nextArmy( -1 ) >= 0 ) { /* what is pointed at has a cell */
            world.choose( world.nextArmy( -1 ) );
            int aims = 0;
            for ( int i = 0; i < 200; ++i )
                if ( h4::Spot to{}; world.aim( show.x() + rand() % 640, show.y() + rand() % 480, show.level(), to ) )
                    aims += m.index( to.row, to.column ) >= 0;
            printf( "%d of 200 aimed\n", aims );
        }
        printf( "%d walks (%d frames, %d movement), no way %d; tired %d, met %d, entered %d, sailed %d, landed %d; %d battles, %d won, %d fled; way at most %.1f ms, %u cells; missing %u, %u; memory at most %zu KB\n%d wrong\n", goes, moved, cells, none, tired, met,
                entered, sailed, landed, fights, victories, fled, slowest, looked, view.missing, world.missing, memoryPeak >> 10, wrong );
        if ( argc > 6 )
            picture( argv[6] );
    }
    else { /* -all OUT DIVISOR LEVEL, in all colours; LIFT=1: without the fog */
        if ( getenv( "LIFT" ) )
            world.lift( true );
        const int by = std::max( 1, number( 5, 4 ) ), level = number( 6, 0 ), W = m.size * 32 / by, H = m.size * 16 / by;
        std::vector<int> sum( W * H * 3 );
        t = now();
        for ( int y = 0; y < m.size * 16; y += 64 )
            for ( int x = 0; x < m.size * 32; x += 160 ) {
                if ( x % 640 == 0 )
                    view.look( { x, y, x + 640, y + 64 }, level );
                view.draw( { canvas, x, y, 160, 64 } );
                for ( int j = 0; j < 64; ++j )
                    for ( int i = 0; i < 160; ++i ) {
                        const int a = ( x + i ) / by, b = ( y + j ) / by;
                        if ( a >= W || b >= H )
                            continue;
                        int c[3];
                        split( canvas[j * 160 + i], c );
                        for ( int k = 0; k < 3; ++k )
                            sum[( b * W + a ) * 3 + k] += c[k];
                    }
            }
        printf( "all: %.0f ms, layers read %u, missing %u, memory at most %zu KB\n", now() - t, view.ring().reads, view.missing, memoryPeak >> 10 );
        std::vector<uint8_t> rgb( W * H * 3 );
        for ( size_t i = 0; i < rgb.size(); ++i )
            rgb[i] = static_cast<uint8_t>( sum[i] / ( by * by ) );
        save( argv[4], rgb, W, H );
        wrong = view.missing != 0;
    }
    if ( const h4::SoundCount c = h4::soundCount(); c.asked )
        printf( "sounds: %u asked for, %u loaded, %u missing %s\n", c.asked, c.loads, c.missing, c.missing ? c.lack : "" );
    panel.close();
    world.close();
    view.close();
    m.close();
    pack.close();
    return wrong;
}
