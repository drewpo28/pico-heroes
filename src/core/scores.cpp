/*
 * pico-heroes3 - see scores.h. The places and the creatures' order are the original's, as VCMI has them (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "scores.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "cues.h"
#include "film.h"
#include "paint.h"

namespace h3
{
    namespace
    {
        /* from the worst, 4 points each, from the 47th on 3 */
        constexpr uint8_t RANKS[118] = {
            42, 28, 98, 70, 43, 56, 84, 29, 85, 0, 71, 57, 99, 58, 14, 1, 2, 100, 59, 86, 15, 16, 72, 101, 44, 30, 137, 88, 31, 87, 17, 18, 73, 45, 89, 33, 60, 104, 105, 61,
            115, 113, 19, 74, 114, 4, 112, 46, 75, 47, 32, 90, 6, 48, 5, 49, 8, 22, 76, 20, 21, 106, 62, 34, 77, 7, 116, 91, 35, 107, 9, 50, 117, 63, 23, 78, 64, 36, 102, 37,
            92, 103, 79, 65, 93, 51, 94, 108, 95, 109, 80, 81, 52, 24, 53, 10, 38, 25, 66, 11, 67, 39, 96, 68, 40, 110, 69, 82, 26, 12, 54, 111, 97, 55, 41, 27, 83, 13 };
        constexpr int ROWS = 11, ROW_Y = 66, ROW_H = 50, COLUMNS = 5, BOX_X = 284, BOX_Y = 194, BOX_W = 232, BOX_H = 212;

        enum Kind : uint8_t
        {
            CLOSED,
            ENDING,
            TABLE
        };
        enum Push : uint8_t
        {
            CAMPAIGNS,
            SCENARIOS,
            RESET,
            EXIT,
            OKAY = 0, /* of the name's window */
            CANCEL
        };
        struct Place
        {
            const char * def;
            int16_t x, y;
        };
        constexpr Place TABLE_BUTTON[4] = { { "hisccam.def", 31, 113 }, { "hiscsta.def", 31, 345 }, { "hiscres.def", 726, 113 }, { "hiscext.def", 726, 345 } };
        constexpr Place NAME_BUTTON[2] = { { "mubchck.def", BOX_X + 26, BOX_Y + 142 }, { "mubcanc.def", BOX_X + 142, BOX_Y + 142 } };

        struct State
        {
            Kind kind;
            ScoresDo next;
            Sprite *button[4], *small;
            int armed;
            bool inside;
            /* the ending */
            const Archives * a;
            char films[96];
            bool won, naming, loops, still; /* loops: the second film, again and again; still: there is none */
            uint32_t clock;                 /* since the last frame */
            uint8_t lut[256];               /* the film's colours -> the screen's */
            char name[24];
            char caption[COLUMNS][40], value[COLUMNS][40], prompt[200];
            /* the table */
            const Scores * scores[2];
            int highlighted;
            bool highCampaign; /* the row is in the second table */
            bool campaigns;
            char head[6][24]; /* rank, player, land, days, score, campaign */
        };
        State t H3_COLD;
        Film film H3_COLD;
        Image back[2] H3_COLD, window H3_COLD;

        int buttons()
        {
            return t.kind == TABLE ? 4 : t.naming ? 2 : 0;
        }
        const Place & place( const int i )
        {
            return t.kind == TABLE ? TABLE_BUTTON[i] : NAME_BUTTON[i];
        }
        void touchButton( const int i )
        {
            if ( i >= 0 && t.button[i] )
                touch( place( i ).x, place( i ).y, t.button[i]->fullW, t.button[i]->fullH );
        }
        void touchName()
        {
            touch( BOX_X + 12, BOX_Y + 100, BOX_W - 24, 32 );
        }

        void drawButtons( const Band & b )
        {
            for ( int i = 0; i < buttons(); ++i )
                draw( b, *t.button[i], t.armed == i && t.inside ? 1 : 0, place( i ).x, place( i ).y );
        }

        void drawEnding( const Band & b )
        {
            for ( int y = 0; y < b.h; ++y ) {
                uint8_t * const to = b.px + y * b.stride;
                const int from = b.y + y;
                if ( !film.px || from >= film.h ) {
                    memset( to, PAL_BLACK, b.w );
                    continue;
                }
                const uint8_t * const p = film.px + from * film.w;
                for ( int x = 0; x < b.w; ++x )
                    to[x] = b.x + x < film.w ? t.lut[p[b.x + x]] : PAL_BLACK;
            }
            if ( !t.won )
                return;
            for ( int i = 0; i < COLUMNS; ++i ) {
                textBox( b, 25 + 150 * i, 440, 150, 80, t.caption[i], PAL_WHITE, HIGH );
                textBox( b, 25 + 150 * i, 520, 150, 70, t.value[i], PAL_WHITE, HIGH );
            }
            if ( !t.naming )
                return;
            textCover( BOX_X, BOX_Y, BOX_W, BOX_H );
            window.draw( b, BOX_X, BOX_Y );
            textBox( b, BOX_X + 15, BOX_Y + 12, BOX_W - 30, 88, t.prompt, PAL_WHITE );
            char s[28];
            snprintf( s, sizeof s, "%s_", t.name );
            textMiddle( b, BOX_X + BOX_W / 2, BOX_Y + 109, s, PAL_WHITE );
            drawButtons( b );
        }

        void drawTable( const Band & b )
        {
            back[t.campaigns].draw( b, 0, 0 );
            static const int16_t X[6] = { 115, 225, 405, 557, 627, 592 };
            const auto cell = [&]( const int x, const int y, const char * s, const uint8_t c ) { textMiddle( b, x, y - textHeight( MEDIUM ) / 2, s, c, MEDIUM ); };
            cell( X[0], 20, t.head[0], PAL_WHITE );
            cell( X[1], 20, t.head[1], PAL_WHITE );
            cell( X[2], 20, t.head[t.campaigns ? 5 : 2], PAL_WHITE );
            if ( !t.campaigns )
                cell( X[3], 20, t.head[3], PAL_WHITE );
            cell( t.campaigns ? X[5] : X[4], 20, t.head[4], PAL_WHITE );
            for ( int i = 0; i < ROWS; ++i ) {
                const int high = t.campaigns == t.highCampaign ? t.highlighted : -1, n = i == ROWS - 1 && high >= ROWS ? high : i, y = ROW_Y + i * ROW_H; /* the new one is seen in any case */
                const uint8_t ink = n == high ? inkYellow : PAL_WHITE;
                char s[52];
                snprintf( s, sizeof s, "%d", n + 1 );
                cell( X[0], y, s, ink );
                if ( n >= t.scores[t.campaigns]->count )
                    continue;
                const Score & o = t.scores[t.campaigns]->row[n];
                const auto fits = [&]( const char * from, const int w ) { /* cut, if it is too long */
                    snprintf( s, sizeof s, "%s", from );
                    for ( size_t k = strlen( s ); k && textWidth( s, MEDIUM ) > w; )
                        s[--k] = 0;
                    return s;
                };
                cell( X[1], y, fits( o.player, 120 ), ink );
                cell( X[2], y, fits( o.land, 196 ), ink );
                snprintf( s, sizeof s, "%u", o.days );
                if ( !t.campaigns )
                    cell( X[3], y, s, ink );
                snprintf( s, sizeof s, "%u", o.points );
                cell( t.campaigns ? X[5] : X[4], y, s, ink );
                if ( const int rank = t.campaigns ? o.points / 5 : o.points )
                    draw( b, *t.small, scoreCreature( rank ) + 2, 670, y - 15 );
            }
            drawButtons( b );
        }

        void colours() /* the film's have their own numbers */
        {
            for ( int i = 0; i < 256; ++i )
                t.lut[i] = paletteNearest( film.rgb[i][0], film.rgb[i][1], film.rgb[i][2] );
        }
        void line( const Archives & a, const int n, char * to, const uint32_t size )
        {
            worldLine( a.pictures, &n, 1, to, size );
        }
        bool begin( const Archives & a, const Kind kind )
        {
            screenDrop();
            scoresClose();
            cacheSize( 0 );
            lastError = nullptr;
            t.kind = kind;
            t.a = &a;
            t.armed = -1;
            if ( paletteBegin() )
                return true;
            t.kind = CLOSED;
            return false;
        }
        bool load( const Archives & a, const Place * const p, const int count )
        {
            bool ok = true;
            for ( int i = 0; i < count; ++i )
                ok = ok && ( t.button[i] = spriteLoad( a.sprites, p[i].def ) ) && t.button[i]->frames > 1;
            return ok;
        }
        bool ready( const Archives & a, bool ok, const Cover draw )
        {
            ok = ok && spriteLoad( a.sprites, "cradvntr.def" ) && swapSync();
            const char * const why = lastError;
            paint::countSkin();
            inksCount();
            paletteEnd( true );
            if ( !ok ) {
                scoresClose();
                lastError = why ? why : "a picture of the high scores is missing";
                return false;
            }
            inksFind();
            spritesRemap();
            for ( Image * const i : { &back[0], &back[1], &window } )
                i->remap();
            cacheSize( 256 * 1024 );
            sceneCover( draw );
            touchAll();
            return true;
        }
        void filmed() /* a new frame is there */
        {
            if ( film.fresh ) {
                colours();
                touch( 0, 0, GAME_W, GAME_H );
                return;
            }
            for ( int i = 0; i < ( film.h + Film::ROW - 1 ) / Film::ROW; ++i )
                if ( film.from[i] < film.to[i] )
                    touch( film.from[i], i * Film::ROW, film.to[i] - film.from[i], Film::ROW );
        }
        void act( const int i )
        {
            if ( t.kind == ENDING ) {
                t.next = i == OKAY && t.name[0] ? SCORES_NAMED : SCORES_BACK;
                return;
            }
            if ( i == RESET || i == EXIT )
                t.next = i == RESET ? SCORES_RESET : SCORES_BACK;
            else if ( t.campaigns != ( i == CAMPAIGNS ) ) {
                t.campaigns = i == CAMPAIGNS;
                touchAll();
            }
        }
        void ask() /* the film was seen: the name, or the end */
        {
            if ( !t.won )
                t.next = SCORES_BACK;
            else if ( !t.naming ) {
                t.naming = true;
                touch( BOX_X, BOX_Y, BOX_W, BOX_H );
            }
        }
    }

    int scoreCreature( const int points )
    {
        const int n = points <= 0 ? 0 : points <= 184 ? ( points - 1 ) / 4 : 46 + ( points - 185 ) / 3;
        return RANKS[std::min<int>( n, sizeof RANKS - 1 )];
    }

    void Scores::clear()
    {
        char kept[sizeof last];
        memcpy( kept, last, sizeof kept );
        const bool known = right();
        memset( this, 0, sizeof *this );
        if ( known )
            memcpy( last, kept, sizeof last );
        magic = MAGIC;
    }

    int Scores::add( const Score & s )
    {
        int at = 0;
        while ( at < count && row[at].points > s.points )
            ++at;
        if ( at == MOST ) /* the last one is his, all the same */
            --at;
        count = std::min<int32_t>( count + 1, MOST );
        memmove( row + at + 1, row + at, ( count - 1 - at ) * sizeof row[0] );
        row[at] = s;
        return at;
    }

    bool endingOpen( const Archives & a, const char * const films, const bool won, const Result & r, const char * const name )
    {
        if ( !begin( a, ENDING ) )
            return false;
        t.won = won;
        snprintf( t.films, sizeof t.films, "%s", films );
        snprintf( t.name, sizeof t.name, "%s", name );
        const auto count = [] {
            for ( const uint8_t * const c : film.rgb )
                paletteCount( c[0], c[1], c[2], 3000 );
        };
        if ( won && film.open( films, "HSLOOP.SMK" ) && film.next() ) /* its colours are wanted now */
            count();
        t.still = !film.open( films, won ? "HSANIM.SMK" : "LOSEGAME.SMK" ) || !film.next();
        if ( t.still && !won ) {
            const char * const why = lastError;
            paletteEnd( false );
            scoresClose();
            lastError = why;
            return false;
        }
        if ( !t.still )
            count();
        else
            film.drop();
        lastError = nullptr;
        textHigh( &a.pictures );
        if ( won ) {
            for ( int i = 0; i < COLUMNS; ++i )
                line( a, i < 4 ? 439 + i : 677, t.caption[i], sizeof t.caption[i] );
            line( a, 97, t.prompt, sizeof t.prompt );
            static const char * const levels[5] = { "Easy", "Normal", "Hard", "Expert", "Impossible" };
            snprintf( t.value[0], sizeof t.value[0], "%d", r.days );
            snprintf( t.value[1], sizeof t.value[1], "%d", r.base );
            snprintf( t.value[2], sizeof t.value[2], "%s", levels[std::max( 0, std::min( r.difficulty, 4 ) )] );
            snprintf( t.value[3], sizeof t.value[3], "%d", r.points );
            snprintf( t.value[4], sizeof t.value[4], "%s", r.rank );
        }
        const bool ok = !won || ( window.load( a.pictures, "highname.pcx" ) && load( a, NAME_BUTTON, 2 ) );
        if ( !ready( a, ok, drawEnding ) )
            return false;
        colours();
        return true;
    }

    bool scoresOpen( const Archives & a, const Scores & scores, const Scores & campaigns, const int highlighted, const bool ofCampaigns )
    {
        if ( !begin( a, TABLE ) )
            return false;
        t.scores[0] = &scores;
        t.scores[1] = &campaigns;
        t.campaigns = t.highCampaign = ofCampaigns;
        t.highlighted = highlighted;
        static const int lines[6] = { 434, 435, 436, 437, 76, 673 };
        for ( int i = 0; i < 6; ++i )
            line( a, lines[i], t.head[i], sizeof t.head[i] );
        return ready( a,
                      back[0].load( a.pictures, "hiscore.pcx" ) && back[1].load( a.pictures, "hiscore2.pcx" ) && load( a, TABLE_BUTTON, 4 )
                          && ( t.small = spriteLoad( a.sprites, "cprsmall.def" ) ),
                      drawTable );
    }

    void scoresTouch()
    {
        t.highlighted = -1;
        touchAll();
    }

    bool scoresCampaigns()
    {
        return t.campaigns;
    }

    void scoresClose()
    {
        if ( t.kind == CLOSED )
            return;
        sceneCover( nullptr );
        film.drop();
        for ( Image * const i : { &back[0], &back[1], &window } )
            i->drop();
        textHigh( nullptr );
        spritesDrop();
        cacheSize( 0 );
        t = {};
    }

    void scoresMouse( const int x, const int y, const bool click, const bool held )
    {
        int under = -1;
        for ( int i = 0; i < buttons(); ++i )
            if ( x >= place( i ).x && y >= place( i ).y && x < place( i ).x + t.button[i]->fullW && y < place( i ).y + t.button[i]->fullH )
                under = i;
        if ( click ) {
            if ( t.kind == ENDING && !t.naming )
                return ask();
            touchButton( t.armed );
            t.armed = under;
            if ( under >= 0 )
                buttonSound();
            t.inside = under >= 0;
            touchButton( under );
        }
        else if ( t.armed >= 0 ) {
            const int was = t.armed;
            const bool on = under == was;
            if ( on != t.inside || !held )
                touchButton( was );
            t.inside = on;
            if ( !held ) {
                t.armed = -1;
                if ( on )
                    act( was );
            }
        }
    }

    void scoresKey( const char c )
    {
        if ( t.kind == TABLE ) {
            if ( c == 13 || c == 27 )
                act( EXIT );
            return;
        }
        if ( !t.naming )
            return ask();
        size_t n = strlen( t.name );
        if ( c == 13 || c == 27 )
            act( c == 13 ? OKAY : CANCEL );
        else if ( c == 8 && n )
            t.name[n - 1] = 0;
        else if ( c >= ' ' && n + 1 < sizeof t.name - 3 && ( c != ' ' || n ) ) {
            t.name[n] = c;
            t.name[n + 1] = 0;
        }
        touchName();
    }

    void scoresStep( const uint32_t ms )
    {
        if ( t.kind != ENDING || t.still )
            return;
        t.clock += ms;
        if ( t.clock < static_cast<uint32_t>( film.ms ) )
            return;
        t.clock = std::min<uint32_t>( t.clock - film.ms, film.ms ); /* a slow card: the film is longer */
        if ( film.next() )
            return filmed();
        if ( !t.won ) { /* the last picture stays till a key, or the end */
            t.still = true;
            t.next = SCORES_BACK;
            return;
        }
        if ( !t.loops ) {
            t.loops = true;
            if ( film.open( t.films, "HSLOOP.SMK" ) && film.next() )
                return filmed();
            t.still = true;
            touchAll();
            return;
        }
        film.again();
        t.still = !film.next();
        filmed();
    }

    ScoresDo scoresNext()
    {
        const ScoresDo n = t.next;
        t.next = SCORES_STAY;
        return n;
    }

    const char * scoresName()
    {
        return t.name;
    }
}
