/*
 * pico-heroes - Heroes IV on the board, as far as it is: a map with its armies, the ways and days of one player, battles and the six towns.
 *
 * From the card: /heroes4/data/ *.h4r and /heroes4/maps/ *.h4c of the original game. The unpacked pictures go to
 * /pico-heroes/heroes4.bin.
 *   the mouse at the sides, the arrows or a pad: scroll
 *   a click on one's own army chooses it; then a click shows the way, a second one there sends it
 *   what it comes to is taken or visited: a window of the game's tells about it (Enter, Esc or its buttons)
 *   Tab: the map on the whole screen and back; V: without the fog and back
 *   in the panel: the button at the top opens the menu: load, save, begin anew, back to the start page; an army or a town is chosen there, the hourglass ends the day, the small map goes to a place
 *   H, space: the next army that can go; E: the end of the day; Esc: no army, then the menu; L loads a game, S saves it: /pico-heroes/heroes4/ *.h4s
 *   a click on one's own town without an army chosen, an army that comes to it or 1-9: into the town. There: what is built is clicked, Shift with a
 *   click on a group divides it, Enter and Esc answer a window, Esc without one: back to the map
 *   a battle begins with an army that is not the player's, or with who guards a place: D defends, W waits, M strikes instead of shooting, A lets the
 *   computer go on, R retreats; Enter or a click at its end: back to the map. The figures go to /pico-heroes/heroes4b.bin
 *   after the end of the day the computer's players have their turns: what one sees of their ways is shown, and a battle when they come to one of the player's;
 *   then the game is saved by itself, that of the day before is kept too
 *   M: the market, O: the oracles' map, D: dig; the panel's second button has them, too
 *   it begins with the list of the maps: arrows, Enter, Esc, L: a saved game; then who plays and how hard it is: left and right, G: whether guards move
 *   N, P the next map and the one before, U the level under, F or F12 figures, R measure
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <new>

#include "../../heroes3/app/input.h"
#include "../../heroes3/board/receive.h"
#include "../../heroes3/board/screen.h"
#include "../../heroes3/board/speaker.h"
#include "../../heroes3/two/two.h"
#include "../core/arena.h"
#include "../core/begin.h"
#include "../core/first.h"
#include "../core/front.h"
#include "../core/curtain.h"
#include "../core/film.h"
#include "../core/loading.h"
#include "../core/book.h"
#include "../core/hint.h"
#include "../core/files.h"
#include "../core/lesson.h"
#include "../core/muster.h"
#include "../core/realm.h"
#include "../core/renown.h"
#include "../core/trail.h"
#include "../core/options.h"
#include "../core/atlas.h"
#include "../core/smith.h"
#include "../core/yard.h"
#include "../core/sheet.h"
#include "../core/sound.h"
#include "../core/skills.h"
#include "../core/h4.h"
#include "../core/save.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "frank/video.h"
#include "h2clock.h"
#include "h2shared.h"
#include "board.h"
#include "h2speed.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"

/* for flash.cpp: core 1 reads the flash and the PSRAM for the sound */
void h2displayHold( const bool on )
{
    speakerHold( on );
}

extern "C" volatile uint32_t psxv_irq_us __attribute__( ( weak ) ); /* murr-sdk's: what the picture takes of core 1 */
namespace
{
    constexpr const char * FILM_COLOURS = "/pico-heroes/heroes4/films.bin";
    constexpr const char * DATA = "/heroes4/data";
    constexpr const char * MAPS = "/heroes4/maps";
    constexpr const char * OWN = "/pico-heroes";
    constexpr const char * FILES = "/pico-heroes/heroes4";
    constexpr int MOST_SAVES = 200;
    constexpr uint32_t GROUNDS = 3300 * 1024, RING = 1536 * 1024;
    constexpr int ROWS = SCREEN_H / 16;

    uint16_t canvas[h4::CANVAS];
    h4::Store store;
    h4::Pack pack;
    h4::Map map;
    h4::View view;
    h4::World world;
    h4::Show show;
    alignas( h4::TownScreen ) uint8_t townRoom[sizeof( h4::TownScreen )] H3_COLD; /* main() begins it: what it starts with is not all zero */
    h4::TownScreen & town = reinterpret_cast<h4::TownScreen &>( townRoom );
    bool ready, inTown, figures;
    int mapNumber, row;
    char mapFile[300];
    bool figuresNew; /* there are others, or they are to go */
    char note[100], purse[100]; /* lines for some seconds: who is chosen, what day it is; what the player has */
    uint32_t noteTill, purseTill;
    h4::Notice notice;
    h4::Panel panel;
    h4::Say question H3_COLD; /* before the start page */
    enum Asking : uint8_t { NO, LEAVING, RESTARTING, TIDING, ENDING, SEATING } asking; /* what the window is about, when it is not about the world */
    uint8_t looker = 255; /* the person who sits there */
    int taken = -1; /* the town that was taken or come to: into it, when all has been told */
    bool owed = false; /* after a battle: the place's words are still to be told, hear() */
    bool bare; /* the panel is away */
    h4::Pack own; /* the figures of battles */
    h4::Arena * arena; /* while there is a battle */
    h4::Book book H3_COLD; /* over the battle, or instead of the map */
    h4::GuildBook guild H3_COLD; /* over the town */
    h4::Files files H3_COLD; /* instead of the map */
    h4::Begin begins H3_COLD; /* before there is one */
    h4::Front front H3_COLD; /* the main menu: before that */
    h4::Pointers pointers H3_COLD;
    h4::Loading loading H3_COLD; /* what is seen till a game, the maps or a map is there */
    h4::Options options H3_COLD; /* over a battle, or instead of the map */
    h4::Scroll menu H3_COLD; /* over it */
    h4::Atlas atlas H3_COLD; /* the view of the world: instead of the map */
    h4::Choice choice H3_COLD; /* instead of the map or of a town */
    h4::Lesson lesson H3_COLD; /* the same: where skills are taught, and who would join */
    h4::Sway sway H3_COLD; /* what that is about */
    h4::Muster muster H3_COLD; /* an army and who is in it */
    h4::Realm realm H3_COLD;   /* the quest log, the kingdom */
    h4::Renown renown H3_COLD; /* the scenario, the thieves' guild, what a game was worth, the best of all */
    h4::Annals annals H3_COLD; /* .sign 0: not read yet */
    h4::MapWords mapWords H3_COLD;
    h4::Trail trail H3_COLD;     /* a campaign: which one, its story, what it was worth */
    h4::Journey journey H3_COLD; /* who goes from its one map to the next */
    bool leafs = false;        /* the book was opened there: it is only looked at */
    h4::Smith smith H3_COLD; /* a shop: over a town or instead of the map */
    h4::Yard yard H3_COLD;   /* caravans, or who governs: the same */
    int yardOver = -1;       /* the town that gave way to it */
    h4::Hint hint H3_COLD;   /* over everything: what the pointer is on */
    uint32_t restsSince H3_COLD;
    h4::Sheet sheet H3_COLD; /* the same: whom a spell heals, and what is known of an army */
    h4::Deal deal H3_COLD; /* over the map: hiring there, the market, the oracles' map */
    bool wasLifted H3_COLD;
    int reader, casting; /* the hero whose book is open; the spell a target is chosen for */
    int miring = -1; /* the hero who looks for an army on the map to cast Mire on; -1 */
    bool gated; /* the army came to the town by magic: the map is not there yet */
    int rising = -1; /* the hero it is about; -1: none, and the map is awake */
    h4::SaveCard card[MOST_SAVES] H3_COLD;
    h4::Setup wanted H3_COLD; /* what was chosen last for a new game */
    char lastName[h4::SaveCard::NAME] H3_COLD; /* of the game that was saved or loaded last */
    int cards;
    uint32_t newest; /* 0: the card was not looked through yet */
    bool isOver; /* its results are shown */
    uint32_t fightSong; /* which of the six */
    uint32_t battleFrames, battleMs, battleWorst; /* what a picture of it takes */
    h4::Font font;
    uint64_t turnFrom H3_COLD; /* the others' turns: what they take, and where the picture was */
    uint32_t atlasMoved H3_COLD;
    uint32_t turnWorst H3_COLD, turnFought H3_COLD;
    int turnX H3_COLD, turnY H3_COLD, turnLevel H3_COLD;

    /* ---- the pointer: the game's own. In a battle it is the arena's (pointerShow) ---- */
    struct Shape /* as PointerShape, but no higher than these are; made anew while it is shown: that is seen for one picture at most */
    {
        uint8_t w, h, x, y;
        uint8_t px[h4::Pointers::HIGH][h4::Pointers::WIDE];
    } pointerIs;
    int pointerNow = -1;
    void pointerSet( const h4::Pointers::Which which, const int n )
    {
        static_assert( h4::Pointers::WIDE == PointerShape::W && offsetof( Shape, px ) == offsetof( PointerShape, px ) );
        const int is = which * 8 + n;
        if ( is == pointerNow || arena )
            return;
        int w, h, x, y;
        if ( !pointers.made( which, n, canvas, pointerIs.px[0], w, h, x, y ) )
            return;
        pointerIs.w = static_cast<uint8_t>( w );
        pointerIs.h = static_cast<uint8_t>( h );
        pointerIs.x = static_cast<uint8_t>( x );
        pointerIs.y = static_cast<uint8_t>( y );
        pointerNow = is;
        screenPointerShape( reinterpret_cast<const PointerShape *>( &pointerIs ) );
    }
    /* the next picture has other colours: what is seen stays till it is painted, or without memory for that it is black */
    void darkens()
    {
        static const uint8_t black[256][3] = {};
        hint.close(); /* what it keeps of the picture below has the old colours, and behind a curtain it would not hear of the new one */
        if ( ( !h4::curtainIs() && frank_psram_free() < 400 * 1024 ) || !h4::curtainFalls( h3screen ) ) /* the pictures need some, too */
            printf( "h4: black for a while: PSRAM free %u KB\n", static_cast<unsigned>( frank_psram_free() / 1024 ) ), screenPalette( black );
    }
    void rises()
    {
        if ( !h4::curtainIs() )
            return screenPalette( h3::palette );
        h3::nextFrame(); /* so that the new colours come with the next frame and not with this one */
        screenPalette( h3::palette );
        h3::nextFrame();
        h4::curtainRises();
    }
    /* a window with colours of its own stands on what was seen before it, as the game's stands on the map: the picture is kept with its colours. Without memory it stands on black */
    struct Below
    {
        uint16_t colour[256];
        uint8_t px[SCREEN_W * SCREEN_H];
    } * below;
    void belowFree()
    {
        h4::bigFree( below );
        below = nullptr;
        sheet.under = lesson.under = choice.under = yard.under = realm.under = renown.under = options.under = nullptr;
    }
    void belowKeep()
    {
        belowFree();
        hint.close();
        if ( h4::curtainIs() || frank_psram_free() < 1024 * 1024 || !( below = static_cast<Below *>( h4::bigAlloc( sizeof( Below ) ) ) ) ) {
            printf( "h4: nothing is kept below the window: PSRAM free %u KB\n", static_cast<unsigned>( frank_psram_free() / 1024 ) );
            return;
        }
        for ( int i = 0; i < 256; ++i )
            below->colour[i] = static_cast<uint16_t>( ( h3::palette[i][0] >> 3 ) << 11 | ( h3::palette[i][1] >> 2 ) << 5 | h3::palette[i][2] >> 3 );
        memcpy( below->px, h3screen, sizeof below->px );
        lesson.under = choice.under = yard.under = realm.under = renown.under = options.under = sheet.under = []( const h4::Canvas & c ) {
            for ( int j = 0; j < c.h; ++j ) {
                const uint8_t * const from = below->px + ( c.y + j ) * SCREEN_W + c.x;
                uint16_t * const to = c.px + j * c.w;
                for ( int i = 0; i < c.w; ++i )
                    to[i] = below->colour[from[i]];
            }
        };
    }
    /* the colours are chosen; the list of them is large, and over a map the grounds have taken what there was */
    void coloursEnd()
    {
        while ( !h3::paletteFits() )
            if ( !view.yield( 1 ) ) {
                printf( "h4: no memory to choose the colours, PSRAM free %u KB\n", static_cast<unsigned>( frank_psram_free() / 1024 ) );
                break;
            }
        h3::paletteEnd( true );
    }
    void coloursShow()
    {
        rises();
        pointerNow = -1;
        pointerSet( h4::Pointers::ARROW, 0 );
    }

    /* ---- plain text: while something is loaded, and what was measured. What was seen stays till there is text ---- */
    bool blank;
    void blanks()
    {
        if ( blank )
            return;
        static uint8_t rgb[256][3] H3_COLD;
        memset( rgb[255], 255, 3 );
        h4::curtainDrops();
        screenClear( 0 );
        screenPalette( rgb );
        blank = true;
    }
    void plain()
    {
        if ( loading.is() ) /* it stays till the next picture is ready */
            return;
        screenPointerShape( nullptr );
        pointerNow = -1;
        screenPointer( false );
        row = 0;
        blank = false;
    }

    __attribute__( ( format( printf, 1, 2 ) ) ) void say( const char * fmt, ... )
    {
        char s[200];
        va_list ap;
        va_start( ap, fmt );
        vsnprintf( s, sizeof s, fmt, ap );
        va_end( ap );
        printf( "h4: %s\n", s );
        s[53] = 0;
        if ( row < ROWS && !loading.is() )
            blanks(), screenText( 0, row++, s, 255 );
    }

    void bar( const uint32_t done, const uint32_t all )
    {
        if ( loading.is() ) {
            loading.step( done, all );
            return screenAlive();
        }
        blanks();
        const int w = static_cast<int>( done * 600 / std::max<uint32_t>( all, 1 ) );
        for ( int y = 440; y < 452; ++y )
            memset( h3screen + y * SCREEN_W + 20, 255, w );
        screenAlive();
    }

    void townTold( const int done )
    {
        char s[80];
        snprintf( s, sizeof s, "The first time only: the towns are unpacked, %d of %d", done + 1, h4::TOWNS );
        say( "%s", s );
        loading.words( s, "" );
        loading.part( 60 + done * 40 / h4::TOWNS, 60 + ( done + 1 ) * 40 / h4::TOWNS );
        screenAlive();
    }

    /* a picture instead of black, with words and a bar; what was seen stays till it is there */
    void loads( const int which, const char * const title = "" )
    {
        const uint64_t t = time_us_64();
        screenPointerShape( nullptr );
        screenPointer( false );
        pointerNow = -1;
        if ( !h3::paletteBegin() || !loading.open( pack, which, h3screen, canvas ) ) {
            coloursEnd();
            return plain();
        }
        loading.count();
        coloursEnd();
        darkens();
        loading.all();
        loading.words( title, "" );
        rises();
        printf( "h4: the picture for the loading %d: %lu ms, %.1f dB\n", which, static_cast<unsigned long>( ( time_us_64() - t ) / 1000 ), h3::palettePsnr() );
    }
    /* why it was in vain */
    void loadFails()
    {
        loading.close();
        plain();
        say( "%s", h4::lastError );
    }

    uint32_t since( const uint64_t t )
    {
        return static_cast<uint32_t>( ( time_us_64() - t ) / 1000 );
    }

    /* the n-th map of the card; false: there are fewer */
    bool nameMap( const int n )
    {
        static FFDIR d H3_COLD;
        static FILINFO i H3_COLD;
        if ( n < 0 || f_opendir( &d, MAPS ) != FR_OK )
            return false;
        int k = 0;
        bool found = false;
        while ( !found && f_readdir( &d, &i ) == FR_OK && i.fname[0] ) {
            const size_t len = strlen( i.fname );
            if ( len > 4 && !strcasecmp( i.fname + len - 4, ".h4c" ) && k++ == n ) {
                snprintf( mapFile, sizeof mapFile, "%s/%s", MAPS, i.fname );
                found = true;
            }
        }
        f_closedir( &d );
        return found;
    }

    __attribute__( ( format( printf, 1, 2 ) ) ) void tell( const char * fmt, ... )
    {
        va_list ap;
        va_start( ap, fmt );
        vsnprintf( note, sizeof note, fmt, ap );
        va_end( ap );
        printf( "h4: %s\n", note );
        noteTill = static_cast<uint32_t>( time_us_64() / 1000 ) + 4000;
    }

    void tellArmy()
    {
        const h4::Army & a = world.army( world.chosen );
        char name[40];
        world.nameOf( a, name, sizeof name );
        tell( "Day %d. %s: movement %ld of %d", world.day, name, static_cast<long>( a.left ), world.mostOf( a, a.boat != 255 ) );
    }

    void tellPurse()
    {
        size_t n = 0;
        for ( int i = 0; i < h4::MATERIALS; ++i )
            n = std::min( sizeof purse - 1, n + snprintf( purse + n, sizeof purse - n, "%s%s %ld", i ? ", " : "", world.nameOf( static_cast<h4::Material>( i ) ), static_cast<long>( world.funds[world.me][i] ) ) );
        purseTill = static_cast<uint32_t>( time_us_64() / 1000 ) + 6000;
    }

    /* what is new in the panel is drawn */
    void panelTell()
    {
        if ( bare )
            return;
        panel.tell( show.x(), show.y(), show.level() );
        for ( h4::Box b; panel.dirty( b ); )
            show.screen( b );
    }
    /* where a point of the screen is in the map's picture */
    int mapX( const int x )
    {
        return show.x() + x - show.window().x0;
    }
    int mapY( const int y )
    {
        return show.y() + y - show.window().y0;
    }
    /* the middle of what is seen of the map: a window that is about nothing in particular stands there, not over the panel's edge */
    int mapMiddle()
    {
        return ( show.window().x0 + show.window().x1 ) / 2;
    }

    /* the army's picture is kept away from the sides */
    void follow( const int far, const int army, const int level )
    {
        const h4::Army & a = world.army( army );
        const h4::Box b = world.boxOf( army );
        const int x = b.empty() ? map.x( a.at.row, a.at.column ) : ( b.x0 + b.x1 ) / 2, y = b.empty() ? map.y( a.at.row, a.at.column ) : ( b.y0 + b.y1 ) / 2;
        const h4::Box on = show.window();
        const int w = on.x1 - on.x0, h = on.y1 - on.y0, px = w / 2 - far * w / 4, py = h / 2 - far * h / 4; /* 0: in the middle */
        show.go( std::clamp( show.x(), x - w + px, x - px ), std::clamp( show.y(), y - h + py, y - py ), level );
    }
    void follow( const int far )
    {
        follow( far, world.chosen, world.army( world.chosen ).at.level );
    }

    void paintOver( const h4::Box & b ) /* of the screen */
    {
        show.screen( b );
    }

    void press()
    {
        h4::sound( "miscellaneous.button" );
    }

    void beginShow( const char * why = nullptr );
    void frontShow();
    /* a film over the whole screen; any key or button ends it, then it is false. Without movies.h4r nothing is seen */
    bool filmPlay( const char * const name, const h4::Cinema::Frame frame )
    {
        if ( !h4::Film::there( name ) )
            return true;
        plain();
        screenPointer( false );
        const uint64_t t = time_us_64();
        static h4::Cinema cinema H3_COLD;
        const bool is = h3::paletteBegin() && cinema.open( pack, name, frame, h3screen, canvas );
        coloursEnd();
        if ( !is ) {
            printf( "h4: the film %s: %s\n", name, h4::lastError );
            return true;
        }
        h4::musicHold( true );
        darkens();
        cinema.all();
        rises();
        pointerNow = -1;
        printf( "h4: the film %s after %lu ms, PSRAM free %u KB\n", name, since( t ), static_cast<unsigned>( frank_psram_free() / 1024 ) );
        bool goes = true, all = false;
        const h4::Film::Took was = h4::Film::all;
        const uint64_t from = time_us_64();
        while ( goes && !all ) {
            h3::alive();
            screenAlive();
            h4::soundFeed();
            if ( receive() )
                cinema.all();
            inputPoll( false );
            goes = !input.click && !input.ask && !input.keyCount;
            all = !cinema.step( static_cast<uint32_t>( time_us_64() / 1000 ) );
        }
        const h4::Film::Took & k = h4::Film::all;
        printf( "h4: %d pictures in %lu ms, %lu too late; reading %lu, sound %lu, pictures %lu, painting %lu ms\n", cinema.reel().film.at() + 1, since( from ), cinema.reel().late, ( k.readUs - was.readUs ) / 1000, ( k.soundUs - was.soundUs ) / 1000, ( k.pictureUs - was.pictureUs ) / 1000, cinema.paintUs / 1000 );
        cinema.close();
        h4::musicHold( false );
        input.click = input.ask = false;
        input.keyCount = 0;
        return goes;
    }
    void gameEnds( const bool won )
    {
        view.rest();
        panel.close();
        filmPlay( won ? "win_game" : "lose_game", h4::Cinema::NONE );
    }
    void filesShow( bool saving );
    void pointerShow( int which );
    void battlePaint();
    void optionsLeft();
    void shut( bool keeps = false );
    bool mapShow( bool wake );
    void turns( bool first );
    void lessonShow( int where, bool joins );
    void smithShow( int where );
    void dealShow( h4::Deal::Kind k, int town, int what );

    /* a window over the map; the largest maps leave little memory: the grounds give way */
    bool noticeOpen( const h4::Say & s )
    {
        hint.close(); /* one of the map would stay beside the window */
        notice.figured = true; /* the figure of a new class, too */
        while ( !notice.open( pack, font, s, mapX( 0 ), mapY( 0 ) ) )
            if ( !view.yield( 1 ) ) {
                if ( !notice.figured )
                    return false;
                notice.figured = false; /* then without it */
            }
        return true;
    }

    /* what the game answers to a visit: a line, words over the place or a window */
    void hear()
    {
        const h4::Say & s = *world.say;
        if ( world.jumped )
            follow( 0 );
        if ( s.kind != h4::Say::NOTHING && bare )
            tellPurse();
        panelTell();
        if ( s.kind > h4::Say::RISES && s.tune )
            h4::musicTune( s.tune );
        if ( s.kind == h4::Say::LEARNS )
            lessonShow( -1, false );
        else if ( s.kind == h4::Say::HIRES )
            dealShow( s.of[1] ? h4::Deal::HERO_ : h4::Deal::HIRE, h4::World::SITE | s.of[0], 0 );
        else if ( s.kind == h4::Say::SELLS )
            smithShow( h4::World::SITE | s.of[0] );
        else if ( s.kind == h4::Say::TRADES )
            dealShow( h4::Deal::MARKET, 0, s.of[0] );
        else if ( s.kind == h4::Say::NOTE )
            tell( "%s", s.text ), world.say->kind = h4::Say::NOTHING;
        else if ( s.kind == h4::Say::RISES )
            show.rise( store, s.x, s.y, s.text ), world.say->kind = h4::Say::NOTHING;
        else if ( s.kind != h4::Say::NOTHING ) {
            const uint64_t t = time_us_64();
            show.step( static_cast<uint32_t>( t / 1000 ), 0 ); /* what was taken is gone */
            if ( !noticeOpen( s ) ) {
                tell( "%s", h4::lastError );
                return world.answer( 0 );
            }
            const uint32_t opened = since( t );
            show.over( &notice );
            paintOver( notice.box() );
            printf( "h4: a window: %lu ms, drawn after %lu ms, PSRAM free %u KB: %s\n", opened, since( t ), static_cast<unsigned>( frank_psram_free() / 1024 ), s.title );
        }
    }

    /* what a click there does; dx, dy: the map is moved */
    void pointerTell( const int px, const int py, const bool asks, const int dx, const int dy )
    {
        static int16_t x, y;
        static uint32_t since_, was;
        static bool told;
        if ( dx || dy ) {
            static const uint8_t TO[3][3] = { { 7, 0, 1 }, { 6, 0, 2 }, { 5, 4, 3 } };
            told = false;
            return pointerSet( h4::Pointers::SCROLLS, TO[( dy > 0 ) - ( dy < 0 ) + 1][( dx > 0 ) - ( dx < 0 ) + 1] );
        }
        if ( !asks || world.chosen < 0 ) {
            told = false;
            return pointerSet( h4::Pointers::ARROW, 0 );
        }
        /* a far way takes a while to look for: only where the mouse rests, and once */
        const h4::Army & a = world.army( world.chosen );
        const uint32_t now = static_cast<uint32_t>( time_us_64() / 1000 ), is = ( world.chosen * 31u + a.at.row * 1009u + a.at.column ) * 65537u + a.left * 7u + world.changes * 131071u + show.x() * 2053u + show.y() * 8209u + show.level();
        if ( px != x || py != y || is != was ) {
            x = static_cast<int16_t>( px );
            y = static_cast<int16_t>( py );
            was = is;
            since_ = now;
            told = false;
        }
        if ( told || now - since_ < 40 )
            return;
        told = true;
        int days = 0;
        static_assert( static_cast<int>( h4::World::P_LANDS ) == h4::Pointers::LANDS && static_cast<int>( h4::World::P_MEETS ) == h4::Pointers::MEETS );
        const h4::World::Points p = world.points( mapX( px ), mapY( py ), show.level(), days );
        pointerSet( static_cast<h4::Pointers::Which>( p ), p == h4::World::P_ARROW ? 0 : days );
    }

    /* back to the start page, or the map anew, when it is so meant */
    h4::Scroll::Item leaving = h4::Scroll::MAIN_MENU; /* where a game is left for: the main menu, the list of maps, the campaigns, the start page */
    void ask( const Asking what, const h4::Scroll::Item to = h4::Scroll::MAIN_MENU )
    {
        leaving = to;
        panel.leaving( question, mapX( SCREEN_W / 2 ), mapY( SCREEN_H / 2 ) );
        if ( char quits[sizeof question.text]; what == LEAVING && to == h4::Scroll::QUIT && world.phrase( "ask_quit", quits, sizeof quits ) )
            snprintf( question.text, sizeof question.text, "%s", quits );
        if ( what == RESTARTING )
            world.phrase( "restart_game.misc", question.text, sizeof question.text );
        else if ( what == ENDING ) { /* in the original it stands in the lower right corner, by the hourglass that was pressed */
            world.phrase( "movement_left.misc", question.text, sizeof question.text );
            question.x = static_cast<int16_t>( mapX( SCREEN_W ) );
            question.y = static_cast<int16_t>( mapY( SCREEN_H ) );
        }
        if ( !noticeOpen( question ) )
            return tell( "%s", h4::lastError );
        asking = what;
        show.over( &notice );
        paintOver( notice.box() );
    }

    uint32_t figuresIrq, figuresBytes; /* what was counted when the line's second began */
    void figuresSwitch( const bool is )
    {
        figuresIrq = &psxv_irq_us ? psxv_irq_us : 0; /* not since it was seen last: "Picture 58457%", "Card 1333654 KB" in its first second */
        figuresBytes = h3::cardBytes;
        figures = is;
        figuresNew = true;
        h4::strip.font = is ? &font : nullptr;
    }
    /* each second. frames: so many; slept, span: us */
    void figuresCount( const uint32_t frames, const uint32_t slept, const uint32_t span )
    {
        uint32_t & irq = figuresIrq, & bytes = figuresBytes;
        static const char * const NAME[h4::Strip::CELLS] = { "FPS", "Processor", "Picture", "Memory", "Card", "" };
        const uint32_t irqUs = &psxv_irq_us ? psxv_irq_us : 0, read = h3::cardBytes;
        const tm t = h2clockGet();
        const auto put = [&]( const int i, const char * const format, const auto... v ) { snprintf( h4::strip.value[i], sizeof h4::strip.value[i], format, v... ); };
        std::copy( NAME, NAME + h4::Strip::CELLS, h4::strip.name );
        put( 0, "%lu", static_cast<uint32_t>( ( frames * 1000000ull + span / 2 ) / span ) );
        put( 1, "%lu%%", 100 - static_cast<uint32_t>( std::min( slept, span ) * 100ull / span ) );
        put( 2, "%lu%%", static_cast<uint32_t>( ( irqUs - irq ) * 100ull / span ) );
        put( 3, "%.1f MB", ( frank_psram_size() - frank_psram_free() ) / 1048576.0 );
        put( 4, "%lu KB", ( read - bytes ) / 1024 );
        put( 5, "%02d:%02d", t.tm_hour, t.tm_min );
        irq = irqUs;
        bytes = read;
        figuresNew = true;
    }

    /* the panel's first button, or the second */
    /* ---- the settings: over a battle, or instead of the map ---- */
    void habitsKeep( const bool writes )
    {
        h4::Habits & h = h4::habits;
        int loud = h.sound * 100 + h.music, fast = h.fight * 100 + h.army * 10 + h.others;
        int ticks = h.quick | h.places << 1 | h.reminds << 2 | h.path << 3 | h.moves << 4 | h.damage << 5 | h.deaths << 6 | h.words << 7 | h.shade << 8 | h.grid << 9 | ( h.roams ? 0 : 1 << 10 ) | h.seen << 11;
        const h2sharedLine lines[] = { { "h4 loud", &loud, 0, 1010 }, { "h4 fast", &fast, 0, 556 }, { "h4 ticks", &ticks, 0, 4095 } };
        if ( writes ) {
            h2sharedWrite( lines, std::size( lines ) );
            return;
        }
        h2sharedRead( lines, std::size( lines ) );
        const auto at = []( const int v, const int most ) { return static_cast<uint8_t>( std::min( v, most ) ); };
        h.sound = at( loud / 100, 10 ), h.music = at( loud % 100, 10 );
        h.fight = at( fast / 100, h4::Habits::OFF - 1 ), h.army = at( fast / 10 % 10, h4::Habits::OFF - 1 ), h.others = at( fast % 10, h4::Habits::OFF );
        int bit = 0;
        for ( bool * const to : { &h.quick, &h.places, &h.reminds, &h.path, &h.moves, &h.damage, &h.deaths, &h.words, &h.shade, &h.grid } )
            *to = ticks >> bit++ & 1;
        h.roams = !( ticks >> 10 & 1 );
        h.seen = ticks >> 11 & 1;
    }
    void roamsKeep() /* the next game is offered with the same choice, on another day, too */
    {
        if ( h4::habits.roams == world.setup.roams )
            return;
        h4::habits.roams = world.setup.roams;
        habitsKeep( true );
    }
    /* a clock that goes slower or faster than the real one, and never jumps when that is changed */
    struct Paced
    {
        uint32_t last, is; /* is: by 256 */
        uint32_t whole;
        uint32_t at( const uint32_t now, const int by, const uint32_t most = 1000 ) /* most: longer it does not go on at once */
        {
            is += std::min<uint32_t>( now - last, most ) * by;
            last = now;
            whole += is >> 8;
            is &= 255;
            return whole;
        }
    };
    Paced fightClock H3_COLD, armyClock H3_COLD, othersClock H3_COLD;

    bool russian();
    void belowSeen();
    void optionsShow()
    {
        const uint64_t t = time_us_64();
        if ( arena )
            screenPointerShape( nullptr );
        else {
            plain();
            front.close();
            view.rest();
            panel.close();
            belowSeen();
        }
        if ( !h3::paletteBegin() || !options.open( pack, arena != nullptr, h3screen, canvas ) ) {
            printf( "h4: %s\n", h4::lastError );
            options.close();
            coloursEnd();
            return optionsLeft();
        }
        darkens();
        options.all();
        coloursEnd();
        options.all();
        coloursShow();
        if ( arena )
            pointerShow( 0 );
        printf( "h4: the settings after %lu ms, palette %.1f dB, PSRAM free %u KB\n", since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    /* the battle or the map again */
    void optionsLeft()
    {
        if ( !arena ) {
            plain();
            if ( !ready )
                return frontShow();
            mapShow( true );
            return;
        }
        h3::paletteBegin();
        arena->count();
        battlePaint();
    }
    void optionsDid( const h4::Options::Did what )
    {
        if ( what == h4::Options::STAYS )
            return;
        press();
        options.close();
        habitsKeep( true );
        if ( what == h4::Options::LEAVES )
            return optionsLeft();
        if ( what == h4::Options::BOARD ) {
            if ( !boardShow( pack, canvas, russian(), darkens, coloursShow ) )
                printf( "h4: %s\n", h4::lastError );
            figuresSwitch( boardIs.figures );
            return optionsShow();
        }
        if ( arena ) { /* the game is left in the middle of a battle */
            arena->close();
            arena->~Arena();
            h3::bigFree( arena );
            arena = nullptr;
            own.sync();
        }
        if ( what == h4::Options::LOADS ) {
            shut();
            return filesShow( false );
        }
        if ( what == h4::Options::QUITS )
            return frontShow();
        beginShow();
    }

    void menuShow( const bool game = false )
    {
        while ( !( game ? menu.open( pack, world, 591, 47, h4::Scroll::INFORMATION, h4::Scroll::REPLAY ) : menu.open( pack, world, 591, 17 ) ) )
            if ( !view.yield( 1 ) )
                return tell( "%s", h4::lastError );
        show.menu( &menu );
        paintOver( menu.box() );
    }
    void menuClose()
    {
        const h4::Box b = menu.box();
        menu.close();
        show.menu( nullptr );
        paintOver( b );
    }

    bool mapShow( bool wake );
    /* its colours are counted together with those of the map */
    void dealPaint()
    {
        /* on the largest map the window takes the grounds' memory, too, or leaves no room for a curtain, and the land painted twice for
           the window's colours reads every ground from the card again and again: 10 to 48 s of a black screen. Then the window has the
           map's colours, and only it is painted; the obelisks' window shows the land itself */
        if ( deal.kind() != h4::Deal::PUZZLE && ( view.grounds() < 4 || ( !h4::curtainIs() && frank_psram_free() < 400 * 1024 ) ) ) {
            hint.close();
            show.bare();
            return paintOver( deal.box() );
        }
        const bool counts = h3::paletteBegin();
        darkens();
        if ( counts )
            show.all();
        coloursEnd();
        show.all();
        coloursShow();
    }
    void dealShow( const h4::Deal::Kind k, const int town_, const int what )
    {
        const uint64_t t = time_us_64();
        while ( !deal.open( pack, world, town_, k, what, &view ) )
            if ( !view.yield( 1 ) ) {
                tell( "%s", h4::lastError );
                return world.answer( 0 );
            }
        wasLifted = world.fog().lifted;
        if ( k == h4::Deal::PUZZLE )
            world.lift( true );
        show.deal( &deal );
        dealPaint();
        printf( "h4: a window over the map: %lu ms, palette %.1f dB, PSRAM free %u KB\n", since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    void dealDid( const h4::Deal::Answer what, const h4::Box & changed )
    {
        const h4::Deal::Kind k = deal.kind();
        if ( what == h4::Deal::SHUT || what == h4::Deal::DEALT )
            press();
        if ( what == h4::Deal::SHUT || ( what == h4::Deal::DEALT && k != h4::Deal::MARKET && k != h4::Deal::GIVE ) ) {
            show.deal( nullptr );
            deal.close();
            if ( k == h4::Deal::PUZZLE )
                world.lift( wasLifted );
            world.answer( 0 );
            mapShow( false );
            if ( what == h4::Deal::DEALT && world.chosen >= 0 )
                tellArmy();
            return;
        }
        if ( changed.empty() )
            return;
        if ( k == h4::Deal::PUZZLE ) { /* perhaps there is a land to be seen now */
            show.deal( &deal );
            return dealPaint();
        }
        if ( what == h4::Deal::DEALT )
            panelTell();
        paintOver( changed );
    }
    /* the oracles' map; without a colour as long as there is a choice */
    void puzzleShow()
    {
        int one = -1, n = 0;
        for ( int c = 0; c < h4::COLOURS; ++c )
            if ( world.needed( c ) && world.seen( c ) )
                one = c, ++n;
        if ( !n ) {
            world.phrase( "no_obelisks_visited.dialog", question.text, sizeof question.text );
            return tell( "%s", question.text );
        }
        dealShow( h4::Deal::PUZZLE, 0, n > 1 ? -1 : one );
    }
    void digs()
    {
        world.dig();
        hear();
    }

    bool mapLoad( const char * saved = nullptr );
    void townShow( int which );
    void townPaint();
    void choiceDone();
    void renownShow( h4::Renown::Kind kind, int line = -1, bool campaigns = false );
    void mapWon();

    /* what the others have done is told in the morning, and whether the game is over */
    void morning()
    {
        if ( !world.news( question ) )
            return;
        question.x = static_cast<int16_t>( mapX( mapMiddle() ) );
        question.y = static_cast<int16_t>( mapY( SCREEN_H / 2 ) );
        if ( !noticeOpen( question ) )
            return tell( "%s", h4::lastError );
        show.over( &notice );
        paintOver( notice.box() );
    }

    void choose( int army );
    /* another person sits down; nothing is seen of the map meanwhile. false: there is no window for it */
    bool seats()
    {
        looker = static_cast<uint8_t>( world.eye );
        noteTill = purseTill = static_cast<uint32_t>( time_us_64() / 1000 ); /* the lines of who sat here */
        memset( static_cast<void *>( &question ), 0, sizeof question );
        question.kind = h4::Say::TELLS;
        question.x = static_cast<int16_t>( mapX( SCREEN_W / 2 ) );
        question.y = static_cast<int16_t>( mapY( SCREEN_H / 2 ) );
        world.phrase( "player_turn.adventure_frame", question.text, sizeof question.text );
        char who[32];
        h4::replaced( question.text, sizeof question.text, "%player_name", world.person( world.eye, who, sizeof who ) );
        show.hide( true );
        if ( !noticeOpen( question ) ) {
            show.hide( false );
            show.all();
            tell( "%s", h4::lastError );
            return false;
        }
        printf( "h4: %s sits down, day %d\n", h4::World::colour( world.eye ), world.day );
        asking = SEATING;
        show.over( &notice );
        show.all();
        return true;
    }
    void seated()
    {
        asking = NO;
        notice.close();
        view.regain();
        show.over( nullptr );
        show.hide( false );
        panelTell();
        if ( !world.turning() ) {
            choose( world.chosen );
            if ( world.chosen < 0 )
                for ( int i = 0; i < world.towns(); ++i )
                    if ( const h4::Thing & t = world.where( world.town( i ) ); t.owner == world.eye ) {
                        show.go( map.x( t.row, t.column ) - SCREEN_W / 3, map.y( t.row, t.column ) - SCREEN_H / 2, t.level );
                        break;
                    }
        }
        show.all();
        if ( !world.turning() )
            morning();
    }

    void answer( const int choice )
    {
        if ( choice < 0 )
            return;
        press();
        if ( asking == SEATING )
            return seated();
        if ( asking == TIDING )
            world.allots( question, choice ); /* the spoils */
        if ( asking == LEAVING && choice ) {
            if ( leaving == h4::Scroll::QUIT )
                startPageStart();
            if ( leaving == h4::Scroll::NEW_SCENARIO ) {
                journey.clear();
                world.setup = wanted;
                return beginShow();
            }
            frontShow();
            if ( leaving == h4::Scroll::NEW_CAMPAIGN )
                front.plays();
            return;
        }
        if ( world.ending != h4::World::GOES_ON ) {
            notice.close();
            gameEnds( world.ending == h4::World::WON );
        }
        if ( world.ending != h4::World::GOES_ON )
            return world.ending != h4::World::WON ? frontShow() : journey.is() ? mapWon() : renownShow( h4::Renown::SCORE );
        const bool asked = world.say->kind >= h4::Say::ASKS;
        const h4::Box b = notice.box();
        notice.close();
        view.regain();
        show.over( nullptr );
        paintOver( b );
        if ( const Asking what = asking; what != NO || !asked ) {
            asking = NO;
            if ( !asked && !( owed && what != NO ) ) /* it was told: the next place the army comes to is not to tell it again. (After a battle the place's own words are still to come) */
                world.say->kind = h4::Say::NOTHING;
            if ( what == ENDING && choice )
                return turns( false );
            if ( what == RESTARTING && choice ) {
                mapLoad();
                return;
            }
            if ( const int colour = world.puzzle; what == NO && colour >= 0 && !world.turning() ) {
                world.puzzle = -1;
                dealShow( h4::Deal::PUZZLE, 0, colour );
            }
            return;
        }
        world.answer( choice );
        hear();
    }

    /* the map's scripts go on, till something of theirs is to be seen */
    void stirs()
    {
        world.jumped = false;
        world.stir();
        world.say->x = static_cast<int16_t>( mapX( SCREEN_W / 2 ) );
        world.say->y = static_cast<int16_t>( mapY( SCREEN_H / 2 ) );
        hear();
        if ( bare )
            tellPurse();
    }

    void choose( const int army )
    {
        world.choose( army );
        if ( army < 0 )
            return tell( "Day %d", world.day );
        panel.reveal( army );
        follow( 0 );
        tellArmy();
    }

    /* the map's colours and its picture where it was */
    bool mapShow( const bool wake )
    {
        belowFree();
        inTown = false;
        world.dressed();
        if ( !h3::paletteBegin() || ( wake && ( !panel.open( pack, map, view, world ) || !view.wake( GROUNDS, RING ) ) ) ) {
            say( "%s", h4::lastError );
            return false;
        }
        view.count();
        h4::Notice::count( pack, canvas );
        h4::Scroll::count( pack, canvas );
        panel.count( canvas );
        coloursEnd();
        screenPointer( false );
        darkens();
        panelTell();
        show.all();
        coloursShow();
        return true;
    }

    /* ---- saved games ---- */
    constexpr size_t PATH = 144; /* of a saved game: a Russian letter takes two bytes */
    /* the game's words tell its language */
    bool russian()
    {
        char word[24];
        return world.phrase( "red.color", word, sizeof word ) && static_cast<uint8_t>( word[0] ) >= 0xC0;
    }
    void savePath( const char * const name, char * const to, const size_t room )
    {
        char file[2 * h4::SaveCard::NAME + 2];
        h4::fileName( name, russian(), file, sizeof file );
        snprintf( to, room, "%s/%s.h4s", FILES, file );
    }
    void listSaves()
    {
        static FFDIR d FRANK_PSRAM_BSS;
        static FILINFO i FRANK_PSRAM_BSS;
        cards = 0;
        newest = 1;
        if ( f_opendir( &d, FILES ) != FR_OK )
            return;
        while ( cards < MOST_SAVES && f_readdir( &d, &i ) == FR_OK && i.fname[0] ) {
            const size_t len = strlen( i.fname );
            if ( len > 4 && !strcasecmp( i.fname + len - 4, ".h4s" ) )
                cards += h4::nameOfFile( i.fname, len - 4, russian(), card[cards].name, h4::SaveCard::NAME );
        }
        f_closedir( &d );
        int n = 0;
        for ( int k = 0; k < cards; ++k ) {
            char path[PATH];
            h4::SaveHead h;
            savePath( card[k].name, path, sizeof path );
            if ( h4::saveHead( path, h ) ) {
                card[n] = card[k];
                card[n].when = h.when;
                card[n++].day = h.day;
                newest = std::max( newest, h.when );
            }
            else
                printf( "h4: %s is no saved game\n", path );
            h3::alive();
        }
        cards = n;
        std::sort( card, card + n, []( const h4::SaveCard & a, const h4::SaveCard & b ) { return a.when > b.when; } );
    }
    /* beside the old one first: a card pulled out leaves one of the two */
    bool gameKeep( const char * const name )
    {
        static FIL f FRANK_PSRAM_BSS; /* h3::fileOpen() creates only the swap file, at its full size */
        const uint64_t t = time_us_64();
        if ( !newest )
            listSaves();
        char part[80], path[PATH];
        snprintf( part, sizeof part, "%s/file.new", FILES );
        savePath( name, path, sizeof path );
        f_mkdir( OWN );
        f_mkdir( FILES );
        screenCard( true );
        h4::lastError = "The card does not take the saved game.";
        uint32_t n = 0;
        bool ok = f_open( &f, part, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
        if ( ok ) {
            n = h4::gameSave(
                []( const uint32_t at, const void * const from, const uint32_t many ) {
                    UINT done = 0;
                    h3::alive();
                    return f_lseek( &f, at ) == FR_OK && f_write( &f, from, many, &done ) == FR_OK && done == many;
                },
                mapFile + strlen( MAPS ) + 1, newest + 1, map, world );
            ok = f_close( &f ) == FR_OK && n;
        }
        if ( ok ) {
            f_unlink( path );
            ok = f_rename( part, path ) == FR_OK;
        }
        if ( ok )
            ++newest;
        printf( "h4: %s, day %d: %s, %lu bytes in %lu ms, PSRAM free %u KB\n", path, world.day, ok ? "saved" : h4::lastError, n, since( t ), static_cast<unsigned>( frank_psram_free() / 1024 ) );
        return ok;
    }
    /* what the game calls those it saves by itself; in some versions with the file's ending */
    void autoName( const bool last, char ( &to )[h4::SaveCard::NAME] )
    {
        char s[80];
        if ( !world.phrase( last ? "auto_save_last_turn.misc" : "auto_save_this_turn.misc", s, sizeof s ) || !s[0] )
            snprintf( s, sizeof s, "%s", last ? "Autosave Last Turn" : "Autosave This Turn" );
        if ( const size_t n = strlen( s ); n > 4 && s[n - 4] == '.' )
            s[n - 4] = 0;
        snprintf( to, sizeof to, "%.39s", s );
    }
    /* each morning; the one before it is kept */
    void autosave()
    {
        char now[PATH], before[PATH], name[h4::SaveCard::NAME], last[h4::SaveCard::NAME];
        autoName( false, name );
        autoName( true, last );
        savePath( name, now, sizeof now );
        savePath( last, before, sizeof before );
        FILINFO is;
        if ( f_stat( now, &is ) == FR_OK ) {
            f_unlink( before );
            f_rename( now, before );
        }
        if ( !gameKeep( name ) )
            tell( "%s", h4::lastError );
    }

    /* the map again, or the list of the maps; why: something went wrong */
    void goesOn( const char * const why )
    {
        if ( !ready )
            return why ? beginShow( why ) : frontShow();
        mapShow( true );
        if ( why )
            tell( "%s", why );
    }

    void filesShow( const bool saving )
    {
        const uint64_t t = time_us_64();
        world.speaks( store ); /* the names on the card are read by its language */
        listSaves();
        const uint32_t listed = since( t );
        plain();
        begins.close();
        front.close();
        if ( ready ) {
            view.rest();
            panel.close(); /* there is no memory for both */
        }
        if ( !h3::paletteBegin() || !files.open( pack, world, card, cards, saving, lastName[0] ? lastName : map.name, h3screen, canvas ) ) {
            const char * const why = h4::lastError;
            files.close();
            return goesOn( why );
        }
        darkens();
        files.all();
        h4::Notice::count( pack, canvas );
        coloursEnd();
        const uint64_t t2 = time_us_64();
        files.all();
        coloursShow();
        printf( "h4: %d saved games, listed in %lu ms, the window after %lu ms, a picture %lu ms, palette %.1f dB, PSRAM free %u KB\n", cards, listed, since( t ), since( t2 ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    /* false: lastError, and the map that was there still is */
    bool gameOpen( const char * const name )
    {
        char path[PATH];
        static char file[sizeof mapFile] H3_COLD;
        h4::SaveHead h;
        savePath( name, path, sizeof path );
        const uint64_t t = time_us_64();
        if ( !h4::saveHead( path, h ) || !h4::saveWhole( path ) )
            return false;
        FILINFO is;
        snprintf( file, sizeof file, "%s/%s", MAPS, h.map );
        int tour, number;
        if ( !h4::tourOf( file, tour, number ) && f_stat( file, &is ) != FR_OK ) {
            h4::lastError = "The map of this game is not on the card.";
            return false;
        }
        printf( "h4: %s is whole: %lu ms\n", path, since( t ) );
        snprintf( mapFile, sizeof mapFile, "%s", file );
        journey.clear();
        return mapLoad( path ); /* false: no map is there any more, and the list of them tells why */
    }
    void filesDid( const h4::Files::Did what )
    {
        if ( what == h4::Files::STAYS )
            return;
        press();
        char name[h4::SaveCard::NAME];
        snprintf( name, sizeof name, "%s", files.name() );
        const bool saving = files.saves(), takes = what == h4::Files::TAKES;
        files.close();
        plain();
        const bool ok = !takes || ( saving ? gameKeep( name ) : gameOpen( name ) );
        const char * const why = h4::lastError;
        if ( takes && ok ) {
            snprintf( lastName, sizeof lastName, "%s", name );
            for ( const bool last : { false, true } ) { /* that is no name to propose: it would be written over the next morning */
                char own_[h4::SaveCard::NAME];
                autoName( last, own_ );
                if ( !strcasecmp( own_, name ) )
                    lastName[0] = 0;
            }
        }
        if ( !takes || saving || !ok )
            goesOn( ok ? nullptr : why );
    }
    void realmShow( h4::Realm::Kind kind, int hero = -1 );
    void yardShow( int town_, h4::Yard::Kind kind );
    /* the resources an ally may be given */
    void giveShow()
    {
        for ( int p = 0; p < h4::PLAYERS; ++p )
            if ( world.shares( p ) )
                return dealShow( h4::Deal::GIVE, 0, 0 );
        world.phrase( "kingdom_trade_no_allies.misc", question.text, sizeof question.text );
        tell( "%s", question.text );
    }

    /* ---- the view of the world ---- */
    void atlasShow()
    {
        const uint64_t t = time_us_64();
        const h4::Box on = show.window();
        plain();
        bool is = h3::paletteBegin() && atlas.open( pack, map, world, view, panel, show.x() + ( on.x0 + on.x1 ) / 2, show.y() + ( on.y0 + on.y1 ) / 2, show.level(), h3screen, canvas );
        view.rest();
        panel.close();
        darkens();
        is = is && atlas.frame() && view.wake( GROUNDS, RING );
        if ( !is ) {
            const char * const why = h4::lastError;
            printf( "h4: %s\n", why );
            atlas.close();
            view.rest();
            show.again();
            coloursEnd();
            mapShow( true );
            return tell( "%s", why );
        }
        atlas.all();
        coloursShow();
        printf( "h4: the view of the world after %lu ms, %d signs, palette %.1f dB, PSRAM free %u KB\n", since( t ), atlas.marks(), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    void atlasDid( const h4::Atlas::Did what )
    {
        if ( what == h4::Atlas::STAYS )
            return;
        press();
        atlas.close();
        plain();
        view.rest();
        show.again(); /* the view looked where the view of the world was, at its level and scale */
        if ( mapShow( true ) && world.chosen >= 0 )
            tellArmy();
    }

    /* ---- the others' last turn once more ---- */
    void replayShow()
    {
        if ( !world.replay() )
            return tell( "The others were not seen" );
        turnLevel = show.level(), turnX = show.x(), turnY = show.y();
        world.phrase( "replay_turn", question.text, sizeof question.text );
        tell( "%s", question.text );
        show.say( 0, note );
        othersClock.at( static_cast<uint32_t>( time_us_64() / 1000 ), 0 );
    }
    void replayStep( const uint32_t clock, const bool enough )
    {
        const uint32_t paced = othersClock.at( clock, h4::Habits::pace( std::min<int>( h4::habits.others, h4::Habits::OFF - 1 ), 2 ) );
        if ( enough )
            world.replayEnd();
        if ( !enough && world.replay( paced ) ) {
            if ( world.replayed() >= 0 )
                follow( 1, world.replayed(), world.poseLevel() );
            show.step( h4::habits.moves ? clock : 0, 8000 );
            return;
        }
        show.go( turnX, turnY, turnLevel );
        panelTell();
        if ( world.chosen >= 0 )
            tellArmy();
        else
            tell( "Day %d", world.day );
    }
    void menuDid( const h4::Scroll::Item what )
    {
        press();
        menuClose();
        if ( what == h4::Scroll::MARKET )
            dealShow( h4::Deal::MARKET, 0, 3 );
        else if ( what == h4::Scroll::PUZZLE )
            puzzleShow();
        else if ( what == h4::Scroll::DIG )
            digs();
        else if ( what == h4::Scroll::TRADE )
            giveShow();
        else if ( what == h4::Scroll::WORLD )
            atlasShow();
        else if ( what == h4::Scroll::REPLAY )
            replayShow();
        else if ( what == h4::Scroll::OVERVIEW || what == h4::Scroll::QUESTS )
            realmShow( what == h4::Scroll::QUESTS ? h4::Realm::LOG : h4::Realm::LAND );
        else if ( what == h4::Scroll::INFORMATION || what == h4::Scroll::THIEVES )
            renownShow( what == h4::Scroll::THIEVES ? h4::Renown::GUILD : h4::Renown::SCENARIO );
        else if ( what == h4::Scroll::CARAVANS )
            yardShow( -1, h4::Yard::VIEW );
        else if ( what == h4::Scroll::LOAD || what == h4::Scroll::SAVE )
            filesShow( what == h4::Scroll::SAVE );
        else if ( what == h4::Scroll::SETTINGS )
            optionsShow();
        else if ( what != h4::Scroll::NOTHING )
            ask( what == h4::Scroll::RESTART ? RESTARTING : LEAVING, what );
    }

    /* a window that is smaller than the screen comes: the map or the town stays around it, as the game has it. After another such window the
     * picture kept for that one is there still; over anything else there is black */
    void belowSeen()
    {
        if ( below )
            return;
        if ( ready && !arena && !front.is() && !trail.is() && !begins.is() && !options.is() && !renown.is() && !atlas.is() && !choice.is() && !lesson.is() && !book.is() && !muster.is() && !realm.is() && !smith.is() &&
             !yard.is() && !sheet.is() && !guild.is() && !files.is() )
            belowKeep();
    }

    /* ---- a hero of a new level ---- */
    void choiceShow( const int hero )
    {
        const uint64_t t = time_us_64();
        plain();
        if ( rising < 0 && !inTown ) {
            view.rest();
            panel.close(); /* there is no memory for both */
        }
        rising = hero;
        belowSeen();
        h4::musicTune( "dialogue.level_up" );
        if ( !h3::paletteBegin() || !choice.open( pack, world, hero, h3screen, canvas ) ) {
            printf( "h4: %s\n", h4::lastError );
            choice.close();
            coloursEnd();
            world.ripens( hero ); /* it chooses by itself */
            return choiceDone();
        }
        const uint32_t loaded = since( t );
        darkens();
        choice.all();
        h4::Notice::count( pack, canvas );
        coloursEnd();
        const uint64_t t2 = time_us_64();
        choice.all();
        coloursShow();
        printf( "h4: a new level: %d skills, loaded in %lu ms, all in %lu ms, a picture %lu ms, palette %.1f dB, PSRAM free %u KB\n", choice.many(), loaded, since( t ), since( t2 ), h3::palettePsnr(),
                static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    /* one was chosen: the next hero or level, else what was there before */
    void choiceDid()
    {
        press();
        world.levelUp( rising, choice.chosen(), true );
        choice.close();
        if ( const int next = world.ripe(); next >= 0 )
            return choiceShow( next );
        choiceDone();
    }
    void choiceDone()
    {
        rising = -1;
        plain();
        if ( inTown )
            townPaint();
        else
            mapShow( true );
    }
    /* ---- a school, an altar, a town's university; or creatures that would join before the battle ---- */
    void lessonShow( const int where, const bool joins )
    {
        const uint64_t t = time_us_64();
        plain();
        if ( !inTown ) {
            view.rest();
            panel.close(); /* there is no memory for both */
        }
        belowSeen();
        if ( !h3::paletteBegin() || !( joins ? lesson.open( pack, world, sway, h3screen, canvas ) : lesson.open( pack, world, where, h3screen, canvas ) ) ) {
            const char * const why = h4::lastError;
            printf( "h4: %s\n", why );
            belowFree();
            coloursEnd();
            if ( inTown )
                return townPaint();
            world.answer( 0 );
            if ( world.against() == h4::World::PEACE )
                mapShow( true );
            return tell( "%s", why );
        }
        const uint32_t loaded = since( t );
        darkens();
        lesson.all();
        h4::Notice::count( pack, canvas );
        coloursEnd();
        const uint64_t t2 = time_us_64();
        lesson.all();
        coloursShow();
        printf( "h4: %s: loaded in %lu ms, all in %lu ms, a picture %lu ms, palette %.1f dB, PSRAM free %u KB\n", joins ? "some would join" : "a school", loaded, since( t ), since( t2 ), h3::palettePsnr(),
                static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    void lessonDid( const h4::Lesson::Did what )
    {
        if ( what == h4::Lesson::STAYS )
            return;
        press();
        lesson.close();
        belowFree();
        plain();
        if ( inTown )
            return townPaint();
        if ( what == h4::Lesson::CHARMS || what == h4::Lesson::BRIBES )
            world.sway( sway, what == h4::Lesson::BRIBES );
        if ( world.against() != h4::World::PEACE )
            return; /* now the battle */
        world.answer( 0 );
        mapShow( true );
        if ( world.chosen >= 0 )
            tellArmy();
    }

    /* a shop: a town's smith, or a place's */
    void smithShow( const int where )
    {
        const uint64_t t = time_us_64();
        plain();
        if ( !inTown ) {
            view.rest();
            panel.close();
        }
        if ( !h3::paletteBegin() || !smith.open( pack, world, where, h3screen, canvas ) ) {
            const char * const why = h4::lastError;
            printf( "h4: %s\n", why );
            coloursEnd();
            if ( inTown )
                return townPaint();
            world.answer( 0 );
            mapShow( true );
            return tell( "%s", why );
        }
        darkens();
        smith.all();
        coloursEnd();
        smith.all();
        coloursShow();
        printf( "h4: a shop: %lu ms, palette %.1f dB, PSRAM free %u KB\n", since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    void smithDid( const h4::Smith::Did what )
    {
        if ( what == h4::Smith::STAYS )
            return;
        press();
        smith.close();
        plain();
        if ( inTown )
            return townPaint();
        world.answer( 0 );
        if ( mapShow( true ) && world.chosen >= 0 )
            tellArmy();
    }

    /* the town is there again */
    void yardLeft()
    {
        const int was = yardOver;
        yardOver = -1;
        if ( was >= 0 )
            return townShow( was );
        town.changes();
        townPaint();
    }
    /* a town's caravans or governor; -1: all the caravans, instead of the map */
    void yardShow( const int town_, const h4::Yard::Kind kind )
    {
        const uint64_t t = time_us_64();
        if ( char why[200]; !h4::Yard::may( world, kind, town_, why, sizeof why ) )
            return tell( "%s", why );
        plain();
        if ( !inTown ) {
            view.rest();
            panel.close();
        }
        belowSeen();
        bool is = h3::paletteBegin() && yard.open( pack, world, panel, kind, town_, h3screen, canvas );
        if ( !is && inTown ) { /* beside the largest maps the town gives way */
            town.close();
            yardOver = town_;
            world.lean();
            is = yard.open( pack, world, panel, kind, town_, h3screen, canvas );
        }
        if ( !is ) {
            const char * const why = h4::lastError;
            printf( "h4: %s\n", why );
            coloursEnd();
            if ( inTown )
                return yardLeft();
            mapShow( true );
            return tell( "%s", why );
        }
        darkens();
        yard.all();
        h4::Notice::count( pack, canvas );
        coloursEnd();
        yard.all();
        coloursShow();
        printf( "h4: a window of the caravans, %d: %lu ms, palette %.1f dB, PSRAM free %u KB\n", kind, since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    /* who guards a mine or a pass, when the visit has come to that */
    bool postShow()
    {
        const int site = world.inn;
        world.inn = -1;
        if ( site < 0 )
            return false;
        yardShow( site, h4::Yard::POST );
        return true;
    }
    void yardDid( const h4::Yard::Did what )
    {
        if ( what == h4::Yard::STAYS )
            return;
        press();
        const h4::Yard::Kind of = yard.kind();
        yard.close();
        plain();
        if ( inTown )
            return yardLeft();
        if ( world.chosen < 0 && of == h4::Yard::POST && world.lodger() >= 0 ) /* it has come out of there */
            world.choose( world.lodger() );
        if ( mapShow( true ) && world.chosen >= 0 )
            tellArmy();
    }

    /* what came with it is told on the map, one after another; false: nothing */
    bool tidingShow()
    {
        if ( !world.tidings( question ) )
            return false;
        question.x = static_cast<int16_t>( mapX( mapMiddle() ) );
        question.y = static_cast<int16_t>( mapY( SCREEN_H / 2 ) );
        if ( !noticeOpen( question ) ) {
            tell( "%s", h4::lastError );
            return true;
        }
        asking = TIDING;
        show.over( &notice );
        if ( question.tune )
            h4::musicTune( question.tune );
        paintOver( notice.box() );
        return true;
    }

    /* the computer's players have their turns; first: those before the person on the first day */
    void turns( const bool first )
    {
        turnFrom = time_us_64();
        turnWorst = turnFought = 0;
        turnLevel = show.level(), turnX = show.x(), turnY = show.y();
        world.yield( first );
    }
    /* once in the loop */
    void turnStep( const uint32_t clock )
    {
        const uint64_t from = time_us_64();
        const uint32_t paced = othersClock.at( clock, h4::Habits::pace( h4::habits.others, 2 ) );
        h4::World::Turn is;
        do {
            const uint64_t t = time_us_64();
            is = world.rival( paced );
            turnWorst = std::max( turnWorst, since( t ) );
        } while ( is == h4::World::THINKS && since( from ) < 20 );
        if ( is == h4::World::WALKS && world.chosen >= 0 ) {
            const h4::Spot & at = world.army( world.chosen ).at;
            if ( world.fog().at( at.row, at.column, at.level ) == h4::Fog::SEEN )
                follow( 1 );
        }
        if ( is != h4::World::DONE ) {
            show.step( h4::habits.moves ? clock : 0, is == h4::World::WALKS ? 8000 : 2000 );
            return;
        }
        pack.sync(); /* what was unpacked meanwhile */
        const bool other = world.eye != looker && world.ending == h4::World::GOES_ON;
        show.hide( other );
        show.go( turnX, turnY, turnLevel );
        printf( "h4: day %d: the others took %lu ms, the longest step %lu, battles with the person %lu; %u battles, %u towns, %u visits, %u buildings, %u heroes; PSRAM free %u KB\n", world.day, since( turnFrom ), turnWorst, turnFought,
                static_cast<unsigned>( world.tale.battles ), static_cast<unsigned>( world.tale.towns ), static_cast<unsigned>( world.tale.visits ), static_cast<unsigned>( world.tale.buildings ), static_cast<unsigned>( world.tale.heroes ),
                static_cast<unsigned>( frank_psram_free() / 1024 ) );
        panelTell();
        if ( bare )
            tellPurse();
        if ( world.chosen >= 0 )
            tellArmy();
        else
            tell( "Day %d", world.day );
        if ( ( world.day > 1 || journey.is() ) && world.ending == h4::World::GOES_ON ) /* not at once: that would push out what one may still want */
            autosave();
        if ( !other || !seats() )
            morning();
    }

    /* nothing is left of the game */
    void shut( const bool keeps ) /* keeps: the screen, till there is something else */
    {
        begins.close();
        front.close();
        trail.close();
        options.close();
        atlas.close();
        files.close();
        asking = NO;
        taken = -1;
        owed = false;
        menu.close();
        deal.close();
        choice.close();
        sheet.close();
        belowFree();
        muster.close();
        realm.close();
        renown.close();
        leafs = false;
        smith.close();
        yard.close();
        yardOver = -1;
        miring = -1;
        gated = false;
        rising = -1;
        town.close();
        notice.close();
        panel.close();
        view.close();
        world.close();
        map.close();
        show.over( nullptr );
        ready = inTown = false;
        if ( !keeps )
            plain();
    }
    bool prepares();
    bool mapLoad( const char * const saved )
    {
        shut( true );
        say( "%s", mapFile + strlen( MAPS ) + 1 );
        if ( !pack.room( 64u << 20 ) ) { /* the windows' pictures went with the others: they are made again while no map takes the memory they need */
            say( "the file of the pictures was full: it is made anew" );
            loads( h4::Loading::MENU, "The pictures are unpacked again.." );
            if ( !prepares() ) {
                loadFails();
                return false;
            }
        }
        int which = static_cast<int>( time_us_32() / 1024 % h4::Loading::PICTURES );
        if ( static h4::MapHead head H3_COLD; strchr( mapFile, '*' ) && head.open( mapFile, &mapWords ) ) /* a campaign's map has its own */
            if ( const int is = h4::Loading::of( mapWords.scene[0].picture ); is >= 0 )
                which = is;
        loads( which );
        uint64_t t = time_us_64();
        if ( !map.open( mapFile ) ) {
            loadFails();
            return false;
        }
        char size[40];
        snprintf( size, sizeof size, "%d x %d%s", map.size, map.size, map.levels > 1 ? ", two levels" : "" );
        loading.words( map.name, size );
        loading.part( 0, 15 );
        loading.step( 1, 1 );
        loading.part( 25, 85 );
        say( "%s: %dx%d, levels %d, %lu ms", map.name, map.size, map.size, map.levels, since( t ) );
        t = time_us_64();
        pack.made = 0;
        if ( !h3::paletteBegin() || !world.open( map, store, map.seed, world.setup ) || ( saved && !h4::gameLoad( saved, map, world ) ) || !h4::TownScreen::grounds( pack, world, map ) || !view.open( pack, map, bar ) || !world.dress( pack, view ) || !panel.open( pack, map, view, world ) || !view.wake( GROUNDS, RING ) ) {
            loadFails();
            return false;
        }
        say( "%lu pictures, %lu of them unpacked now: %lu ms", map.models, pack.made, since( t ) );
        say( "%d armies, %d grounds at once, missing %lu", world.armies(), view.grounds(), world.missing );
        say( "PSRAM free %u KB, the file %lu MB", static_cast<unsigned>( frank_psram_free() / 1024 ), pack.used() >> 20 );
        show.open( view, map, h3screen, canvas );
        show.letters( &font );
        show.frame( bare ? nullptr : &panel );
        ready = true;
        t = time_us_64();
        loading.part( 85, 100 );
        view.count();
        loading.step( 1, 2 );
        h4::Notice::count( pack, canvas );
        h4::Scroll::count( pack, canvas );
        panel.count( canvas );
        loading.step( 1, 1 );
        coloursEnd();
        const uint32_t colours = since( t );
        darkens();
        loading.close();
        t = time_us_64();
        show.go( map.size * 16 - SCREEN_W / 2, map.size * 8 - SCREEN_H / 2, 0 );
        const uint32_t first = since( t );
        t = time_us_64();
        show.all();
        printf( "h4: palette %lu ms, %.1f dB; the first picture %lu ms, again %lu ms, missing %lu\n", colours, h3::palettePsnr(), first, since( t ), view.missing );
        choose( saved && world.chosen >= 0 ? world.chosen : world.nextArmy( -1 ) );
        if ( world.chosen < 0 ) /* nobody to follow: a town of the person's, and not the middle of the map, which may be dark */
            for ( int i = 0; i < world.towns(); ++i )
                if ( const h4::Thing & at = world.where( world.town( i ) ); at.owner == world.me ) {
                    const h4::Box on = show.window();
                    show.go( map.x( at.row, at.column ) - ( on.x1 - on.x0 ) / 2, map.y( at.row, at.column ) - ( on.y1 - on.y0 ) / 2, at.level );
                    break;
                }
        coloursShow();
        looker = static_cast<uint8_t>( world.setup.persons ? 255 : world.eye );
        show.hide( false );
        if ( !saved )
            turns( true );
        else if ( world.eye != looker )
            seats();
        return true;
    }

    /* is it a town of the player's: which of World's, else -1 */
    int ownTown( const h4::Thing * const t )
    {
        return t && ( t->kind == h4::A_TOWN || t->kind == h4::ANY_TOWN ) && t->owner == world.me ? world.townOf( *t ) : -1;
    }

    void townShow( const int which )
    {
        belowFree();
        plain();
        view.rest();
        panel.close(); /* there is no memory for both */
        town.close();
        const uint64_t t = time_us_64();
        const char * const name = world.town( which ).name;
        printf( "h4: %s\n", name );
        bool is = h3::paletteBegin() && town.open( pack, world, panel, which, h3screen, canvas );
        if ( !is ) { /* the largest maps, after some weeks */
            world.lean();
            is = town.open( pack, world, panel, which, h3screen, canvas );
        }
        if ( !is ) {
            say( "%s", h4::lastError );
            sleep_ms( 3000 );
            town.close();
            mapShow( true );
            return;
        }
        inTown = true;
        const uint32_t loaded = since( t );
        darkens();
        town.all();
        coloursEnd();
        const uint64_t t2 = time_us_64();
        town.all();
        printf( "h4: town %s: loaded in %lu ms, a picture %lu ms, palette %.1f dB, PSRAM free %u KB\n", name, loaded, since( t2 ), h3::palettePsnr(),
                static_cast<unsigned>( frank_psram_free() / 1024 ) );
        coloursShow();
        town.greets();
    }

    void townLeave()
    {
        const int gate = world.gateOf( town.town() );
        plain();
        town.close();
        pack.sync();
        if ( world.chosen < 0 ? gate >= 0 : !world.army( world.chosen ).there || world.army( world.chosen ).empty() ) /* it went into the garrison: and if nobody is chosen any more, who stands at the gate now is */
            world.choose( gate );
        if ( mapShow( true ) && world.chosen >= 0 ) {
            panel.reveal( world.chosen );
            if ( gated )
                follow( 0 );
        }
        gated = false;
    }

    /* ---- battles ---- */
    void pointerShow( const int which )
    {
        static_assert( 2 * sizeof( PointerShape ) <= h4::View::SPARE );
        PointerShape * const shapes = reinterpret_cast<PointerShape *>( h4::View::spare() ); /* the map is at rest, and there is nothing free of our own */
        static uint8_t now;
        now ^= 1; /* the other one, for this one may just be drawn */
        PointerShape & s = shapes[now];
        int w = 0, h = 0, x = 0, y = 0;
        static_assert( PointerShape::NONE == 255 && PointerShape::W == PointerShape::H );
        if ( !arena->pointerRead( which, s.px[0], PointerShape::W, w, h, x, y ) )
            return screenPointerShape( nullptr );
        s.w = static_cast<uint8_t>( w );
        s.h = static_cast<uint8_t>( h );
        s.x = static_cast<uint8_t>( x );
        s.y = static_cast<uint8_t>( y );
        screenPointerShape( &s );
    }

    /* its colours are counted from what is there now */
    void battlePaint()
    {
        darkens();
        arena->all();
        coloursEnd();
        arena->all();
        coloursShow();
        pointerShow( arena->pointer() );
    }

    void battleShow()
    {
        belowFree();
        plain();
        const uint64_t t = time_us_64();
        h4::World::Host h[2];
        h4::Arena::Foe foe[2];
        h4::Spot at;
        bool sea = false;
        void * const room = h3::bigAlloc( sizeof( h4::Arena ) );
        bool ok = world.hosts( h, at, sea ) && room;
        for ( int k = 0; k < 2; ++k ) {
            memcpy( foe[k].army.stack, h[k].stack, sizeof h[k].stack );
            foe[k].army.luck = h[k].luck;
            foe[k].army.morale = h[k].morale;
            foe[k].army.form = h[k].form;
            foe[k].player = h[k].player;
            foe[k].mine = world.human( h[k].player );
            foe[k].army.drawn = k;
            foe[k].walls = h[k].walls;
            foe[k].kind = h[k].kind;
        }
        printf( "h4: the armies come to the field\n" );
        panel.close(); /* there is no memory for both */
        arena = room ? new ( room ) h4::Arena : nullptr;
        own.made = 0;
        if ( !own.room( 32u << 20 ) )
            printf( "h4: the figures' file was full: it is made anew\n" );
        ok = ok && h3::paletteBegin() && arena->open( own, pack, view, map, world, foe[0], foe[1], at, sea, static_cast<uint32_t>( time_us_64() ) | 1, h3screen, canvas );
        if ( !ok ) {
            say( "%s", h4::lastError );
            sleep_ms( 3000 );
            h3::bigFree( room );
            arena = nullptr;
            world.spare();
            view.rest();
            mapShow( true );
            return;
        }
        isOver = false;
        fightSong = static_cast<uint32_t>( time_us_64() >> 8 );
        battleFrames = battleMs = battleWorst = 0;
        const uint32_t loaded = since( t );
        if ( h4::habits.quick || world.hasty() ) { /* only how it ends */
            printf( "h4: the battle is fought\n" );
            while ( arena->battle().over() == h4::Battle::GOES_ON ) {
                arena->rush();
                h3::alive();
                screenAlive();
                h4::soundFeed();
            }
            coloursEnd();
            return;
        }
        arena->count();
        battlePaint();
        printf( "h4: a battle: loaded in %lu ms, %lu pictures unpacked, %lu missing, palette %.1f dB, PSRAM free %u KB\n", loaded, own.made, arena->missing, h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }

    void battleLeave()
    {
        const h4::World::Outcome o = arena->battle().outcome();
        const bool town_ = world.against() == h4::World::A_CASTLE;
        printf( "h4: the battle is over: won %d, fled %d, %d turns, the computer's longest thought %lu ms\n", o.won, o.fled, arena->battle().turn(), arena->slowest );
        plain();
        arena->close();
        arena->~Arena();
        h3::bigFree( arena );
        arena = nullptr;
        own.sync();
        pack.sync();
        world.fought( o );
        if ( !mapShow( true ) || world.turning() )
            return;
        if ( world.chosen >= 0 )
            follow( 0 );
        const h4::Thing * const t = town_ ? world.thingAt( world.entered ) : nullptr;
        taken = world.say->kind == h4::Say::TELLS ? ownTown( t ) : -1;
        owed = true; /* first who rose, who is in prison and what was taken; then what the place says ("you have captured"), as the game has them */
    }

    /* ---- spells on the map ---- */
    void sheetShow( const int army ) /* -1: on whom the spell is cast */
    {
        const uint64_t t = time_us_64();
        plain();
        view.rest();
        panel.close();
        belowKeep(); /* the grounds have given back what they had */
        if ( !h3::paletteBegin() || !( army < 0 ? sheet.open( pack, world, casting, h3screen, canvas ) : sheet.look( pack, world, army, h3screen, canvas ) ) ) {
            const char * const why = h4::lastError;
            printf( "h4: %s\n", why );
            belowFree();
            coloursEnd();
            mapShow( true );
            return tell( "%s", why );
        }
        darkens();
        sheet.all();
        coloursEnd();
        sheet.all();
        coloursShow();
        printf( "h4: a window about %s: %lu ms, palette %.1f dB, PSRAM free %u KB\n", army < 0 ? "whom to heal" : "an army", since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    /* the map is not awake when it comes here */
    void castNow( const int whom )
    {
        const h4::World::Cast is = world.cast( reader, casting, whom );
        printf( "h4: %s is cast: %d\n", world.spell( casting ).name, is );
        if ( is == h4::World::WHOM )
            return sheetShow( -1 );
        if ( is == h4::World::GATED ) {
            gated = true;
            return townShow( world.gate );
        }
        if ( !mapShow( true ) )
            return;
        if ( is == h4::World::WHERE ) {
            miring = reader;
            return;
        }
        hear();
    }
    /* the army's window; other: one of the same player's that it came to, slot: who is looked at, -1 */
    void musterShow( const int army, const int other = -1, const int slot = -1 )
    {
        const uint64_t t = time_us_64();
        plain();
        view.rest();
        panel.close();
        world.lean( h4::Muster::WANTS );
        if ( !h3::paletteBegin() || !muster.open( pack, world, army, other, slot, h3screen, canvas ) ) {
            const char * const why = h4::lastError;
            printf( "h4: %s\n", why );
            coloursEnd();
            mapShow( true );
            return tell( "%s", why );
        }
        darkens();
        muster.all();
        coloursEnd();
        muster.all();
        coloursShow();
        printf( "h4: an army's window: %lu ms, palette %.1f dB, PSRAM free %u KB\n", since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    bool bookShow( int hero, const h4::Stack & of = { h4::NONE, 0 } );
    void musterDid( const h4::Muster::Did what )
    {
        if ( what == h4::Muster::STAYS )
            return;
        press();
        const bool reads = what == h4::Muster::READS;
        const int hero = reads ? muster.whom() : -1;
        const h4::Stack of = muster.who();
        muster.close();
        if ( reads && bookShow( hero, of ) )
            return;
        plain();
        if ( mapShow( true ) && world.chosen >= 0 ) {
            panel.reveal( world.chosen );
            tellArmy();
        }
    }
    /* the quest log or the kingdom */
    void realmShow( const h4::Realm::Kind kind, const int hero )
    {
        const uint64_t t = time_us_64();
        plain();
        view.rest();
        panel.close();
        belowSeen();
        if ( !h3::paletteBegin() || !realm.open( pack, world, panel, kind, h3screen, canvas, hero ) ) {
            const char * const why = h4::lastError;
            printf( "h4: %s\n", why );
            coloursEnd();
            mapShow( true );
            return tell( "%s", why );
        }
        darkens();
        realm.all();
        coloursEnd();
        realm.all();
        coloursShow();
        if ( hero < 0 )
            h4::musicTune( kind == h4::Realm::LOG ? "dialogue.quest" : "dialogue.kingdom_overview" );
        printf( "h4: %s: %d rows, %lu ms, palette %.1f dB, PSRAM free %u KB\n", kind == h4::Realm::LOG ? "the quest log" : "the kingdom", realm.listed(), since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    void realmDid( const h4::Realm::Did what )
    {
        if ( what == h4::Realm::STAYS )
            return;
        press();
        const h4::Spot to = realm.where();
        const int town_ = what == h4::Realm::ENTERS ? realm.town() : -1, army = what == h4::Realm::LEADS ? realm.army() : -1, hero = what == h4::Realm::READS ? realm.hero() : -1;
        realm.close();
        if ( hero >= 0 ) {
            leafs = true;
            if ( bookShow( hero ) )
                return;
            leafs = false;
        }
        plain();
        if ( town_ >= 0 )
            return townShow( town_ );
        if ( !mapShow( true ) )
            return;
        if ( army >= 0 )
            return choose( army );
        if ( to.column >= 0 ) { /* what was looked at last is in the middle */
            const h4::Box on = show.window();
            show.go( map.x( to.row, to.column ) - ( on.x1 - on.x0 ) / 2, map.y( to.row, to.column ) - ( on.y1 - on.y0 ) / 2, to.level );
        }
    }
    /* ---- how one stands, and the best of all ---- */
    void annalsRead()
    {
        if ( annals.sign == h4::Annals::SIGN )
            return;
        static FIL f FRANK_PSRAM_BSS;
        char path[80];
        snprintf( path, sizeof path, "%s/best.bin", FILES );
        UINT n = 0;
        if ( f_open( &f, path, FA_READ ) == FR_OK ) {
            f_read( &f, &annals, sizeof annals, &n );
            f_close( &f );
        }
        if ( n != sizeof annals || !annals.good() )
            annals.first( world );
    }
    void annalsKeep()
    {
        static FIL f FRANK_PSRAM_BSS;
        char part[80], path[80];
        snprintf( part, sizeof part, "%s/best.new", FILES );
        snprintf( path, sizeof path, "%s/best.bin", FILES );
        f_mkdir( OWN );
        f_mkdir( FILES );
        UINT n = 0;
        bool ok = f_open( &f, part, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
        if ( ok ) {
            ok = f_write( &f, &annals, sizeof annals, &n ) == FR_OK && n == sizeof annals;
            ok = f_close( &f ) == FR_OK && ok;
        }
        if ( ok ) {
            f_unlink( path );
            ok = f_rename( part, path ) == FR_OK;
        }
        printf( "h4: the best games: %s\n", ok ? "written" : "the card does not take them" );
    }
    void renownShow( const h4::Renown::Kind kind, const int line, const bool campaigns )
    {
        const uint64_t t = time_us_64();
        const bool game = kind == h4::Renown::SCENARIO || kind == h4::Renown::GUILD;
        plain();
        if ( ready ) {
            notice.close();
            show.over( nullptr );
            view.rest();
            panel.close();
        }
        else {
            front.close();
            trail.close();
        }
        if ( !game )
            annalsRead();
        static h4::MapHead head H3_COLD;
        if ( kind == h4::Renown::SCENARIO && !head.open( mapFile, &mapWords ) )
            memset( static_cast<void *>( &mapWords ), 0, sizeof mapWords );
        belowSeen();
        if ( !h3::paletteBegin() || !renown.open( pack, world, kind, { &map, &mapWords, &annals, line, campaigns }, h3screen, canvas ) ) {
            const char * const why = h4::lastError;
            printf( "h4: %s\n", why );
            renown.close();
            coloursEnd();
            if ( !game )
                return frontShow();
            mapShow( true );
            return tell( "%s", why );
        }
        darkens();
        renown.all();
        coloursEnd();
        renown.all();
        coloursShow();
        if ( kind == h4::Renown::GUILD )
            h4::musicTune( "dialogue.thieves_guild" );
        printf( "h4: window %d of how one stands: %lu ms, palette %.1f dB, PSRAM free %u KB\n", kind, since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
        if ( kind == h4::Renown::SCORE )
            printf( "h4: the game was worth %ld on day %d\n", static_cast<long>( renown.score().all ), world.day );
    }
    void renownDid( const h4::Renown::Did what )
    {
        if ( what == h4::Renown::STAYS )
            return;
        press();
        if ( what == h4::Renown::KEEPS )
            return annalsKeep();
        const h4::Renown::Kind kind = renown.kind();
        static const char * const COLOUR[h4::PLAYERS] = { "Red", "Blue", "Green", "Orange", "Purple", "Teal" };
        if ( const int named = renown.named(); named >= 0 ) {
            annals.names( named, true, renown.name()[0] ? renown.name() : COLOUR[world.eye % h4::PLAYERS] );
            annalsKeep();
        }
        int line = -1;
        if ( kind == h4::Renown::SCORE && !world.cheated ) {
            line = annals.put( map.name, renown.name()[0] ? renown.name() : COLOUR[world.eye % h4::PLAYERS], static_cast<int>( renown.score().all ), static_cast<int>( renown.score().days ) );
            if ( line >= 0 )
                annalsKeep();
        }
        renown.close();
        plain();
        if ( line >= 0 )
            return renownShow( h4::Renown::TABLE, line );
        if ( kind == h4::Renown::SCENARIO || kind == h4::Renown::GUILD )
            mapShow( true );
        else
            frontShow();
    }
    void sheetDid( const h4::Sheet::Did what )
    {
        if ( what == h4::Sheet::STAYS )
            return;
        const int whom = what == h4::Sheet::CHOSEN ? sheet.whom() : -1, about = what == h4::Sheet::OPENS ? sheet.about() : -1;
        sheet.close();
        belowFree();
        plain();
        if ( h4::World::Force f; about >= 0 && world.force( about, f ) )
            return f.on ? townShow( world.townOf( *f.on ) ) : musterShow( about );
        if ( whom >= 0 )
            castNow( whom );
        else
            mapShow( true );
    }
    /* what the pointer is on; held: the right button is, and what has a window of its own there tells it itself */
    bool hintText( const int px, const int py, const bool held, char * const to, const uint32_t room )
    {
        to[0] = 0;
        const bool own = trail.is() || begins.is() || renown.is() || realm.is() || smith.is() || yard.is() || files.is() || choice.is() || lesson.is() || notice.is();
        bool hero = false;
        if ( const int k = notice.spoil( px, py, hero ); k >= 0 ) { /* what was won: an artifact, or the hero who may have it */
            if ( !hero )
                world.tellRelic( k, held, to, room );
            else if ( !held )
                snprintf( to, room, "%s", world.hero( k ).name );
            return to[0];
        }
        if ( front.is() || own || options.is() || menu.is() || atlas.is() )
            return h4::tell( store,
                             notice.is()   ? notice.tip( px, py )
                             : files.is()  ? files.tip( px, py )
                             : options.is() ? options.tip( px, py )
                             : choice.is() ? choice.tip( px, py )
                             : lesson.is() ? lesson.tip( px, py )
                             : trail.is()  ? trail.tip( px, py )
                             : begins.is() ? begins.tip( px, py )
                             : renown.is() ? renown.tip( px, py )
                             : front.is()  ? front.tip( px, py )
                             : menu.is()   ? menu.tip( px, py )
                             : atlas.is()  ? atlas.tip( px, py )
                             : realm.is()  ? realm.tip( px, py )
                             : smith.is()  ? smith.tip( px, py )
                                           : yard.tip( px, py ),
                             held, to, room );
        if ( !ready )
            return false;
        if ( sheet.is() )
            sheet.hint( px, py, held, to, room );
        else if ( book.is() )
            book.hint( px, py, held, to, room );
        else if ( muster.is() )
            muster.hint( px, py, held, to, room );
        else if ( guild.is() )
            guild.hint( px, py, held, to, room );
        else if ( deal.is() )
            deal.hint( px, py, held, to, room );
        else if ( arena )
            arena->hint( px, py, held, to, room );
        else if ( world.turning() || world.replaying() || world.walking() || miring >= 0 )
            return false;
        else if ( inTown )
            town.hint( px, py, held, to, room );
        else if ( !bare && panel.at( px, py ).hit != h4::Panel::THE_MAP )
            panel.hint( px, py, held, to, room );
        else {
            const int x = mapX( px ), y = mapY( py );
            int actor = -1;
            const h4::Thing * const on = view.under( x, y, &actor );
            const int army = actor >= 0 && view.actor( actor ).about < world.armies() ? view.actor( actor ).about : -1;
            h4::Spot at;
            const bool aims = world.aim( x, y, show.level(), at );
            uint32_t past = 0; /* the row and the column before it, when the player wants them */
            if ( aims && !held && h4::habits.places && world.fog().at( at.row, at.column, at.level ) != h4::Fog::DARK )
                past = world.tellSpot( at, to, room );
            char * const name = to + past;
            if ( army >= 0 ) {
                if ( !held )
                    world.nameOf( world.army( army ), name, room - past );
                return name[0];
            }
            if ( on && held && world.heldAt( *on ) >= 0 )
                return false;
            if ( on )
                world.tellThing( *on, held, name, room - past );
            if ( !name[0] && aims )
                world.tellGround( at, held, name, room - past );
        }
        return to[0];
    }
    void hintTend( const int px, const int py, const uint32_t clock )
    {
        const bool acts = input.click || input.held || input.wheel || input.keyCount || input.arrows;
        if ( hint.is() && ( acts || ( hint.held() ? !input.asks : input.moved || input.ask || input.asks ) ) )
            hint.close();
        if ( input.moved || acts || input.asks )
            restsSince = clock;
        if ( hint.is() || acts || ( !input.ask && static_cast<int32_t>( clock - restsSince ) < static_cast<int32_t>( h4::Hint::RESTS ) ) )
            return;
        restsSince = clock + ( 1u << 30 ); /* once for each rest */
        char s[1000];
        if ( !hintText( px, py, input.ask, s, sizeof s ) )
            return;
        bool is;
        while ( !( is = hint.open( font, s, px, py, h3screen, canvas, input.ask ? &pack : nullptr ) ) && ( notice.is() || deal.is() ) && view.yield( 1 ) ) /* it gets it back with that window */
            ;
        if ( is )
            input.ask = false;
        else if ( input.ask )
            printf( "h4: no hint: %s, PSRAM free %u KB\n", h4::lastError, static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    /* while an army is looked for; true: the click was for that */
    bool mireAt( const int army, const bool click, const bool ask )
    {
        if ( miring < 0 )
            return false;
        const bool is = !world.walking() && world.mires( miring, army );
        noteTill = static_cast<uint32_t>( time_us_64() / 1000 ) + 1000;
        char name[40];
        if ( is )
            world.nameOf( world.army( army ), name, sizeof name );
        pointerSet( is ? h4::Pointers::CASTS : h4::Pointers::ARROW, 0 );
        snprintf( note, sizeof note, "%s: %s", world.spell( casting ).name, is ? name : "choose an army near you, or press the right button" );
        if ( ask || ( click && is ) ) {
            if ( !ask ) {
                const bool some = world.mire( miring, army );
                printf( "h4: %s in the mire: %d\n", name, some );
            }
            miring = -1;
            noteTill = static_cast<uint32_t>( time_us_64() / 1000 );
        }
        return click || ask;
    }

    /* the book of who acts, or of a hero on the map */
    bool bookShow( const int hero, const h4::Stack & of )
    {
        reader = hero;
        const uint64_t t = time_us_64();
        if ( arena )
            screenPointerShape( nullptr );
        else {
            plain();
            view.rest();
            panel.close();
        }
        if ( !h3::paletteBegin() || !book.open( pack, world, arena ? &arena->battle() : nullptr, hero, h3screen, canvas, of ) ) {
            printf( "h4: %s\n", h4::lastError );
            book.close();
            coloursEnd();
            return false;
        }
        const uint32_t loaded = since( t );
        darkens();
        book.all();
        coloursEnd();
        const uint64_t t2 = time_us_64();
        book.all();
        const uint32_t drawn = since( t2 );
        coloursShow();
        if ( arena )
            pointerShow( 0 );
        printf( "h4: the book: %d spells, loaded in %lu ms, all in %lu ms, a picture %lu ms, palette %.1f dB, PSRAM free %u KB\n", book.entries(), loaded, since( t ), drawn, h3::palettePsnr(),
                static_cast<unsigned>( frank_psram_free() / 1024 ) );
        return true;
    }
    /* the battle or the map again */
    void bookDid( const h4::Book::Click what )
    {
        if ( what == h4::Book::STAYS )
            return;
        press();
        const uint64_t t = time_us_64();
        const int spell = what == h4::Book::CASTS ? book.chosen() : -1, how = book.how();
        book.close();
        if ( leafs ) {
            leafs = false;
            return realmShow( h4::Realm::HEROES_, reader );
        }
        if ( !arena ) {
            plain();
            if ( spell >= 0 ) {
                casting = spell;
                world.with = static_cast<uint8_t>( how == h4::Battle::A_BOTTLE ? 2 : 1 );
                return castNow( -1 );
            }
            mapShow( true );
            return;
        }
        h3::paletteBegin();
        arena->count();
        battlePaint();
        printf( "h4: the battle again after %lu ms, the spell %d\n", since( t ), spell );
        arena->choose( spell, how );
    }

    /* once in the loop */
    void battleStep( const int px, const int py, const uint32_t clock, const bool click, const bool ask, const int wheel )
    {
        if ( isOver )
            arena->film( static_cast<uint32_t>( time_us_64() / 1000 ) );
        const int was = arena->pointer();
        arena->point( px, py );
        if ( click )
            arena->click( px, py );
        else if ( ask )
            arena->ask( px, py );
        if ( wheel )
            arena->wheel( wheel );
        const uint64_t t = time_us_64();
        const bool goes = isOver || arena->step( fightClock.at( clock, h4::Habits::pace( h4::habits.fight, 1 ), 60 ) );
        const uint32_t us = static_cast<uint32_t>( time_us_64() - t );
        battleMs += us / 1000;
        battleWorst = std::max( battleWorst, us / 1000 );
        ++battleFrames;
        if ( !goes ) {
            isOver = true;
            if ( !h3::paletteBegin() || !arena->results() ) {
                printf( "h4: %s\n", h4::lastError );
                coloursEnd();
                return battleLeave();
            }
            battlePaint();
            printf( "h4: %lu pictures of the battle, %.1f ms each, the worst %lu; the results after %lu ms\n", battleFrames, static_cast<double>( battleMs ) / battleFrames, battleWorst, since( t ) );
            return;
        }
        if ( arena->leaves() )
            return battleLeave();
        if ( arena->sets() )
            return optionsShow();
        if ( arena->opens() ) {
            if ( !bookShow( -1 ) ) {
                h3::paletteBegin();
                arena->count();
                battlePaint();
            }
            return;
        }
        if ( arena->pointer() != was )
            pointerShow( arena->pointer() );
    }

    /* a town in its colours, or the guild's book over it */
    void townPaint()
    {
        belowFree();
        const auto all = []() { guild.is() ? guild.all() : town.all(); };
        const bool counts = h3::paletteBegin();
        darkens();
        if ( counts )
            all();
        coloursEnd();
        all();
        coloursShow();
    }
    void guildClose()
    {
        guild.close();
        townPaint();
    }

    void townDid( const h4::TownScreen::Click what )
    {
        if ( town.sells() )
            return smithShow( town.town() );
        if ( const int kind = town.yards(); kind >= 0 )
            return yardShow( town.town(), static_cast<h4::Yard::Kind>( kind ) );
        if ( town.learns() )
            return lessonShow( town.town(), false );
        if ( town.reads() ) {
            const uint64_t t = time_us_64();
            if ( !guild.open( pack, world, town.town(), h3screen, canvas ) ) {
                printf( "h4: %s\n", h4::lastError );
                return;
            }
            townPaint();
            printf( "h4: the guild: %d spells, %lu ms, palette %.1f dB, PSRAM free %u KB\n", guild.spells(), since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
            return;
        }
        if ( what != h4::TownScreen::STAYS )
            press();
        if ( what == h4::TownScreen::LEAVES )
            townLeave();
        else if ( what == h4::TownScreen::ELSEWHERE )
            townShow( town.other() );
    }

    /* what is heard where one is: the music, and what lies around the army */
    void listen()
    {
        static uint32_t heard;
        h4::soundFeed();
        if ( const uint32_t t = static_cast<uint32_t>( time_us_64() / 1000 ); t - heard >= 60 )
            heard = t;
        else
            return;
        if ( !ready )
            return h4::musicPlay( "main_menu" );
        h4::Around near[h4::MOST_AROUND];
        const bool onMap = !arena && !inTown && !world.turning();
        h4::soundAround( near, onMap ? world.around( near, h4::MOST_AROUND ) : 0 );
        if ( arena )
            return isOver ? h4::musicPlay( nullptr ) : h4::musicBattle( fightSong );
        if ( inTown ) {
            static const char * const SONG[h4::TOWNS] = { "town.life", "town.order", "town.death", "town.chaos", "town.nature", "town.might" };
            return h4::musicPlay( SONG[world.town( town.town() ).type % h4::TOWNS] );
        }
        if ( world.turning() )
            return h4::musicPlay( "end_turn" );
        if ( world.chosen >= 0 ) {
            const h4::Spot & at = world.army( world.chosen ).at;
            if ( const h4::Cell * const c = map.cell( at.row, at.column, at.level ) )
                h4::musicGround( c->ground & 31 );
        }
    }

    /* scrolled as a hand does it, and what it costs */
    void measure()
    {
        const int x0 = show.x(), y0 = show.y(), level = show.level();
        static const struct
        {
            const char * name;
            int dx, dy;
        } ways[4] = { { "right 16", 16, 0 }, { "down 16", 0, 16 }, { "aslant 16, 8", 16, 8 }, { "standing", 0, 0 } };
        char lines[8][54];
        int n = 0;
        for ( const auto & w : ways ) {
            int dx = w.dx, dy = w.dy;
            uint64_t go = 0, step = 0;
            uint32_t worst = 0, frames = 0;
            const uint32_t reads = view.ring().reads + view.loads, bytes = view.ring().readBytes + view.loadedBytes;
            const uint64_t from = time_us_64();
            while ( frames < 200 && time_us_64() - from < 12000000 ) {
                const int x = show.x(), y = show.y();
                uint64_t t = time_us_64();
                show.go( x + dx, y + dy, level );
                const uint32_t us = static_cast<uint32_t>( time_us_64() - t );
                go += us;
                worst = std::max( worst, us );
                if ( dx && show.x() == x )
                    dx = -dx;
                if ( dy && show.y() == y )
                    dy = -dy;
                t = time_us_64();
                show.step( static_cast<uint32_t>( t / 1000 ), 8000 );
                step += time_us_64() - t;
                ++frames;
                h3::alive();
                screenAlive();
            }
            snprintf( lines[n++], sizeof lines[0], "%s: %.1f ms, worst %.0f; moving %.1f", w.name, go / 1000.0 / frames, worst / 1000.0, step / 1000.0 / frames );
            snprintf( lines[n++], sizeof lines[0], "  from the card %.1f reads, %.1f KB a frame", static_cast<double>( view.ring().reads + view.loads - reads ) / frames,
                      ( view.ring().readBytes + view.loadedBytes - bytes ) / 1024.0 / frames );
        }
        plain();
        say( "%s %s, %lu MHz: %s", FW_VERSION, FW_BOARD, clock_get_hz( clk_sys ) / 1000000, map.name );
        for ( int i = 0; i < n; ++i )
            say( "%s", lines[i] );
        const uint64_t t = time_us_64();
        while ( time_us_64() - t < 15000000 ) {
            inputPoll( false );
            if ( input.click || input.keyCount )
                break;
            h3::alive();
            screenAlive();
            sleep_ms( 5 );
        }
        show.go( x0, y0, level );
        mapShow( false );
        printf( "h4: DONE\n" );
    }

    /* ---- before a game: the list of the maps, who plays and how hard it is ---- */
    int listMaps( const char * const folder, h4::MapCard * const to, const int most )
    {
        static FFDIR d H3_COLD;
        static FILINFO i H3_COLD;
        int n = 0;
        if ( f_opendir( &d, folder ) != FR_OK )
            return 0;
        while ( n < most && f_readdir( &d, &i ) == FR_OK && i.fname[0] ) {
            const size_t len = strlen( i.fname );
            const bool folder_ = i.fattrib & AM_DIR;
            if ( i.fname[0] == '.' || len >= sizeof to->file || ( !folder_ && ( len < 5 || strcasecmp( i.fname + len - 4, ".h4c" ) ) ) )
                continue;
            to[n] = {};
            memcpy( to[n].file, i.fname, len + 1 );
            to[n++].folder = folder_;
        }
        f_closedir( &d );
        return n;
    }
    void beginShow( const char * const why )
    {
        shut( true );
        const uint64_t t = time_us_64();
        loads( h4::Loading::MENU, "What maps there are.." );
        world.speaks( store );
        if ( !h3::paletteBegin() || !begins.open( pack, world, MAPS, listMaps, strchr( mapFile, '*' ) ? "" : mapFile, world.setup, bar, h3screen, canvas ) ) {
            loadFails();
            begins.close();
            return;
        }
        begins.count();
        h4::Notice::count( pack, canvas );
        loading.step( 1, 1 );
        coloursEnd();
        darkens();
        loading.close(); /* it was seen till now: what is counted is not drawn */
        begins.all();
        coloursShow();
        if ( why )
            begins.tells( "", why );
        printf( "h4: %d maps in %lu ms, palette %.1f dB, PSRAM free %u KB\n", begins.maps(), since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    /* the main menu */
    void frontShow()
    {
        belowFree();
        shut( loading.is() );
        journey.clear();
        world.setup = wanted; /* not the tutorial's, nor a loaded game's */
        const uint64_t t = time_us_64();
        world.speaks( store );
        if ( !h3::paletteBegin() || !front.open( pack, world, h3screen, canvas ) ) {
            printf( "h4: %s\n", h4::lastError );
            loading.close();
            front.close();
            coloursEnd();
            return beginShow();
        }
        front.count();
        coloursEnd();
        darkens();
        loading.close();
        front.all();
        coloursShow();
        printf( "h4: the main menu after %lu ms, palette %.1f dB, PSRAM free %u KB\n", since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
    }
    /* ---- campaigns ---- */
    void wonPath( const int tour, char ( &to )[80] )
    {
        snprintf( to, sizeof to, "%s/won-%02d.bin", FILES, tour );
    }
    uint32_t toursWon()
    {
        uint32_t is = 0;
        for ( int i = 0; i < h4::TOURS; ++i ) {
            char path[80];
            FILINFO info;
            wonPath( i, path );
            if ( f_stat( path, &info ) == FR_OK )
                is |= 1u << i;
        }
        return is;
    }
    void tourFile( const int tour, const int number )
    {
        char name[8];
        h4::tourMap( tour, number, name, sizeof name );
        snprintf( mapFile, sizeof mapFile, "%s/%s", MAPS, name );
    }
    bool trailShow( const h4::Trail::Kind kind, const h4::Trail::About & about )
    {
        shut();
        const uint64_t t = time_us_64();
        world.speaks( store );
        const bool ok = h3::paletteBegin() && trail.open( pack, world, kind, about, h3screen, canvas );
        if ( !ok ) {
            printf( "h4: %s\n", h4::lastError );
            trail.close();
            coloursEnd();
            return false;
        }
        darkens();
        trail.all();
        h4::Notice::count( pack, canvas );
        coloursEnd();
        trail.all();
        coloursShow();
        printf( "h4: window %d of campaign %d, map %d: %lu ms, palette %.1f dB, PSRAM free %u KB\n", kind, about.tour, about.map, since( t ), h3::palettePsnr(), static_cast<unsigned>( frank_psram_free() / 1024 ) );
        return true;
    }
    void toursShow( const int tour )
    {
        journey.clear();
        h4::Trail::About a;
        a.tour = tour;
        a.won = toursWon();
        if ( !trailShow( h4::Trail::CHOICE, a ) )
            frontShow();
    }
    /* the story of the next map; its heroes wait in the journey */
    void prologueShow()
    {
        h4::Trail::About a;
        a.tour = journey.told.tour;
        a.map = journey.told.map;
        a.journey = &journey;
        a.how = a.map ? world.setup : wanted; /* not as the tutorial was */
        a.how.man = 255;
        a.how.persons = 0;
        std::fill( std::begin( a.how.kind ), std::end( a.how.kind ), 255 );
        if ( !trailShow( h4::Trail::PROLOGUE, a ) )
            frontShow();
    }
    /* it begins with those whom other campaigns left */
    void tourBegin( const int tour )
    {
        journey.clear();
        journey.told.tour = static_cast<uint8_t>( tour );
        static h4::Tour t H3_COLD;
        bool ok = t.open( tour );
        for ( int i = 0; ok && i < t.needed; ++i ) {
            char path[80];
            wonPath( std::max( 0, h4::Trail::called( t.needs[i] ) ), path );
            ok = h4::legacyLoad( path, journey.came );
        }
        if ( !ok ) {
            printf( "h4: %s\n", h4::lastError );
            return toursShow( tour );
        }
        prologueShow();
    }
    /* what it leaves for others, and that it was won */
    void tourKeep( const bool heroes )
    {
        static FIL f FRANK_PSRAM_BSS;
        char part[80], path[80];
        snprintf( part, sizeof part, "%s/won.new", FILES );
        wonPath( journey.told.tour, path );
        f_mkdir( OWN );
        f_mkdir( FILES );
        h4::Pool nobody;
        bool ok = f_open( &f, part, FA_CREATE_ALWAYS | FA_WRITE ) == FR_OK;
        if ( ok ) {
            ok = h4::legacySave(
                     []( const uint32_t at, const void * const from, const uint32_t many ) {
                         UINT done = 0;
                         return f_lseek( &f, at ) == FR_OK && f_write( &f, from, many, &done ) == FR_OK && done == many;
                     },
                     heroes ? journey.came : nobody )
                 != 0;
            ok = f_close( &f ) == FR_OK && ok;
        }
        if ( ok ) {
            f_unlink( path );
            ok = f_rename( part, path ) == FR_OK;
        }
        printf( "h4: %s: %s\n", path, ok ? "written" : h4::lastError );
    }
    void tourGoesOn()
    {
        static h4::Tour t H3_COLD;
        if ( !t.open( journey.told.tour ) )
            return frontShow();
        if ( journey.told.map + 1 < t.maps ) {
            ++journey.told.map;
            return prologueShow();
        }
        tourKeep( t.goesOn );
        h4::Trail::About a;
        a.tour = journey.told.tour;
        a.journey = &journey;
        if ( !trailShow( h4::Trail::RESULTS, a ) )
            frontShow();
    }
    void mapWon()
    {
        h4::World::Score s;
        world.score( s );
        const int n = journey.told.map;
        if ( n >= h4::Journey::MAPS || !world.departs() ) {
            printf( "h4: %s\n", h4::lastError );
            return frontShow();
        }
        journey.told.score[n] = s.all;
        journey.told.days[n] = static_cast<uint16_t>( std::min<int32_t>( s.days, 65535 ) );
        shut();
        journey.came.settles();
        printf( "h4: the map was worth %ld on day %ld; %lu heroes and %lu artifacts go on\n", static_cast<long>( s.all ), static_cast<long>( s.days ), static_cast<unsigned long>( journey.came.heroes ), static_cast<unsigned long>( journey.came.gifts ) );
        static h4::MapHead head H3_COLD;
        h4::Trail::About a;
        a.tour = journey.told.tour;
        a.map = n;
        a.journey = &journey;
        if ( !head.open( mapFile, &mapWords ) || !mapWords.scene[1].text[0] || !trailShow( h4::Trail::EPILOGUE, a ) )
            tourGoesOn();
    }
    void trailDid( const h4::Trail::Did what )
    {
        if ( what == h4::Trail::STAYS )
            return;
        press();
        const h4::Trail::Kind kind = trail.kind();
        const int tour = trail.tour();
        if ( kind == h4::Trail::CHOICE )
            return what == h4::Trail::GOES ? tourBegin( tour ) : frontShow();
        if ( kind == h4::Trail::EPILOGUE )
            return tourGoesOn();
        if ( kind == h4::Trail::PROLOGUE ) {
            if ( what == h4::Trail::LEAVES )
                return journey.told.map ? frontShow() : toursShow( tour );
            world.setup = wanted = trail.setup();
            roamsKeep();
            tourFile( tour, journey.told.map );
            lastName[0] = 0;
            mapLoad();
            return;
        }
        annalsRead();
        const int line = annals.put( trail.name(), annals.last, trail.score(), trail.days(), true );
        if ( line >= 0 )
            annalsKeep();
        trail.close();
        journey.clear();
        if ( line >= 0 )
            return renownShow( h4::Renown::TABLE, line, true );
        frontShow();
    }

    void frontDid( const h4::Front::Did what )
    {
        if ( what == h4::Front::STAYS )
            return;
        press();
        if ( what == h4::Front::SCENARIOS )
            beginShow();
        else if ( what >= h4::Front::WINDS && what <= h4::Front::CAMPAIGNS )
            toursShow( ( h4::Front::CAMPAIGNS - what ) * 6 );
        else if ( what == h4::Front::TUTORIAL ) {
            tourFile( h4::TUTORIAL, 0 );
            world.setup = h4::Setup();
            world.setup.level = 0;
            world.setup.roams = true;
            lastName[0] = 0;
            mapLoad();
        }
        else if ( what == h4::Front::LOADS )
            filesShow( false );
        else if ( what == h4::Front::SETTINGS )
            optionsShow();
        else if ( what == h4::Front::FILM ) {
            front.close();
            filmPlay( "intro", h4::Cinema::PROLOGUE );
            frontShow();
        }
        else if ( what == h4::Front::SCORES )
            renownShow( h4::Renown::TABLE );
        else
            startPageStart();
    }
    void beginDid( const h4::Begin::Did what )
    {
        if ( what == h4::Begin::STAYS )
            return;
        press();
        if ( what == h4::Begin::LEAVES )
            frontShow();
        else if ( what == h4::Begin::LOADS )
            filesShow( false );
        else {
            snprintf( mapFile, sizeof mapFile, "%s", begins.file() );
            journey.clear();
            world.setup = wanted = begins.setup();
            roamsKeep();
            lastName[0] = 0;
            mapLoad();
        }
    }

    void endDay()
    {
        noteTill = static_cast<uint32_t>( time_us_64() / 1000 );
        if ( h4::habits.reminds )
            for ( int i = 0; i < world.armies(); ++i )
                if ( const h4::Army & a = world.army( i ); a.there && a.owner == world.me && !a.empty() && a.left >= 400 )
                    return ask( ENDING );
        turns( false );
    }

    void otherLevel()
    {
        if ( map.levels > 1 )
            show.go( show.x(), show.y(), ( show.level() + 1 ) % map.levels );
    }

    void readSpells()
    {
        if ( const int hero = world.caster( world.chosen ); hero >= 0 && !bookShow( hero ) )
            mapShow( true );
    }

    /* a click on the panel; true: away from the map */
    bool panelClick( const int x, const int y )
    {
        const h4::Panel::Point p = panel.at( x, y );
        if ( world.walking() )
            return false;
        miring = -1;
        const h4::Box on = show.window();
        if ( p.hit > h4::Panel::MINI )
            press();
        switch ( p.hit ) {
        case h4::Panel::MINI: {
            int mx, my;
            panel.middle( x, y, mx, my );
            show.go( mx - ( on.x1 - on.x0 ) / 2, my - ( on.y1 - on.y0 ) / 2, show.level() );
            break;
        }
        case h4::Panel::ARMY:
            if ( p.which == world.chosen ) { /* once more on it */
                musterShow( p.which );
                return true;
            }
            choose( p.which );
            break;
        case h4::Panel::TOWN: {
            if ( ownTown( &map.thing[p.which] ) < 0 )
                break;
            const h4::Thing & t = map.thing[p.which];
            const int tx = map.x( t.row, t.column ) - ( on.x1 - on.x0 ) / 2, ty = map.y( t.row, t.column ) - ( on.y1 - on.y0 ) / 2 + 48;
            const int wasX = show.x(), wasY = show.y(), wasLevel = show.level();
            show.go( tx, ty, t.level ); /* first to it, then into it */
            if ( show.x() == wasX && show.y() == wasY && show.level() == wasLevel ) {
                townShow( ownTown( &t ) );
                return true;
            }
            break;
        }
        case h4::Panel::END_TURN:
            endDay();
            break;
        case h4::Panel::LEVEL:
            otherLevel();
            break;
        case h4::Panel::SPELLS:
            readSpells();
            return true;
        case h4::Panel::SLOT:
            if ( world.chosen < 0 )
                break;
            musterShow( world.chosen, -1, p.which );
            return true;
        case h4::Panel::LEAVE:
        case h4::Panel::GAME:
            menuShow( p.hit == h4::Panel::GAME );
            break;
        case h4::Panel::UP_ARMIES:
        case h4::Panel::DOWN_ARMIES:
        case h4::Panel::UP_TOWNS:
        case h4::Panel::DOWN_TOWNS:
            panel.scroll( p.hit );
            break;
        default:
            break;
        }
        return false;
    }

    void key( const uint8_t k )
    {
        if ( k == KEY_F12 )
            return figuresSwitch( !figures );
        if ( notice.is() ) {
            if ( k != KEY_ENTER && k != KEY_ESC && k != KEY_SPACE )
                return;
            h4::Box changed;
            const int choice = notice.key( k != KEY_ESC, changed );
            if ( !changed.empty() )
                paintOver( changed );
            return answer( choice );
        }
        if ( front.is() ) {
            const uint8_t to = k == KEY_ENTER ? h4::Front::ENTER : k == KEY_ESC ? h4::Front::ESC : k == KEY_N ? 'n' : k == KEY_L ? 'l' : k == KEY_O ? 'o' : k == KEY_Q ? 'q' : 0;
            return to ? frontDid( front.key( to ) ) : void();
        }
        if ( begins.is() ) {
            using B = h4::Begin;
            static const uint8_t KEYS[][2] = { { KEY_UP, B::UP }, { KEY_DOWN, B::DOWN }, { KEY_PAGE_UP, B::EARLIER }, { KEY_PAGE_DOWN, B::LATER }, { KEY_LEFT, B::LEFT }, { KEY_RIGHT, B::RIGHT }, { KEY_ENTER, B::ENTER }, { KEY_ESC, B::ESC }, { KEY_L, 'l' }, { KEY_G, 'g' } };
            if ( begins.types() ) { /* a person's name */
                const uint8_t c = k >= KEY_A && k <= KEY_Z ? ( input.shift ? 'A' : 'a' ) + k - KEY_A : k >= KEY_1 && k <= KEY_0 ? '0' + ( k - KEY_1 + 1 ) % 10 : k == KEY_MINUS ? ( input.shift ? '_' : '-' ) : k == KEY_SPACE ? ' ' : k == KEY_BACKSPACE ? B::BACK : k == KEY_ENTER ? B::ENTER : k == KEY_ESC ? B::ESC : 0;
                return c ? beginDid( begins.key( c ) ) : void();
            }
            for ( const auto & to : KEYS )
                if ( to[0] == k )
                    return beginDid( begins.key( to[1] ) );
            return;
        }
        if ( trail.is() ) {
            static const uint8_t KEYS[][2] = { { KEY_UP, 1 }, { KEY_DOWN, 2 }, { KEY_LEFT, '<' }, { KEY_RIGHT, '>' }, { KEY_ENTER, '\n' }, { KEY_ESC, 27 }, { KEY_G, 'g' }, { KEY_P, 'p' }, { KEY_SPACE, 'p' } };
            for ( const auto & to : KEYS )
                if ( to[0] == k )
                    return trailDid( trail.key( to[1] ) );
            return;
        }
        if ( renown.is() ) {
            uint8_t c = k >= KEY_A && k <= KEY_Z ? ( input.shift ? 'A' : 'a' ) + k - KEY_A : k >= KEY_1 && k <= KEY_0 ? '0' + ( k - KEY_1 + 1 ) % 10 : k == KEY_MINUS ? ( input.shift ? '_' : '-' ) : 0;
            static const uint8_t KEYS[][2] = { { KEY_UP, 1 }, { KEY_DOWN, 2 }, { KEY_BACKSPACE, 8 }, { KEY_ENTER, '\n' }, { KEY_ESC, 27 }, { KEY_SPACE, ' ' } };
            for ( const auto & to : KEYS )
                if ( to[0] == k )
                    c = to[1];
            if ( ( k == KEY_I || k == KEY_G ) && renown.kind() <= h4::Renown::GUILD )
                c = 27;
            return c ? renownDid( renown.key( c ) ) : void();
        }
        if ( files.is() ) {
            using F = h4::Files;
            static const uint8_t KEYS[][2] = { { KEY_UP, F::UP }, { KEY_DOWN, F::DOWN }, { KEY_PAGE_UP, F::EARLIER }, { KEY_PAGE_DOWN, F::LATER }, { KEY_BACKSPACE, F::BACK }, { KEY_ENTER, F::ENTER }, { KEY_ESC, F::ESC }, { KEY_SPACE, ' ' } };
            uint8_t c = k >= KEY_A && k <= KEY_Z ? ( input.shift ? 'A' : 'a' ) + k - KEY_A : k >= KEY_1 && k <= KEY_0 ? '0' + ( k - KEY_1 + 1 ) % 10 : k == KEY_MINUS ? ( input.shift ? '_' : '-' ) : 0;
            for ( const auto & to : KEYS )
                if ( to[0] == k )
                    c = to[1];
            return c ? filesDid( files.key( c ) ) : void();
        }
        if ( menu.is() )
            return k == KEY_ESC ? menuClose() : void();
        if ( deal.is() ) {
            if ( k != KEY_ENTER && k != KEY_ESC )
                return;
            h4::Box changed;
            const h4::Deal::Answer a = deal.key( k == KEY_ENTER, changed );
            return dealDid( a, changed );
        }
        if ( atlas.is() ) {
            static const uint8_t KEYS[][2] = { { KEY_UP, '^' }, { KEY_DOWN, 'v' }, { KEY_LEFT, '<' }, { KEY_RIGHT, '>' }, { KEY_1, '1' }, { KEY_1 + 1, '2' }, { KEY_1 + 3, '4' }, { KEY_U, 'u' }, { KEY_ENTER, '\n' }, { KEY_ESC, 27 }, { KEY_V, 27 } };
            for ( const auto & to : KEYS )
                if ( to[0] == k )
                    return atlasDid( atlas.key( to[1] ) );
            return;
        }
        if ( options.is() )
            return k == KEY_ENTER || k == KEY_ESC ? optionsDid( options.key( k == KEY_ENTER ? '\n' : 27 ) ) : void();
        const uint8_t letter = k == KEY_LEFT || k == KEY_PAGE_UP ? '<' : k == KEY_RIGHT || k == KEY_PAGE_DOWN ? '>' : k == KEY_ESC || k == KEY_ENTER || k == KEY_C ? 27 : 0;
        if ( choice.is() ) {
            if ( choice.key( k == KEY_ENTER || k == KEY_SPACE ? '\n' : k >= KEY_1 && k < KEY_1 + 3 ? static_cast<uint8_t>( '1' + k - KEY_1 ) : letter ) )
                choiceDid();
            return;
        }
        if ( lesson.is() )
            return lessonDid( lesson.key( k == KEY_ENTER || k == KEY_SPACE ? '\n' : k >= KEY_1 && k < KEY_1 + 4 ? static_cast<uint8_t>( '1' + k - KEY_1 ) : k == KEY_B ? 'b' : letter ) );
        if ( book.is() )
            return bookDid( book.key( letter ) );
        if ( muster.is() )
            return musterDid( muster.key( k == KEY_ENTER || k == KEY_SPACE ? '\n' : letter ) );
        if ( realm.is() )
            return realmDid( realm.key( k == KEY_ENTER || k == KEY_SPACE ? '\n' : k == KEY_T ? 't' : k == KEY_H ? 'h' : k == KEY_A ? 'a' : k == KEY_UP ? '<' : k == KEY_DOWN ? '>' : k == KEY_K || k == KEY_Q ? 27 : letter ) );
        if ( smith.is() )
            return smithDid( smith.key( k == KEY_ENTER || k == KEY_SPACE ? '\n' : k == KEY_B ? 'b' : letter ) );
        if ( yard.is() )
            return yardDid( yard.key( k == KEY_ENTER || k == KEY_SPACE ? '\n' : k == KEY_B ? 'b' : k == KEY_C ? 'c' : k == KEY_V ? 'v' : k == KEY_M ? 'm' : k == KEY_L ? 'l' : k == KEY_S ? 's' : letter ) );
        if ( sheet.is() )
            return sheetDid( sheet.key( k == KEY_ENTER || k == KEY_SPACE ? '\n' : letter ) );
        if ( guild.is() ) {
            if ( !guild.key( letter ) )
                guildClose();
            return;
        }
        if ( arena ) {
            static const uint8_t KEYS[][2] = { { KEY_C, 'c' }, { KEY_D, 'd' }, { KEY_W, 'w' }, { KEY_A, 'a' }, { KEY_M, 'm' }, { KEY_R, 'r' }, { KEY_S, 's' }, { KEY_O, 'o' }, { KEY_ENTER, '\n' }, { KEY_ESC, 27 } };
            for ( const auto & to : KEYS )
                if ( to[0] == k )
                    arena->key( to[1] );
            return;
        }
        if ( ready && world.replaying() )
            return k == KEY_ESC || k == KEY_ENTER || k == KEY_SPACE ? replayStep( static_cast<uint32_t>( time_us_64() / 1000 ), true ) : void();
        if ( ready && ( world.turning() || ( !inTown && world.busy() ) ) )
            return;
        else if ( !ready ) {
            if ( k == KEY_ESC ) {
                if ( mapNumber < 0 )
                    startPageStart();
                else
                    frontShow();
            }
            return;
        }
        else if ( inTown ) {
            if ( k == KEY_ESC || k == KEY_ENTER )
                townDid( town.key( k == KEY_ENTER ) );
        }
        else if ( world.walking() )
            return;
        else if ( miring >= 0 ) {
            if ( k == KEY_ESC )
                mireAt( -1, false, true );
        }
        else if ( k >= KEY_1 && k < KEY_1 + 9 ) {
            for ( int i = 0, n = k - KEY_1; i < world.towns(); ++i )
                if ( world.where( world.town( i ) ).owner == world.me && !n-- )
                    return townShow( i );
        }
        else if ( k == KEY_H || k == KEY_SPACE )
            choose( world.nextArmy( world.chosen ) );
        else if ( k == KEY_E )
            endDay();
        else if ( k == KEY_A && world.chosen >= 0 )
            musterShow( world.chosen );
        else if ( k == KEY_C )
            readSpells();
        else if ( k == KEY_M )
            dealShow( h4::Deal::MARKET, 0, 3 );
        else if ( k == KEY_P )
            puzzleShow();
        else if ( k == KEY_K || k == KEY_Q )
            realmShow( k == KEY_Q ? h4::Realm::LOG : h4::Realm::LAND );
        else if ( k == KEY_I || k == KEY_G )
            renownShow( k == KEY_G ? h4::Renown::GUILD : h4::Renown::SCENARIO );
        else if ( k == KEY_O )
            optionsShow();
        else if ( k == KEY_N )
            ask( LEAVING );
        else if ( k == KEY_D )
            digs();
        else if ( k == KEY_TAB ) {
            const h4::Box was = show.window();
            const int x = show.x() + ( was.x1 - was.x0 ) / 2, y = show.y() + ( was.y1 - was.y0 ) / 2;
            bare = !bare;
            show.frame( bare ? nullptr : &panel );
            const h4::Box on = show.window();
            show.go( x - ( on.x1 - on.x0 ) / 2, y - ( on.y1 - on.y0 ) / 2, show.level() );
            show.all();
        }
        else if ( k == KEY_V && !input.shift )
            atlasShow();
        else if ( k == KEY_W )
            yardShow( -1, h4::Yard::VIEW );
        else if ( k == KEY_T )
            replayShow();
        else if ( k == KEY_V ) {
            world.lift( !world.fog().lifted );
            world.cheated = true; /* the game is worth nothing now */
            show.all();
        }
        else if ( k == KEY_ESC && world.chosen < 0 )
            menuShow();
        else if ( k == KEY_L || k == KEY_S )
            filesShow( k == KEY_S );
        else if ( k == KEY_ESC )
            choose( -1 );
        else if ( k == KEY_U )
            otherLevel();
        else if ( k == KEY_F )
            figuresSwitch( !figures );
        else if ( k == KEY_R && input.shift )
            measure();
        else if ( k == KEY_R )
            giveShow();
    }
}

namespace
{
    /* the windows' pictures; they are there after the first time */
    bool prepares()
    {
        using h4::PREPARE;
        loading.part( 0, 60 );
        for ( uint32_t i = 0; i < std::size( PREPARE ); ++i ) {
            if ( !PREPARE[i]( pack ) && !( loading.lighter() && PREPARE[i]( pack ) ) ) { /* the first time some need more than there is beside the picture */
                printf( "h4: the windows' pictures, %lu of %u: %s; PSRAM free %u KB\n", i, std::size( PREPARE ), h4::lastError, static_cast<unsigned>( frank_psram_free() / 1024 ) );
                return false;
            }
            loading.step( i + 1, std::size( PREPARE ) );
            screenAlive();
        }
        loading.part( 60, 100 );
        return h4::TownScreen::prepare( pack, townTold ) || ( loading.lighter() && h4::TownScreen::prepare( pack, townTold ) );
    }
    bool unpacks()
    {
        loads( h4::Loading::MENU, pack.used() < 1u << 20 ? "The first time this takes some minutes.." : "" );
        if ( !prepares() )
            return false;
        if ( h4::Film::learn( FILM_COLOURS, canvas, []( const int done, const int all ) {
                 char s[80];
                 snprintf( s, sizeof s, "The first time only: the films' colours, %d of %d", done + 1, all );
                 const h4::Film::Took k = h4::Film::all;
                 printf( "h4: %s, %lu ms: %lu pictures, reading %lu, sound %lu, pictures %lu ms\n", s, static_cast<unsigned long>( time_us_64() / 1000 ), k.bytes, k.readUs / 1000, k.soundUs / 1000, k.pictureUs / 1000 );
                 h4::Film::all = {};
                 loading.words( s, "" );
                 loading.step( done, all );
             } ) )
            printf( "h4: the films are there\n" );
        else
            printf( "h4: no films: %s\n", h4::lastError );
        return pointers.open( pack );
    }
}

int main()
{
    h4::Notice::charts( &panel );
    frank_init( FW_NAME, FW_VERSION );
    h2speedStart(); /* the clocks chosen on the start page; before the picture and the card take theirs */
    new ( townRoom ) h4::TownScreen;
    screenStart();
    frank_input_init();
    plain();
    say( "Heroes IV, %s %s, %lu MHz, %s", FW_VERSION, FW_BOARD, clock_get_hz( clk_sys ) / 1000000, frank_video_backend() );
    const bool card = frank_sd_mount() == FR_OK;
    if ( !card )
        say( "no card" );
    else {
        f_mkdir( OWN );
        boardLoad(); /* as they are set on the start page */
        const uint64_t t = time_us_64();
        char file[40];
        snprintf( file, sizeof file, "%s/heroes4.bin", OWN );
        const bool data = store.open( DATA );
        h4::campaignsAt( &store );
        h4::Film::from( DATA );
        world.travels( &journey );
        if ( data )
            say( "archives: %lu files, %lu ms", store.count(), since( t ) );
        else
            say( "%s: %s", DATA, h4::lastError );
        if ( data && !h4::soundOpen( store ) )
            say( "%s", h4::lastError );
        else if ( data ) {
            habitsKeep( false );
            h4::soundLevel( h4::habits.sound, h4::habits.music );
            speakerStart( boardIs.hdmi, h4::soundMix );
        }
        char figures_[40];
        snprintf( figures_, sizeof figures_, "%s/heroes4b.bin", OWN );
        if ( data && ( !pack.open( file, store ) || !own.open( figures_, store, h3::SWAP_BYTES ) ) )
            say( "%s: %s", OWN, h4::lastError );
        else if ( data && !font.open( store, "font.prose_antique.14" ) )
            say( "%s", h4::lastError );
        else if ( data && !unpacks() )
            loadFails();
        else if ( data && !nameMap( 0 ) )
            loading.close(), plain(), say( "no maps in %s", MAPS );
        else if ( data )
            mapNumber = -1, h4::figures = &own; /* there is one to begin with */
        if ( mapNumber != -1 ) {
            say( "Copy from the original game to the card:" );
            say( " Data/*.h4r to %s", DATA );
            say( " Maps/*.h4c to %s", MAPS );
        }
    }
    frank_watchdog_start( 8000 );
    frank_boot_ok();
    const bool playable = mapNumber == -1;
    if ( playable ) {
        mapNumber = 0;
        figuresSwitch( boardIs.figures );
        world.setup.roams = h4::habits.roams;
        wanted = world.setup;
        loading.close();
        /* as the original does: whoever ends the one does not see the other */
        if ( filmPlay( "3do_logo", h4::Cinema::LOGO ) )
            filmPlay( "nwc_logo", h4::Cinema::LOGO );
        if ( !h4::habits.seen && h4::Film::there( "intro" ) ) {
            h4::habits.seen = true;
            habitsKeep( true );
            filmPlay( "intro", h4::Cinema::PROLOGUE );
        }
        frontShow();
    }
    else
        mapNumber = -1;

    uint64_t last = time_us_64(), second = last;
    uint32_t frames = 0, slept = 0;
    for ( ;; ) {
        frank_crumb( 100, 0 );
        h3::alive();
        screenAlive();
        if ( receive() && ( ready || files.is() || begins.is() || front.is() || options.is() || renown.is() || trail.is() ) ) {
            if ( front.is() )
                front.all();
            else if ( trail.is() )
                trail.all();
            else if ( begins.is() )
                begins.all();
            else if ( options.is() )
                options.all();
            else if ( renown.is() )
                renown.all();
            else if ( atlas.is() )
                atlas.all();
            else if ( choice.is() )
                choice.all();
            else if ( lesson.is() )
                lesson.all();
            else if ( book.is() )
                book.all();
            else if ( muster.is() )
                muster.all();
            else if ( realm.is() )
                realm.all();
            else if ( smith.is() )
                smith.all();
            else if ( yard.is() )
                yard.all();
            else if ( sheet.is() )
                sheet.all();
            else if ( guild.is() )
                guild.all();
            else if ( files.is() )
                files.all();
            else if ( arena )
                arena->all();
            else if ( inTown )
                town.all();
            else
                show.all();
        }
        const uint64_t now = time_us_64();
        const int ms = static_cast<int>( std::min<uint64_t>( ( now - last ) / 1000, 60 ) );
        last = now;
        inputPoll( false );
        if ( input.keyCount )
            hint.close(); /* before the key does its deed: the picture may move under the hint, and what it keeps of it would be put back elsewhere */
        for ( int i = 0; i < input.keyCount; ++i )
            if ( playable || input.keys[i] == KEY_ESC )
                key( input.keys[i] );
        const int px = input.x * 4 / 5, py = input.y * 4 / 5;
        if ( !ready && !files.is() && !begins.is() && !front.is() && !options.is() && !renown.is() && !trail.is() ) {
            if ( input.click && playable ) { /* something could not be loaded and is told in plain letters: the mouse leaves that for the main menu */
                frontShow();
                continue;
            }
            sleep_ms( 5 );
            continue;
        }
        screenPointer( true, px, py );
        const uint64_t t = time_us_64();
        const uint32_t clock = static_cast<uint32_t>( now / 1000 );
        listen();
        hintTend( px, py, clock );
        if ( notice.is() || menu.is() || deal.is() )
            pointerSet( h4::Pointers::ARROW, 0 );
        else if ( ready && !arena && world.turning() )
            pointerSet( h4::Pointers::WAITS, 0 );
        else if ( ready && ( muster.is() || yard.is() || ( inTown && !guild.is() && !choice.is() && !lesson.is() && !book.is() && !smith.is() && !sheet.is() ) ) )
            pointerSet( input.shift ? h4::Pointers::SPLITS : h4::Pointers::ARROW, 0 ); /* a group is divided */
        if ( front.is() ) {
            front.point( px, py );
            front.step( clock );
            if ( input.click )
                frontDid( front.click( px, py ) );
            last = time_us_64();
        }
        else if ( begins.is() ) {
            begins.point( px, py );
            if ( input.wheel )
                begins.wheel( input.wheel );
            if ( input.ask )
                begins.ask( px, py );
            else if ( input.click )
                beginDid( begins.click( px, py, clock ) );
            else if ( input.held )
                begins.drag( px, py );
            last = time_us_64();
        }
        else if ( trail.is() ) {
            trail.point( px, py );
            trail.step( clock );
            if ( input.wheel )
                trail.wheel( input.wheel );
            if ( input.ask )
                trail.ask( px, py );
            else if ( input.click )
                trailDid( trail.click( px, py ) );
            last = time_us_64();
        }
        else if ( renown.is() ) {
            if ( input.wheel )
                renown.wheel( input.wheel );
            if ( input.ask )
                renown.ask( px, py );
            else if ( input.click )
                renownDid( renown.click( px, py ) );
            else if ( input.held )
                renown.drag( px, py );
            last = time_us_64();
        }
        else if ( options.is() ) {
            if ( input.click )
                optionsDid( options.click( px, py ) );
            else if ( input.held )
                options.drag( px, py );
            last = time_us_64();
        }
        else if ( atlas.is() ) {
            atlas.point( px, py );
            if ( input.click )
                atlasDid( atlas.click( px, py ) );
            else if ( input.ask )
                atlasDid( h4::Atlas::CLOSES );
            else if ( input.held )
                atlas.drag( px, py );
            else
                atlas.drop();
            if ( atlas.is() && input.arrows && !input.held )
                for ( const auto & to : { std::make_pair( 1, '<' ), std::make_pair( 2, '>' ), std::make_pair( 4, '^' ), std::make_pair( 8, 'v' ) } )
                    if ( input.arrows & to.first && clock - atlasMoved >= 60 )
                        atlas.key( static_cast<uint8_t>( to.second ) );
            if ( clock - atlasMoved >= 60 )
                atlasMoved = clock;
            atlas.step( 30000 );
            last = time_us_64();
        }
        else if ( choice.is() ) {
            choice.point( px, py );
            if ( input.ask )
                choice.ask( px, py );
            else if ( input.click && choice.click( px, py ) )
                choiceDid();
            last = time_us_64();
        }
        else if ( lesson.is() ) {
            lesson.point( px, py );
            if ( input.ask )
                lesson.ask( px, py );
            else if ( input.click )
                lessonDid( lesson.click( px, py ) );
            last = time_us_64();
        }
        else if ( book.is() ) {
            book.point( px, py );
            if ( input.wheel )
                book.wheel( input.wheel );
            if ( input.click )
                bookDid( book.click( px, py ) );
            last = time_us_64();
        }
        else if ( muster.is() ) {
            muster.step( clock );
            muster.hold( input.held, px, py );
            if ( input.wheel )
                muster.wheel( input.wheel );
            if ( input.ask )
                muster.ask( px, py );
            else if ( input.click )
                musterDid( muster.click( px, py, input.shift ) );
            last = time_us_64();
        }
        else if ( realm.is() ) {
            if ( input.wheel )
                realm.wheel( input.wheel );
            if ( input.ask )
                realm.ask( px, py );
            else if ( input.click )
                realmDid( realm.click( px, py, clock ) );
            else if ( input.held )
                realm.drag( px, py );
            last = time_us_64();
        }
        else if ( smith.is() ) {
            if ( input.ask )
                smith.ask( px, py );
            else if ( input.click )
                smithDid( smith.click( px, py ) );
            last = time_us_64();
        }
        else if ( yard.is() ) {
            if ( input.wheel )
                yardDid( yard.wheel( input.wheel ) );
            if ( input.ask )
                yardDid( yard.ask() );
            else if ( input.click )
                yardDid( yard.click( px, py, input.shift ) );
            else if ( input.held )
                yardDid( yard.drag( px, py ) );
            last = time_us_64();
        }
        else if ( sheet.is() ) {
            if ( input.click || ( input.ask && !sheet.holds( px, py ) ) )
                sheetDid( input.click ? sheet.click( px, py ) : sheet.key( 27 ) );
            last = time_us_64();
        }
        else if ( files.is() ) {
            files.point( px, py );
            if ( input.wheel )
                files.wheel( input.wheel );
            if ( input.click )
                filesDid( files.click( px, py, clock ) );
            else if ( input.held )
                files.drag( px, py );
            last = time_us_64();
        }
        else if ( menu.is() ) { /* the map stands meanwhile */
            h4::Box changed;
            if ( menu.step( clock, changed ) )
                paintOver( changed );
            if ( menu.point( px, py, changed ) )
                paintOver( changed );
            if ( input.click ) {
                menuDid( menu.at( px, py ) );
                last = time_us_64();
            }
        }
        else if ( deal.is() ) { /* the map stands meanwhile */
            h4::Box changed;
            if ( deal.step( clock, changed ) )
                paintOver( changed );
            if ( deal.point( px, py, changed ) )
                paintOver( changed );
            if ( input.click ) {
                const h4::Deal::Answer a = deal.click( px, py, changed );
                dealDid( a, changed );
                last = time_us_64();
            }
            else if ( input.held && deal.drag( px, py, changed ) )
                paintOver( changed );
        }
        else if ( guild.is() ) {
            guild.point( px, py );
            if ( input.click && !guild.click( px, py ) )
                guildClose();
            last = time_us_64();
        }
        else if ( arena ) {
            battleStep( px, py, clock, input.click, input.ask, input.wheel );
            last = time_us_64();
        }
        else if ( !notice.is() && !inTown && !world.walking() && world.against() == h4::World::PEACE && !world.turning() && tidingShow() ) /* before a new level, as the game has who rose */
            last = time_us_64();
        else if ( const int hero = notice.is() || world.walking() || world.against() != h4::World::PEACE ? -1 : world.ripe(); hero >= 0 ) {
            choiceShow( hero );
            last = time_us_64();
        }
        else if ( !notice.is() && !inTown && !world.turning() && world.ending != h4::World::GOES_ON ) {
            morning();
            last = time_us_64();
        }
        else if ( owed && !notice.is() && !inTown && !world.walking() && !world.turning() ) { /* before the map's scripts go on: they have words of their own */
            owed = false;
            hear();
            if ( !notice.is() )
                taken = -1;
            last = time_us_64();
        }
        else if ( !notice.is() && !inTown && !world.walking() && world.against() == h4::World::PEACE && !world.turning() && world.busy() ) {
            stirs();
            last = time_us_64();
        }
        else if ( !notice.is() && !inTown && !world.walking() && world.fell() ) { /* of several persons one is out: he is told, then the next one has his turn */
            morning();
            if ( !notice.is() )
                turns( false );
            last = time_us_64();
        }
        else if ( !notice.is() && !inTown && world.against() != h4::World::PEACE ) {
            if ( world.eye != looker && seats() ) /* it is another person who is attacked */
                ;
            else if ( world.heralds() )
                stirs();
            else if ( world.shies() ) {
                world.say->x = static_cast<int16_t>( mapX( SCREEN_W / 2 ) );
                world.say->y = static_cast<int16_t>( mapY( SCREEN_H / 2 ) );
                hear();
            }
            else {
                turnFought += world.turning();
                battleShow();
            }
            last = time_us_64();
        }
        else if ( taken >= 0 && !notice.is() && !inTown && !world.walking() && !world.turning() ) {
            const int which = taken;
            taken = -1;
            if ( world.where( world.town( which ) ).owner == world.me )
                townShow( which );
            last = time_us_64();
        }
        else if ( world.replaying() )
            replayStep( clock, input.click || input.ask );
        else if ( world.turning() )
            turnStep( clock );
        else if ( inTown ) {
            town.point( px, py );
            town.step( clock, 10000 );
            if ( figuresNew )
                town.strip();
            figuresNew = false;
            if ( input.click ) {
                townDid( town.click( px, py, input.shift ) );
                last = time_us_64();
            }
            else if ( input.held )
                town.drag( px, py );
        }
        else if ( notice.is() ) { /* the map stands meanwhile */
            h4::Box changed;
            if ( notice.step( clock, changed ) )
                paintOver( changed );
            if ( notice.point( px, py, changed ) )
                paintOver( changed );
            if ( input.wheel && notice.scroll( input.wheel, changed ) )
                paintOver( changed );
            static bool held;
            if ( held && !input.held && notice.lets( px, py, changed ) ) /* what was dragged is let go */
                paintOver( changed );
            held = input.held;
            if ( input.click ) {
                const int choice = notice.click( px, py, changed );
                if ( !changed.empty() )
                    paintOver( changed );
                answer( choice );
            }
        }
        else {
            const uint32_t paced = armyClock.at( clock, h4::Habits::pace( h4::habits.army, 1 ) );
            const bool walks = world.walking() || world.resumes( paced );
            const h4::World::Event e = world.walk( paced );
            if ( walks )
                follow( 1 );
            if ( e != h4::World::NOTHING ) {
                if ( ( e == h4::World::ARRIVED || e == h4::World::TIRED ) && world.say->kind == h4::Say::TELLS ) /* it slipped by somebody */
                    hear();
                const h4::Thing * const t = e == h4::World::ENTERED ? world.thingAt( world.entered ) : nullptr;
                const int ally = t && world.townOf( *t ) >= 0 && world.guests( world.townOf( *t ) ) ? world.townOf( *t ) : -1;
                if ( const int own = ally < 0 ? ownTown( t ) : ally; own >= 0 ) {
                    world.comes( *t );
                    taken = own;
                    last = time_us_64();
                    continue;
                }
                if ( e == h4::World::MET && world.met >= 0 ) {
                    if ( !world.challenge() ) { /* one's own */
                        if ( world.army( world.met ).owner == world.me && !world.army( world.met ).empty() ) {
                            musterShow( world.chosen, world.met );
                            last = time_us_64();
                            continue;
                        }
                        tellArmy();
                    }
                    else if ( world.sways( sway ) ) {
                        lessonShow( -1, true );
                        last = time_us_64();
                        continue;
                    }
                }
                else if ( e == h4::World::ENTERED ) {
                    world.visit();
                    if ( postShow() ) {
                        last = time_us_64();
                        continue;
                    }
                    const int own = ownTown( t );
                    taken = world.say->kind == h4::Say::TELLS ? own : -1;
                    hear();
                    if ( !notice.is() )
                        taken = -1;
                    if ( lesson.is() || smith.is() ) { /* the map is not drawn over it */
                        last = time_us_64();
                        continue;
                    }
                }
                else {
                    const h4::Thing * const pass = e == h4::World::ARRIVED && world.chosen >= 0 && !notice.is() ? world.passAt( world.army( world.chosen ).at ) : nullptr;
                    if ( pass && world.lodges( *pass, world.chosen ) && postShow() ) {
                        last = time_us_64();
                        continue;
                    }
                    tellArmy();
                }
            }
            const int far = walks ? 0 : ms; /* then the picture goes with the army */
            const int dx = ( input.arrows & 2 || px >= SCREEN_W - 3 ? far : 0 ) - ( input.arrows & 1 || px < 3 ? far : 0 );
            const int dy = ( input.arrows & 8 || py >= SCREEN_H - 3 ? far : 0 ) - ( input.arrows & 4 || py < 3 ? far : 0 );
            show.go( show.x() + dx, show.y() + dy, show.level() );
            world.shines( clock );
            show.step( h4::habits.moves ? clock : 0, dx || dy ? 2000 : 8000 );
            if ( !bare )
                panel.point( px, py );
            const bool onMap = bare || panel.at( px, py ).hit == h4::Panel::THE_MAP;
            if ( miring < 0 || dx || dy || !onMap )
                pointerTell( px, py, onMap && !walks && !world.walking() && miring < 0 && !notice.is(), dx, dy );
            int about = -1; /* an army that is pointed at */
            if ( onMap && ( miring >= 0 || input.ask ) ) {
                int actor = -1;
                const h4::Thing * const on = view.under( mapX( px ), mapY( py ), &actor );
                about = actor >= 0 && view.actor( actor ).about < world.armies() ? view.actor( actor ).about : -1;
                if ( about < 0 && on && miring < 0 )
                    about = world.heldAt( *on );
            }
            else if ( input.ask )
                if ( const h4::Panel::Point p = panel.at( px, py ); p.hit == h4::Panel::ARMY || p.hit == h4::Panel::SLOT )
                    about = p.hit == h4::Panel::ARMY ? p.which : world.chosen;
                else if ( p.hit == h4::Panel::TOWN )
                    about = h4::World::HELD | p.which;
            if ( miring >= 0 && ( onMap || input.ask ) && mireAt( about, input.click, input.ask ) )
                ;
            else if ( input.ask && about >= 0 && !world.walking() && !notice.is() && ( about & h4::World::HELD || !world.army( about ).empty() ) ) {
                sheetShow( about );
                last = time_us_64();
                continue;
            }
            else if ( input.click && !onMap && !notice.is() ) {
                if ( panelClick( px, py ) ) {
                    last = time_us_64();
                    continue;
                }
            }
            else if ( input.click && !world.walking() && !notice.is() ) {
                const int x = mapX( px ), y = mapY( py );
                int actor = -1;
                const h4::Thing * const on = view.under( x, y, &actor );
                const int army = actor >= 0 ? view.actor( actor ).about : h4::NONE;
                h4::Spot to;
                int days = 0;
                /* with an army chosen it goes to the other one, to exchange; when there is no way, the other is chosen */
                if ( army < world.armies() && army != world.chosen && world.army( army ).owner == world.me && !world.army( army ).empty()
                     && ( world.chosen < 0 || world.points( x, y, show.level(), days ) != h4::World::P_MEETS ) )
                    choose( army );
                else if ( on && world.knocks( *on ) )
                    hear();
                else if ( const int own = world.chosen < 0 ? ownTown( on ) : -1; own >= 0 ) {
                    townShow( own );
                    last = time_us_64();
                    continue;
                }
                else if ( on && world.chosen < 0 && world.lodges( *on, -1 ) && postShow() ) {
                    last = time_us_64();
                    continue;
                }
                else if ( world.chosen >= 0 && army != world.chosen && world.army( world.chosen ).at.level == show.level() && world.aim( x, y, show.level(), to ) ) {
                    if ( world.planned( to ) ) {
                        if ( !world.go( paced ) )
                            tellArmy();
                    }
                    else {
                        const uint64_t from = time_us_64();
                        const bool is = world.plan( to );
                        printf( "h4: a way to %d %d: %d, %lu cells, %lu us\n", to.row, to.column, is, world.ways().looked, static_cast<uint32_t>( time_us_64() - from ) );
                        if ( !is )
                            tell( "There is no way" );
                    }
                }
            }
            panelTell();
            show.say( 0, static_cast<int32_t>( noteTill - clock ) > 0 ? note : "" );
            show.say( 1, static_cast<int32_t>( purseTill - clock ) > 0 ? purse : "" );
            if ( figuresNew )
                show.strip();
            figuresNew = false;
        }
        const uint32_t us = static_cast<uint32_t>( time_us_64() - t );
        ++frames;
        if ( now - second > 1000000 ) {
            if ( figures )
                figuresCount( frames, slept, static_cast<uint32_t>( now - second ) );
            frames = slept = 0;
            second = now;
        }
        if ( us < 8000 ) {
            sleep_us( 8000 - us );
            slept += 8000 - us;
        }
    }
}
