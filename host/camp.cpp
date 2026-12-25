/*
 * pico-heroes3 - the campaigns on the PC. h3camp DATA-DIR OUT-DIR: the three screens, clicked about at random; what is kept is
 * the picture drawn anew. h3camp DATA-DIR OUT-DIR NUMBER [WAY]: a campaign from its beginning to its end, each scenario begun with
 * a bonus, played for a while, saved, loaded and won; the heroes who go on are what they may be. SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/heroes3/core/arts.h"
#include "../src/heroes3/core/film.h"
#include "../src/heroes3/core/journey.h"
#include "../src/heroes3/core/paint.h"
#include "../src/heroes3/core/save.h"
#include "../src/heroes3/core/sound.h"
#include "../src/heroes3/core/stall.h"
#include "fight.h"
#include "hold.h"
#include "platform.h"

using namespace h3;

namespace
{
    Archives a;
    uint8_t out[OUT_W * OUT_H], before[sizeof out], band[GAME_W * BAND_H];
    std::string where, data;
    int bad;
    uint32_t r = 1;
    int roll( const int m )
    {
        return int( ( r = r * 1664525 + 1013904223 ) >> 8 ) % m;
    }
    void check( const bool good, const char * what, const long x = 0, const long y = 0 )
    {
        if ( !good && ++bad < 40 )
            printf( "WRONG: %s (%ld, %ld) %s\n", what, x, y, lastError ? lastError : "" );
    }
    void show()
    {
        present( out, band, SCALED, 0, 0, nullptr, nullptr, 0 );
    }
    void save( const std::string & name )
    {
        show();
        FILE * f = fopen( ( where + "/" + name + ".ppm" ).c_str(), "wb" );
        fprintf( f, "P6\n%d %d\n255\n", OUT_W, OUT_H );
        for ( const uint8_t p : out )
            fwrite( palette[p], 1, 3, f );
        fclose( f );
    }
    void same( const char * what, const long n = 0 )
    {
        show();
        memcpy( before, out, sizeof out );
        touchAll();
        show();
        if ( memcmp( before, out, sizeof out ) ) {
            int x0 = OUT_W, x1 = 0, y0 = OUT_H, y1 = 0;
            for ( int i = 0; i < OUT_W * OUT_H; ++i )
                if ( before[i] != out[i] )
                    x0 = std::min( x0, i % OUT_W ), x1 = std::max( x1, i % OUT_W ), y0 = std::min( y0, i / OUT_W ), y1 = std::max( y1, i / OUT_W );
            printf( "  from %d,%d to %d,%d of 640x480\n", x0, y0, x1, y1 );
            check( false, what, n );
        }
    }
    std::vector<uint8_t> file;
    bool put( const void * p, const uint32_t n )
    {
        file.insert( file.end(), static_cast<const uint8_t *>( p ), static_cast<const uint8_t *>( p ) + n );
        return true;
    }

    /* ---- the screens ---- */
    int screens()
    {
        size_t first = 0; /* what stays after the first screen */
        const auto closed = [&]( const char * what ) {
            journeyClose();
            if ( !first )
                first = wordless();
            check( wordless() == first, what, static_cast<long>( memoryNow - first ) );
        };
        for ( int set = 0; set < CAMPAIGN_SETS; ++set )
            for ( const uint32_t won : { 0u, 0x55555u, ~0u } ) {
                memoryPeak = memoryNow;
                if ( !journeySet( a, set, won ) ) {
                    check( false, "no set", set );
                    continue;
                }
                printf( "set %d: %zu KB at most, palette %.1f dB\n", set, memoryPeak / 1024, palettePsnr() );
                journeyMove( 1 );
                check( journeyChosen() == campaignFirst( set ), "the first one", journeyChosen() );
                save( "set" + std::to_string( set ) + ( won ? won == ~0u ? "all" : "some" : "" ) );
                for ( int i = 0; i < 250; ++i ) {
                    if ( roll( 6 ) )
                        journeyMouse( roll( 800 ), roll( 600 ), roll( 2 ), roll( 2 ), 0 );
                    else
                        journeyMove( roll( 2 ) ? 1 : -1 );
                    if ( i % 3 == 0 )
                        same( "a set", i );
                    const int n = journeyChosen();
                    check( n < 0 || ( campaignPlace( n ).set == set && campaignThere( a, n ) ), "one of the set", n );
                    if ( journeyNext() == JOURNEY_GOES )
                        check( n >= 0, "it goes to one", n );
                }
                journeyMouse( 0, 0, false, false, 0 );
                journeyNext();
                journeyMouse( 700, 530, true, true, 0 );
                journeyMouse( 700, 530, false, false, 0 );
                check( journeyNext() == JOURNEY_BACK, "back" );
                closed( "memory of a set" );
            }
        static Campaign c;
        int regions = 0, gifts = 0;
        for ( int n = 0; n < CAMPAIGNS; ++n ) {
            if ( !c.load( a, n ) ) {
                check( false, "a campaign", n );
                continue;
            }
            char name[64];
            campaignTitle( a, n, name, sizeof name );
            check( !strcmp( name, c.name ) && name[0], name, n );
            Crusade now = {};
            now.difficulty = 1;
            for ( int step = 0; !c.over( now ); ++step ) {
                memoryPeak = memoryNow;
                first = wordless();
                if ( !journeyStage( a, c, now ) ) {
                    check( false, "no screen of a campaign", n, step );
                    break;
                }
                if ( !step )
                    printf( "%s: %zu KB at most, palette %.1f dB\n", campaignPlace( n ).file, memoryPeak / 1024, palettePsnr() );
                save( "c" + std::to_string( n ) + "-" + std::to_string( step ) );
                const auto right = [&] {
                    const int s = journeyChosen(), g = journeyTaken();
                    check( c.open( now, s ), "an open one", s );
                    check( s >= 0 && ( c.stage[s].gifts ? g >= 0 && g < c.stage[s].gifts : g < 0 ), "a bonus", s, g );
                    check( s >= 0 && ( c.levels || journeyLevel() == c.stage[s].level ), "the difficulty", journeyLevel() );
                };
                right();
                int seen = 0;
                for ( int i = 0; i < 90; ++i ) {
                    switch ( roll( 8 ) ) {
                    case 0: journeyMove( roll( 2 ) ? 1 : -1 ); break;
                    case 1: journeyGift( roll( 2 ) ? 1 : -1 ); break;
                    case 2: journeyHarder( roll( 2 ) ? 1 : -1 ); break;
                    case 3: journeyMouse( 740 + roll( 40 ), 80 + roll( 320 ), true, true, 0 ); break;
                    default: journeyMouse( roll( 800 ), roll( 600 ), roll( 2 ), roll( 2 ), roll( 3 ) - 1 );
                    }
                    journeyStep( 100 );
                    right();
                    journeyNext();
                    seen |= 1 << std::max( journeyChosen(), 0 );
                    if ( i % 3 == 0 )
                        same( "a campaign's screen", n );
                }
                regions += __builtin_popcount( static_cast<unsigned>( seen ) );
                journeyMouse( 0, 0, false, false, 0 );
                journeyNext();
                int texts = 0;
                for ( int g = 0; g < 3; ++g ) {
                    static Tip t;
                    t = {};
                    if ( journeyTip( 480 + 68 * g, 470, t, a ) )
                        ++texts, check( t.text[0] && !strstr( t.text, "%s" ) && !strstr( t.text, "%d" ), t.text, n, g );
                }
                check( texts == ( c.stage[journeyChosen()].gifts ), "a text for each bonus", texts );
                gifts += texts;
                bad += hold( a, out, "campaign", 25, [&]( const int x, const int y, Tip & t ) { return journeyTip( x, y, t, a ); }, show, save );
                journeyMouse( 700, 550, true, true, 0 );
                journeyMouse( 700, 550, false, false, 0 );
                check( journeyNext() == JOURNEY_BACK, "back", now.wins );
                journeyMouse( 500, 550, true, true, 0 );
                journeyMouse( 500, 550, false, false, 0 );
                check( journeyNext() == JOURNEY_GOES, "begin" );
                now.now = static_cast<uint8_t>( journeyChosen() );
                now.won[now.wins++] = now.now;
                closed( "memory of a campaign" );
            }
            c.drop();
        }
        first = 0;
        for ( const char * const name : { "ENDGAME.SMK", "H3X1intr.smk" } ) {
            const bool there = journeyFilm( a, data.c_str(), name, "introrim.pcx" );
            check( there, name );
            int steps = 0;
            for ( ; there && steps < 1700 && journeyNext() == JOURNEY_STAY; ++steps ) {
                journeyStep( 100 );
                if ( steps % 200 == 100 )
                    same( name, steps );
                if ( steps == 300 )
                    save( name );
            }
            check( steps > 800 && steps < 1700, "its length", steps );
            closed( "memory of a film" );
        }
        check( !journeyFilm( a, data.c_str(), "nothing.smk", "introrim.pcx" ), "no film" );
        printf( "%d scenarios chosen, %d bonuses told\n", regions, gifts );
        return bad;
    }

    /* what is told in one campaign, some of it */
    void tells( const Campaign & c, const int n )
    {
        size_t first = 0;
        for ( int i = 0; i < c.stages; ++i )
            for ( const Telling * const t : { &c.stage[i].before, &c.stage[i].then } ) {
                if ( !t->text && !t->film )
                    continue;
                const uint32_t speaks = t->voice[0] ? soundSpeak( t->voice ) : 0;
                check( speaks || !t->voice[0] || !strcmp( t->voice, "E2AE" ), t->voice, n, i );
                check( journeyMusic( t->music )[0], "music", t->music );
                memoryPeak = memoryNow;
                if ( !journeyTell( a, data.c_str(), c, *t, speaks ) ) {
                    check( false, "it is not told", n, i );
                    continue;
                }
                const std::string name = "film" + std::to_string( n ) + "-" + std::to_string( i ) + ( t == &c.stage[i].then ? "e" : "" );
                int steps = 0;
                for ( ; steps < 6000 && journeyNext() == JOURNEY_STAY; ++steps ) {
                    if ( steps == 150 )
                        save( name );
                    journeyStep( 100 );
                    if ( steps < 200 && steps % 40 == 0 )
                        same( "a film", i );
                    else if ( steps < 200 )
                        show();
                }
                check( steps * 100 >= static_cast<int>( speaks ) && steps < 6000, "it ends after the voice", steps, static_cast<long>( speaks ) );
                printf( "%s: voice %u ms, %d ms; %zu KB, palette %.1f dB\n", name.c_str(), speaks, steps * 100, memoryPeak / 1024, palettePsnr() );
                journeyClose();
                soundSilent();
                if ( !first )
                    first = wordless();
                check( wordless() == first, "memory of a film", static_cast<long>( memoryNow - first ) );
            }
    }

    /* ---- the game ---- */
    std::vector<uint8_t> keep( const MapHead & head )
    {
        file.clear();
        check( worldSave( head, 1, put ), "it is saved" );
        return file;
    }
    void play( const int steps )
    {
        static Ask q;
        for ( int i = 0; i < steps || !worldCalm() || worldTurning(); ++i ) {
            if ( i > steps + 40000 )
                return check( false, "it never gets calm" );
            const World & w = world();
            if ( worldTurning() ) {
                fightWaiting();
                worldStep( 1000 );
                continue;
            }
            if ( !fightWaiting() && !worldAsks( a.pictures, q ) ) {
                if ( const Rise * const n = worldRise() )
                    worldRose( n->choices ? roll( n->choices ) : -1 );
                worldEntered();
                static Stall stall;
                worldStall( stall );
                worldMet();
            }
            else
                worldAnswer( q.options ? roll( q.options ) : 0 ), q.options = 0;
            if ( i < steps && !w.hero().walking && worldCalm() ) {
                const int what = roll( 30 );
                if ( what < 1 || ( w.heroes && w.hero().points < 200 && what < 5 ) )
                    worldEndTurn();
                else if ( what == 1 && worldTowns() )
                    worldBuild( roll( worldTowns() ), roll( BUILDINGS ) );
                else if ( w.now < MOST_HEROES ) {
                    if ( w.heroes > 1 && !roll( 4 ) )
                        worldSelect( roll( w.heroes ) );
                    worldClick( w.hero().x + roll( 19 ) - 9, w.hero().y + roll( 19 ) - 9, w.hero().z );
                    worldGo();
                }
            }
            worldStep( 70 );
        }
    }
    const Hero * mine( const int id )
    {
        for ( int i = 0; i < world().heroes; ++i )
            if ( world().list[i].id == id )
                return &world().list[i];
        return nullptr;
    }

    bool has( const Hero & h, const int art )
    {
        for ( int i = 0; i < PACK_PLACE + h.packed; ++i )
            if ( ( i < WORN || i >= PACK_PLACE ) && artNumber( artAt( h, i ) ) == art )
                return true;
        return false;
    }

    bool written( const Campaign & c, const int which, const std::string & map )
    {
        file.clear();
        FILE * const f = c.write( a, which, put ) ? fopen( map.c_str(), "wb" ) : nullptr;
        return f && fwrite( file.data(), 1, file.size(), f ) == file.size() && !fclose( f );
    }

    struct Past
    {
        Hero h;
        int stage;
    };

    void campaign( const int n, const int way )
    {
        static Campaign c;
        if ( !c.load( a, n ) )
            return check( false, "a campaign", n );
        if ( !way )
            tells( c, n );
        r = static_cast<uint32_t>( 77 + n * 31 + way * 1009 );
        worldCrusadeClear();
        Crusade & now = worldCrusade();
        now.difficulty = 1;
        snprintf( now.player, sizeof now.player, "Person" );
        std::vector<Past> past;
        const std::string map = where + "/map" + std::to_string( n ) + "-" + std::to_string( way ) + ".h3m";
        const auto load = [&]( const std::vector<uint8_t> * from ) {
            cacheSize( 0 );
            Setup s;
            int player = now.march.player;
            if ( !campaignSetup( now, map.c_str(), s ) )
                return false;
            if ( from && ( !saveCrusade( from->data(), static_cast<uint32_t>( from->size() ) ) || !saveSetup( from->data(), static_cast<uint32_t>( from->size() ), s, player ) ) )
                return false;
            worldSetup( &s, player );
            worldDifficulty( now.difficulty );
            worldRivals( true );
            worldMarch( true );
            sceneSaved( from ? from->data() : nullptr, from ? static_cast<uint32_t>( from->size() ) : 0 );
            const bool ok = screenLoad( a, ADVENTURE, map.c_str(), true );
            sceneSaved( nullptr, 0 );
            if ( ok )
                cacheGive( 2048 * 1024 );
            return ok;
        };
        while ( !c.over( now ) ) {
            int which = 0;
            do
                which = roll( c.stages );
            while ( !c.open( now, which ) );
            const Stage & s = c.stage[which];
            const int gift = s.gifts ? ( way + which ) % s.gifts : -1;
            c.march( now, which, gift );
            const March is = now.march;
            lastError = nullptr;
            if ( !written( c, which, map ) || !load( nullptr ) || !worldPlays() ) {
                check( false, "a scenario does not begin", n, which );
                return;
            }
            const World & w = world();
            check( worldMarches(), "it is a campaign's" );
            check( w.player == is.player, "the person's colour", w.player, is.player );
            check( w.heroes > 0, "a hero", which );
            check( worldEnding() == GOES_ON && !worldJudge(), "it is not over at once", worldEnding() );
            printf( "%s %d (%s), bonus %d of kind %d: %d heroes:", campaignPlace( n ).file, which, s.head.name, gift, gift < 0 ? -1 : is.gift.is, w.heroes );
            int came = 0, wanted = 0, usual = 0;
            for ( int i = 0; i < w.heroes; ++i ) {
                const Hero & h = w.list[i];
                printf( " %s %d", h.name, h.level );
                const Past * p = nullptr;
                for ( const Past & o : past )
                    if ( o.h.id == h.id && !strcmp( o.h.name, h.name ) && ( s.awaits[h.id / 8] >> h.id % 8 & 1 || o.stage == is.from ) )
                        p = &o; /* the last time */
                for ( int k = 0; k < i; ++k )
                    check( w.list[k].id != h.id, "nobody twice", h.id );
                for ( const Force & f : h.army )
                    check( ( f.who == NOBODY ) == !f.many, "an army", f.who, f.many );
                if ( p && !( s.awaits[h.id / 8] >> h.id % 8 & 1 ) && is.keeps & KEEPS_EXPERIENCE && ( h.level != p->h.level || h.experience != p->h.experience ) )
                    p = nullptr; /* he found no place, and the map has one of this name */
                if ( !p )
                    continue;
                ++came;
                const Hero & o = p->h;
                const auto kept = [&]( const int bit, const bool good, const char * what ) { check( !( is.keeps & bit ) || good, what, h.id, which ); };
                printf( "<%d", o.level );
                kept( KEEPS_EXPERIENCE, h.level == o.level && h.experience == o.experience, "his level" );
                check( is.keeps & KEEPS_EXPERIENCE || h.level == 1, "he begins anew", h.level );
                kept( KEEPS_SPELLS, h.book || !o.book, "his book" );
                for ( int k = 0; k < 4; ++k )
                    kept( KEEPS_PRIMARY, h.skill[k] >= o.skill[k], "his skills" );
                kept( KEEPS_ABILITIES, !memcmp( h.able, o.able, sizeof h.able ) || is.gift.is == GIFT_ABILITY, "his abilities" );
                for ( int k = 0; k < WORN + h.packed; ++k )
                    if ( const int art = artNumber( artAt( h, k < WORN ? k : PACK_PLACE + k - WORN ) ); art && !( is.keeps & KEEPS_ARTS ) && !( is.gift.is == GIFT_ART && is.gift.who == art ) && !( is.gift.is == GIFT_SCROLL && art == 1 ) )
                        check( art < 144 && ( is.arts[art / 8] >> art % 8 & 1 || ( art == 129 && is.odd & YOG_ARMED ) ), "an artifact that may not go", art, which );
            }
            printf( " | keeps %02x from %d\n", is.keeps, is.from );
            for ( int id = 0; id < 156; ++id )
                if ( s.awaits[id / 8] >> id % 8 & 1 )
                    for ( const Past & o : past )
                        if ( o.h.id == id ) {
                            ++wanted;
                            usual += mine( id ) != nullptr;
                            break;
                        }
            printf( "  %d of those before came; %d awaited, %d with the person\n", came, wanted, usual );
            /* the bonus */
            const Hero * h = is.gift.hero < 156 ? mine( is.gift.hero ) : nullptr;
            if ( is.gift.hero == GIFT_STRONGEST )
                for ( int i = 0; i < w.heroes; ++i )
                    h = !h || w.list[i].level > h->level ? &w.list[i] : h;
            switch ( is.gift.is ) {
            case GIFT_SPELL:
            case GIFT_CREATURE:
            case GIFT_ART:
            case GIFT_SCROLL:
            case GIFT_PRIMARY:
            case GIFT_ABILITY:
                check( h, "whom the bonus is for", is.gift.hero, which );
                if ( h && is.gift.is == GIFT_SPELL && is.gift.hero < 156 )
                    check( h->book && h->spells[is.gift.what / 8] >> is.gift.what % 8 & 1, "the spell", is.gift.what );
                if ( h && is.gift.is == GIFT_ART && is.gift.hero < 156 )
                    check( has( *h, is.gift.who ), "the artifact", is.gift.who );
                break;
            case GIFT_HERO:
                check( is.gift.hero > 155 || mine( is.gift.hero ), "the chosen hero", is.gift.hero );
                break;
            default:
                break;
            }
            if ( way == 0 )
                viewHero(), save( "game" + std::to_string( n ) + "-" + std::to_string( which ) );

            /* played, saved and loaded */
            play( 250 );
            static Ask q;
            for ( int i = 0; i < 20 && worldEnding() == GOES_ON && ( worldJudge() || !worldCalm() ); ++i )
                while ( worldAsks( a.pictures, q ) )
                    worldAnswer( 0 );
            if ( worldCalm() ) {
                const std::vector<uint8_t> first = keep( s.head );
                const Crusade had = now;
                worldCrusadeClear();
                check( load( &first ), "it is loaded", n, which );
                check( !memcmp( &had, &now, sizeof had ), "how far he has come", n, which );
                check( worldMarches() && keep( s.head ) == first, "saved again it is the same", n, which );
                std::vector<uint8_t> x = first;
                x[static_cast<size_t>( roll( static_cast<int>( x.size() ) ) )] ^= 4;
                check( !worldLoad( x.data(), static_cast<uint32_t>( x.size() ) ), "a spoiled one" );
                lastError = nullptr;
            }
            /* he has learnt and found much */
            for ( int i = 0; i < w.heroes; ++i ) {
                Hero & o = const_cast<Hero &>( w.list[i] );
                const int most = h3::map().levelMost ? h3::map().levelMost : 40;
                if ( o.level < most ) {
                    o.level = static_cast<uint8_t>( o.level + roll( most - o.level + 1 ) );
                    o.experience = static_cast<uint32_t>( worldExperience( o.level ) );
                }
                for ( int k = 0; k < 6; ++k )
                    artGive( o, static_cast<uint16_t>( 7 + roll( 120 ) ) );
                o.skill[roll( 4 )] = static_cast<uint8_t>( 5 + roll( 9 ) );
            }
            now.of[which] = { static_cast<uint16_t>( w.day + 1 ), static_cast<uint16_t>( worldResult().points ) };
            now.won[now.wins++] = static_cast<uint8_t>( which );
            uint8_t awaits[20];
            c.awaited( now, awaits );
            std::vector<Hero> list( w.list, w.list + w.heroes );
            worldVeterans( which, awaits );
            for ( const Hero & o : list )
                past.push_back( { o, which } );
            check( worldVeteransOf( which ) + worldVeteransOf( NO_STAGE ) >= static_cast<int>( list.size() ), "all of them are kept", worldVeteransOf( which ), static_cast<long>( list.size() ) );
            screenDrop();
            /* the progress as a file */
            file.clear();
            check( crusadeWrite( put ), "the progress is written" );
            const std::vector<uint8_t> first = file;
            const Crusade had = now;
            const int many = worldVeteransOf( which );
            worldCrusadeClear();
            std::vector<uint8_t> x = first;
            x[static_cast<size_t>( roll( static_cast<int>( x.size() ) ) )] ^= 16;
            check( !crusadeRead( x.data(), static_cast<uint32_t>( x.size() ) ), "a spoiled file" );
            check( crusadeRead( first.data(), static_cast<uint32_t>( first.size() ) ) && !memcmp( &had, &now, sizeof had ) && worldVeteransOf( which ) == many, "and read" );
            file.clear();
            crusadeWrite( put );
            check( file == first, "and written again the same" );
        }
        c.drop();
        remove( map.c_str() );
    }
}

int main( int argc, char ** argv )
{
    if ( argc < 3 )
        return printf( "h3camp DATA-DIR OUT-DIR [NUMBER [WAY]]\n" ), 1;
    data = argv[1];
    where = argv[2];
    memoryLimit = 8 * 1024 * 1024 - 64 * 1024;
    const std::string swap = where + "/swap" + ( argc > 3 ? std::string( argv[3] ) + ( argc > 4 ? argv[4] : "" ) : "" ) + ".bin";
    if ( !a.open( argv[1] ) || !swapOpen( swap.c_str(), a.sprites ) || !textLoad( a.pictures ) || !paint::skinLoad( &a.pictures, "", &a.sprites ) )
        return printf( "%s\n", lastError ), 1;
    campaignsOpen( argv[1] );
    if ( argc > 3 ) {
        soundOpen( argv[1], argv[1] );
        campaign( atoi( argv[3] ), argc > 4 ? atoi( argv[4] ) : 0 );
    }
    else
        screens();
    remove( swap.c_str() );
    printf( "%d wrong\n", bad );
    return bad != 0;
}
