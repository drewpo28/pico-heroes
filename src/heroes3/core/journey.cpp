/*
 * pico-heroes3 - see journey.h. The places are the original's, as VCMI has them (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "journey.h"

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
        constexpr int MOST = 7;                                /* campaigns in a set */
        constexpr int PLATE_W = 200, PLATE_H = 116;            /* one's picture */
        constexpr int TEXT_X = 100, TEXT_Y = 500, TEXT_W = 600, TEXT_H = 100; /* what is told */
        constexpr int GIFT_X = 475, GIFT_Y = 455, GIFT_STEP = 68, GIFT_W = 58, GIFT_H = 64;
        constexpr int LEVEL_X = 709, LEVEL_Y = 455;

        enum Kind : uint8_t
        {
            CLOSED,
            SET,
            STAGE,
            FILM
        };
        enum Push : uint8_t
        {
            BEGIN,
            BACK,
            EASIER,
            HARDER,
            PUSHES
        };
        struct Place
        {
            const char * def;
            int16_t x, y;
        };
        constexpr Place STAGE_BUTTON[PUSHES] = { { "cbbegib.def", 475, 536 }, { "cbcancb.def", 624, 536 }, { "scnrblf.def", 694, 508 }, { "scnrbrt.def", 738, 508 } };
        constexpr Place EXIT = { "cmpscan.def", 658, 482 };

        struct Bar /* a text in a box, with a slider if it is long */
        {
            int16_t y, h;
            int at, most; /* the first line shown, the last it can be; -1: not known yet */
        };
        struct State
        {
            Kind kind;
            JourneyDo next;
            const Archives * a;
            Sprite * button[PUSHES];
            int armed; /* a button; PUSHES + a campaign, a scenario */
            bool inside;
            int chosen;
            /* a set */
            int first, count;
            uint32_t won;
            char name[MOST][64];
            bool open[MOST];
            /* a campaign */
            const Campaign * c;
            const Crusade * now;
            int gift, level;
            Bar bar[2]; /* of the campaign, of the scenario */
            Bar * held;
            int arrow;
            uint32_t arrowMs, clock;
            Sprite *up, *down, *thumb, *sizes, *flags, *levels[5];
            Sprite * look[STAGES][GIFTS];
            int16_t frame[STAGES][GIFTS];
            char caption[6][40]; /* what is on the panel */
            /* a film */
            const char * films;
            char then[16]; /* the one that goes round after it */
            const char * text;
            bool still, once; /* once: with its end all is over */
            int fx, fy;
            uint32_t speaks, told, wait; /* ms: the voice, since it began, a frame's rest */
            int textH, by;               /* by: how far the text has gone */
            uint8_t lut[256];
        };
        State t H3_COLD;
        Film film H3_COLD;
        Image back H3_COLD, panel H3_COLD, mark H3_COLD, plate[MOST] H3_COLD, land[STAGES][2] H3_COLD, special[STAGES][GIFTS] H3_COLD;

        template <class F>
        void images( F f )
        {
            for ( Image * const i : { &back, &panel, &mark } )
                f( *i );
            for ( Image & i : plate )
                f( i );
            for ( auto & l : land )
                for ( Image & i : l )
                    f( i );
            for ( auto & l : special )
                for ( Image & i : l )
                    f( i );
        }

        CampaignRegion regionOf( const int stage, const int what )
        {
            return campaignRegion( t.c->land, stage, what, t.c->stage[stage].colour );
        }
        Boon giftOf( const int stage, const int i )
        {
            return t.c->stage[stage].gift[i];
        }
        void cell( const int n, char * to, const uint32_t size )
        {
            worldLine( t.a->pictures, &n, 1, to, size );
        }

        const Place & place( const int i )
        {
            return t.kind == SET ? EXIT : STAGE_BUTTON[i];
        }
        bool works( const int i )
        {
            return t.button[i] && ( i < EASIER || ( i == EASIER ? t.level > 0 : t.level < 4 ) );
        }
        void touchButton( const int i )
        {
            if ( i >= 0 && i < PUSHES && t.button[i] )
                touch( place( i ).x, place( i ).y, t.button[i]->fullW, t.button[i]->fullH );
        }
        void drawButtons( const Band & b )
        {
            for ( int i = 0; i < PUSHES; ++i )
                if ( t.button[i] )
                    draw( b, *t.button[i], t.armed == i && t.inside ? 1 : !works( i ) && t.button[i]->frames > 2 ? 2 : 0, place( i ).x, place( i ).y );
        }
        void frameOf( const Band & b, const int x, const int y, const int w, const int h )
        {
            frameDraw( b, x, y, w, h, inkYellow );
            frameDraw( b, x + 1, y + 1, w - 2, h - 2, inkYellow );
        }

        /* ---- a set ---- */
        void drawSet( const Band & b )
        {
            back.draw( b, 0, 0 );
            if ( t.count < MOST ) /* one place is of no campaign: the plain stone of the upper row */
                back.draw( b.cut( 402, 412, 206, 120 ), 402 - 294, 412 - 70 );
            for ( int i = 0; i < t.count; ++i ) {
                if ( plate[i].px && !t.open[i] ) /* locked, as this set has it */
                    plate[i].draw( b, campaignPlace( t.first + i ).x - 2, campaignPlace( t.first + i ).y );
                if ( !t.open[i] )
                    continue;
                const CampaignPlace p = campaignPlace( t.first + i );
                plate[i].draw( b, p.x, p.y );
                if ( t.won >> ( t.first + i ) & 1 )
                    mark.draw( b, p.x, p.y );
                if ( i == t.chosen )
                    textMiddle( b, p.x + PLATE_W / 2, p.y + PLATE_H + 20 - textHeight( MEDIUM ) / 2, t.name[i], inkYellow, MEDIUM );
            }
            drawButtons( b );
        }
        void touchPlate( const int i )
        {
            if ( i >= 0 ) {
                const CampaignPlace p = campaignPlace( t.first + i );
                touch( p.x - 50, p.y, PLATE_W + 100, PLATE_H + 36 );
            }
        }

        /* ---- a campaign ---- */
        void barDraw( const Band & b, Bar & r, const char * const text )
        {
            if ( r.y >= b.y + b.h || r.y + r.h <= b.y )
                return;
            const auto lines = [&]( const Band & to, const int w ) { return textLines( to, 480, r.y, w, r.h, text, PAL_WHITE, SMALL, r.at ); };
            const int fit = r.h / textHeight( SMALL );
            if ( r.most < 0 && lines( {}, 286 ) <= fit ) /* there is no slider */
                r.most = 0;
            else if ( r.most < 0 )
                r.most = std::max( lines( {}, 264 ) - fit, 1 );
            lines( b, r.most ? 264 : 286 );
            if ( !r.most )
                return;
            const Band c = b.cut( 751, r.y, 16, r.h );
            for ( int i = 0; c.w && i < c.h; ++i )
                memset( c.px + i * c.stride, PAL_BLACK, c.w );
            draw( b, *t.up, t.held == &r && t.arrow < 0, 751, r.y );
            draw( b, *t.down, t.held == &r && t.arrow > 0, 751, r.y + r.h - 16 );
            draw( b, *t.thumb, t.held == &r && !t.arrow, 751, r.y + 16 + ( r.h - 48 ) * r.at / r.most );
        }
        void barScroll( Bar & r, const int to )
        {
            const int at = std::max( 0, std::min( to, r.most ) );
            if ( at != r.at )
                touch( 480, r.y, 288, r.h );
            r.at = at;
        }
        void left( const Band & b, const int x, const int y, const char * s, const uint8_t ink, const Letters l, const int w )
        {
            if ( y >= b.y + b.h || y + 30 <= b.y )
                return;
            const Letters is = l == BIG && textWidth( s, BIG ) > w ? textWidth( s, MEDIUM ) > w ? SMALL : MEDIUM : l;
            textDraw( b, x, y + ( textHeight( l ) - textHeight( is ) ) / 2, s, ink, is );
        }
        void drawStage( const Band & b )
        {
            back.draw( b, 0, 0 );
            for ( int i = 0; i < t.c->stages; ++i )
                if ( const Image & m = land[i][i == t.chosen]; m.px ) {
                    const CampaignRegion r = regionOf( i, 0 );
                    m.draw( b, r.x, r.y );
                }
            panel.draw( b, 456, 6 );
            left( b, 481, 28, t.c->name, inkYellow, BIG, 250 );
            left( b, 481, 63, t.caption[0], inkYellow, SMALL, 280 );
            barDraw( b, t.bar[0], t.c->at( t.c->about ) );
            drawButtons( b );
            if ( t.chosen < 0 )
                return;
            const Stage & s = t.c->stage[t.chosen];
            draw( b, *t.sizes, s.head.size <= 36 ? 0 : s.head.size <= 72 ? 1 : s.head.size <= 108 ? 2 : 3, 735, 26 );
            left( b, 481, 219, s.head.name, inkYellow, BIG, 285 );
            left( b, 481, 253, t.caption[1], inkYellow, SMALL, 280 );
            barDraw( b, t.bar[1], t.c->at( s.about ) );
            /* the person's side and the others */
            int me = s.player;
            if ( t.gift >= 0 && ( giftOf( t.chosen, t.gift ).is == GIFT_HEROES || giftOf( t.chosen, t.gift ).is == GIFT_HERO ) )
                me = giftOf( t.chosen, t.gift ).player;
            for ( int side = 0, x = 486; side < 2; ++side, x += 12 ) {
                left( b, x, 409, t.caption[4 + side], PAL_WHITE, SMALL, 100 );
                x += textWidth( t.caption[4 + side] ) + 4;
                for ( int i = 0; i < 8; ++i )
                    if ( s.head.players >> i & 1 && ( i != me && ( s.head.team[i] != s.head.team[me] || s.head.team[me] > 7 ) ) == ( side == 1 ) ) {
                        draw( b, *t.flags, i, x, 406 );
                        x += 15;
                    }
            }
            if ( s.gifts )
                left( b, 475, 432, t.caption[2], PAL_WHITE, SMALL, 200 );
            for ( int i = 0; i < s.gifts; ++i ) {
                const int x = GIFT_X + GIFT_STEP * i;
                if ( t.look[t.chosen][i] )
                    draw( b, *t.look[t.chosen][i], t.frame[t.chosen][i], x, GIFT_Y );
                else
                    special[t.chosen][i].draw( b, x, GIFT_Y );
                if ( i == t.gift )
                    frameOf( b, x - 2, GIFT_Y - 2, GIFT_W + 4, GIFT_H + 4 );
            }
            textMiddle( b, 724, 432, t.caption[3], PAL_WHITE, MEDIUM );
            draw( b, *t.levels[t.level], 0, LEVEL_X, LEVEL_Y );
        }
        void take( const int stage )
        {
            if ( stage < 0 || !t.c->open( *t.now, stage ) )
                return;
            t.chosen = stage;
            const int was = t.now->now == stage ? t.now->gift[stage] - 1 : 0;
            t.gift = t.c->stage[stage].gifts ? std::max( 0, std::min<int>( was, t.c->stage[stage].gifts - 1 ) ) : -1;
            if ( !t.c->levels )
                t.level = t.c->stage[stage].level;
            t.bar[1].at = 0;
            t.bar[1].most = -1;
            touchAll();
        }
        int regionAt( const int x, const int y )
        {
            if ( x < 456 || x >= 786 || y < 6 || y >= 591 )
                for ( int i = t.c->stages; i--; )
                    if ( const Image & m = land[i][0]; m.px ) {
                        const CampaignRegion r = regionOf( i, 0 );
                        const int u = x - r.x, v = y - r.y;
                        if ( u >= 0 && v >= 0 && u < m.w && v < m.h && m.px[v * m.w + u] != PAL_BLACK )
                            return i;
                    }
            return -1;
        }
        int giftAt( const int x, const int y )
        {
            const int i = ( x - GIFT_X + GIFT_STEP ) / GIFT_STEP - 1;
            return t.chosen >= 0 && x >= GIFT_X && i < t.c->stage[t.chosen].gifts && x < GIFT_X + i * GIFT_STEP + GIFT_W && y >= GIFT_Y && y < GIFT_Y + GIFT_H ? i : -1;
        }

        /* ---- a film ---- */
        void drawFilm( const Band & b )
        {
            for ( int y = 0; y < b.h; ++y ) {
                uint8_t * const to = b.px + y * b.stride;
                const int from = b.y + y - t.fy, x0 = std::max( t.fx - b.x, 0 ), x1 = std::min( t.fx + film.w - b.x, b.w );
                memset( to, PAL_BLACK, b.w );
                if ( !film.px || from < 0 || from >= film.h )
                    continue;
                const uint8_t * const p = film.px + from * film.w + b.x - t.fx;
                for ( int x = x0; x < x1; ++x )
                    to[x] = t.lut[p[x]];
            }
            for ( const auto & r : { paint::Rect{ 0, 0, GAME_W, 180 }, paint::Rect{ 0, 550, GAME_W, 50 }, paint::Rect{ 0, 180, 74, 370 }, paint::Rect{ 726, 180, 74, 370 } } )
                if ( back.px )
                    back.draw( b.cut( r.x, r.y, r.w, r.h ), 0, 0 );
            const Band c = b.cut( TEXT_X, TEXT_Y, TEXT_W, TEXT_H );
            if ( c.w && c.h )
                textBox( c, TEXT_X, TEXT_Y - t.by, TEXT_W, t.textH, t.text, inkGold, BIG );
        }
        void colours()
        {
            for ( int i = 0; i < 256; ++i )
                t.lut[i] = paletteNearest( film.rgb[i][0], film.rgb[i][1], film.rgb[i][2] );
        }
        void count() /* the picture that is there now, a pixel of many */
        {
            static uint32_t used[256] H3_COLD;
            memset( used, 0, sizeof used );
            for ( int i = 0; i < film.w * film.h; i += 7 )
                ++used[film.px[i]];
            for ( int i = 0; i < 256; ++i ) /* and those that are not yet seen */
                paletteCount( film.rgb[i][0], film.rgb[i][1], film.rgb[i][2], 100 + used[i] );
        }
        void filmed()
        {
            if ( film.fresh ) {
                colours();
                touch( t.fx, t.fy, film.w, film.h );
                return;
            }
            for ( int i = 0; i < ( film.h + Film::ROW - 1 ) / Film::ROW; ++i )
                if ( film.from[i] < film.to[i] )
                    touch( t.fx + film.from[i], t.fy + i * Film::ROW, film.to[i] - film.from[i], Film::ROW );
        }

        bool begin( const Archives & a, const Kind kind )
        {
            screenDrop();
            journeyClose();
            cacheSize( 0 );
            lastError = nullptr;
            t.kind = kind;
            t.a = &a;
            t.armed = t.chosen = t.gift = -1;
            if ( paletteBegin() )
                return true;
            t.kind = CLOSED;
            return false;
        }
        bool ready( bool ok, const Cover draw )
        {
            ok = ok && spriteLoad( t.a->sprites, "cradvntr.def" ) && swapSync();
            const char * const why = lastError;
            paint::countSkin();
            inksCount();
            paletteEnd( true );
            if ( !ok ) {
                journeyClose();
                lastError = why ? why : "a picture of the campaigns is missing";
                return false;
            }
            inksFind();
            spritesRemap();
            images( []( Image & i ) { i.remap(); } );
            images( [&ok]( const Image & i ) { ok = ok && ( i.px || !i.w ); } );
            if ( !ok ) {
                journeyClose();
                lastError = "no memory for the campaign's pictures";
                return false;
            }
            cacheSize( 256 * 1024 );
            sceneCover( draw );
            touchAll();
            return true;
        }
        void act( const int i )
        {
            if ( t.kind == SET || i == BACK )
                t.next = JOURNEY_BACK;
            else if ( i == BEGIN )
                t.next = t.chosen >= 0 ? JOURNEY_GOES : JOURNEY_STAY;
            else
                journeyHarder( i == EASIER ? -1 : 1 );
        }
    }

    bool journeySet( const Archives & a, const int set, const uint32_t won )
    {
        if ( !begin( a, SET ) )
            return false;
        t.first = campaignFirst( set );
        t.count = std::min( campaignFirst( set + 1 ) - t.first, MOST );
        t.won = won;
        bool ok = back.load( a.pictures, set == 2 ? "campbkx2.pcx" : "campback.pcx" ) && mark.load( a.pictures, "campchk.pcx", true );
        for ( int i = 0; i < t.count && ok; ++i ) {
            const CampaignPlace p = campaignPlace( t.first + i );
            t.open[i] = campaignThere( a, t.first + i );
            for ( int k = 0; k < t.count; ++k )
                if ( p.needs >> k & 1 && !( won >> ( t.first + k ) & 1 ) )
                    t.open[i] = false;
            if ( !t.open[i] ) {
                if ( set == 1 && campaignThere( a, t.first + i ) && campaignPictures( a, t.first + i ).has( "camp1fwx.pcx" ) )
                    ok = plate[i].load( campaignPictures( a, t.first + i ), "camp1fwx.pcx" );
                continue;
            }
            char file[16];
            snprintf( file, sizeof file, "%s.pcx", p.picture );
            ok = plate[i].load( campaignPictures( a, t.first + i ), file );
            campaignTitle( a, t.first + i, t.name[i], sizeof t.name[i] );
        }
        ok = ok && ( t.button[BACK] = spriteLoad( a.sprites, EXIT.def ) );
        return ready( ok, drawSet );
    }

    bool journeyStage( const Archives & a, const Campaign & c, const Crusade & now )
    {
        if ( !begin( a, STAGE ) )
            return false;
        t.c = &c;
        t.now = &now;
        t.level = now.difficulty;
        t.bar[0] = { 86, 117, 0, -1 };
        t.bar[1] = { 276, 112, 0, -1 };
        char file[24];
        snprintf( file, sizeof file, "%.2s_bg.pcx", regionOf( 0, 0 ).picture );
        bool ok = back.load( a.pictures, file ) && panel.load( a.pictures, "campbrf.pcx", true );
        int first = -1;
        for ( int i = 0; i < c.stages && ok; ++i ) {
            const bool open = c.open( now, i );
            if ( now.has( i ) )
                ok = land[i][0].load( a.pictures, regionOf( i, 2 ).picture, true );
            if ( !open )
                continue;
            if ( first < 0 || i == now.now )
                first = i;
            ok = land[i][0].load( a.pictures, regionOf( i, 0 ).picture, true ) && land[i][1].load( a.pictures, regionOf( i, 1 ).picture, true );
            for ( int k = 0; k < c.stage[i].gifts && ok; ++k ) {
                static BoonLook look H3_COLD;
                boonLook( a, c, i, k, look );
                t.frame[i][k] = static_cast<int16_t>( look.frame );
                if ( look.frame < 0 )
                    ok = special[i][k].load( a.pictures, look.picture );
                else
                    ok = ( t.look[i][k] = spriteLoad( a.sprites, look.picture ) ) && look.frame < t.look[i][k]->frames;
            }
        }
        for ( int i = 0; i < PUSHES && ok; ++i )
            /* the original leaves BACK out once something is won; here there is no other way out, and how far it has come is kept */
            ok = ( i >= EASIER && !c.levels ) || ( t.button[i] = spriteLoad( a.sprites, STAGE_BUTTON[i].def ) );
        for ( int i = 0; i < 5 && ok; ++i ) {
            snprintf( file, sizeof file, "gspbut%d.def", i + 3 );
            ok = ( t.levels[i] = spriteLoad( a.sprites, file ) );
        }
        ok = ok && ( t.up = spriteLoad( a.sprites, "scnrbup.def" ) ) && ( t.down = spriteLoad( a.sprites, "scnrbdn.def" ) ) && ( t.thumb = spriteLoad( a.sprites, "scnrbsl.def" ) )
             && ( t.sizes = spriteLoad( a.sprites, "scnrmpsz.def" ) ) && ( t.flags = spriteLoad( a.sprites, "itgflags.def" ) );
        static const int16_t lines[6] = { 39, 497, 72, 493, 391, 392 };
        for ( int i = 0; i < 6; ++i )
            cell( lines[i], t.caption[i], sizeof t.caption[i] );
        if ( const char * const last = strrchr( t.caption[3], ' ' ) ) /* "Player Difficulty" */
            memmove( t.caption[3], last + 1, strlen( last ) );
        if ( !ready( ok, drawStage ) )
            return false;
        take( first );
        return true;
    }

    bool journeyTell( const Archives & a, const char * const films, const Campaign & c, const Telling & told, const uint32_t speaks )
    {
        const char * then = nullptr;
        const char * const name = told.text || told.film || told.voice[0] ? campaignFilm( told.film, then ) : "";
        if ( ( !name[0] && !told.text ) || !begin( a, FILM ) )
            return false;
        t.films = films;
        t.text = c.at( told.text );
        t.speaks = speaks;
        char file[24];
        if ( then ) {
            snprintf( t.then, sizeof t.then, "%s.SMK", then );
            if ( film.open( films, t.then ) && film.next() ) /* its colours are wanted now */
                count();
        }
        snprintf( file, sizeof file, "%s.SMK", name );
        t.still = !name[0] || !film.open( films, file ) || !film.next();
        if ( !t.still )
            count();
        else
            film.drop();
        lastError = nullptr;
        if ( !ready( true, drawFilm ) )
            return false;
        colours();
        t.fy = film.h <= 400 ? 100 : 0;
        const Band none = {};
        const int step = textHeight( BIG ), lines = t.text[0] ? textLines( none, 0, 0, TEXT_W, 0, t.text, 0, BIG, 0 ) : 0;
        t.textH = lines * step;
        t.by = lines > 3 ? -50 : lines == 3 ? -25 : 0;
        return true;
    }

    bool journeyFilm( const Archives & a, const char * const films, const char * const name, const char * const rim )
    {
        if ( !begin( a, FILM ) )
            return false;
        t.films = films;
        t.text = "";
        t.once = true;
        const bool ok = film.open( films, name ) && film.next();
        if ( ok ) {
            count();
            if ( !back.load( a.pictures, rim ) )
                back.drop();
        }
        if ( !ready( ok, drawFilm ) )
            return false;
        colours();
        t.fx = ( GAME_W - film.w ) / 2;
        t.fy = back.px ? 180 + ( 371 - film.h ) / 2 : ( GAME_H - film.h ) / 2;
        return true;
    }

    void journeyClose()
    {
        if ( t.kind == CLOSED )
            return;
        sceneCover( nullptr );
        film.drop();
        images( []( Image & i ) { i.drop(); } );
        spritesDrop();
        cacheSize( 0 );
        t = {};
    }

    void journeyMouse( const int x, const int y, const bool click, const bool held, const int wheel )
    {
        if ( t.kind == CLOSED )
            return;
        if ( t.kind == FILM ) {
            if ( click )
                t.next = JOURNEY_GOES;
            return;
        }
        int under = -1;
        for ( int i = 0; i < PUSHES; ++i )
            if ( works( i ) && x >= place( i ).x && y >= place( i ).y && x < place( i ).x + t.button[i]->fullW && y < place( i ).y + t.button[i]->fullH )
                under = i;
        if ( t.kind == SET ) {
            static int wasX, wasY; /* a mouse that lies still leaves the keys' choice */
            const bool moved = x != wasX || y != wasY;
            wasX = x;
            wasY = y;
            for ( int i = 0; i < t.count && under < 0; ++i )
                if ( const CampaignPlace p = campaignPlace( t.first + i ); t.open[i] && x >= p.x && y >= p.y && x < p.x + PLATE_W && y < p.y + PLATE_H )
                    under = PUSHES + i;
            if ( const int on = under >= PUSHES ? under - PUSHES : -1; ( moved || click ) && on != t.chosen ) {
                touchPlate( t.chosen );
                touchPlate( t.chosen = on );
            }
        }
        else {
            if ( click && under < 0 ) {
                if ( const int gift = giftAt( x, y ); gift >= 0 )
                    journeyGift( gift - t.gift );
                else if ( const int at = regionAt( x, y ); at >= 0 && at != t.chosen && t.c->open( *t.now, at ) )
                    buttonSound(), take( at );
            }
            for ( Bar & r : t.bar ) {
                const bool on = y >= r.y && y < r.y + r.h;
                if ( wheel && on && x >= 456 )
                    barScroll( r, r.at - wheel );
                if ( !click || !on || x < 751 || x >= 767 || r.most <= 0 )
                    continue;
                t.held = &r;
                t.arrow = y < r.y + 16 ? -1 : y >= r.y + r.h - 16 ? 1 : 0;
                t.arrowMs = t.clock + 300; /* then it repeats */
                barScroll( r, r.at + t.arrow );
                touch( 751, r.y, 16, r.h );
            }
            if ( t.held && held && !t.arrow ) {
                const int run = t.held->h - 48;
                barScroll( *t.held, ( ( y - t.held->y - 24 ) * t.held->most + run / 2 ) / run );
            }
            else if ( t.held && !held ) {
                touch( 751, t.held->y, 16, t.held->h );
                t.held = nullptr;
                t.arrow = 0;
            }
        }
        if ( click ) {
            touchButton( t.armed );
            t.armed = under;
            t.inside = under >= 0;
            if ( under >= 0 )
                buttonSound();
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
                if ( on && was >= PUSHES )
                    t.next = JOURNEY_GOES;
                else if ( on )
                    act( was );
            }
        }
    }

    void journeyMove( const int by )
    {
        if ( t.kind == SET ) {
            int to = t.chosen;
            for ( int n = 0; n < t.count; ++n ) {
                to = to < 0 ? ( by > 0 ? 0 : t.count - 1 ) : ( to + by + t.count ) % t.count;
                if ( t.open[to] )
                    break;
            }
            if ( to >= 0 && t.open[to] && to != t.chosen ) {
                touchPlate( t.chosen );
                touchPlate( t.chosen = to );
            }
        }
        else if ( t.kind == STAGE && t.chosen >= 0 )
            for ( int i = 1; i < t.c->stages; ++i )
                if ( const int to = ( t.chosen + by * i + t.c->stages * i ) % t.c->stages; t.c->open( *t.now, to ) )
                    return take( to );
    }

    void journeyGift( const int by )
    {
        if ( t.kind != STAGE || t.gift < 0 || !by )
            return;
        const int n = t.c->stage[t.chosen].gifts;
        t.gift = ( t.gift + by % n + n ) % n;
        buttonSound();
        touch( GIFT_X - 2, GIFT_Y - 2, GIFTS * GIFT_STEP, GIFT_H + 4 );
        touch( 480, 404, 300, 26 ); /* he may play for another one with it */
    }

    void journeyHarder( const int by )
    {
        if ( t.kind != STAGE || !t.c->levels )
            return;
        t.level = std::max( 0, std::min( t.level + by, 4 ) );
        touch( 690, LEVEL_Y, 70, 72 );
    }

    void journeyStep( const uint32_t ms )
    {
        t.clock += ms;
        if ( t.kind == STAGE && t.held && t.arrow && t.clock >= t.arrowMs ) {
            t.arrowMs = t.clock + 60;
            barScroll( *t.held, t.held->at + t.arrow );
        }
        if ( t.kind != FILM )
            return;
        /* the text goes by as long as the voice speaks */
        t.told += ms;
        const int whole = std::max( t.textH - 50, 0 ), begins = t.textH > 3 * textHeight( BIG ) ? -50 : t.textH == 3 * textHeight( BIG ) ? -25 : 0;
        const uint32_t each = t.speaks && t.textH ? std::max<uint32_t>( t.speaks / t.textH, 1 ) : 150;
        if ( const int by = begins + static_cast<int>( std::min<uint32_t>( t.told / each, whole ) ); by != t.by ) {
            t.by = by;
            touch( TEXT_X, TEXT_Y, TEXT_W, TEXT_H );
        }
        if ( !t.once && t.told > std::max( t.speaks + 3000, each * whole + ( t.speaks ? 3000 : 8000 ) ) && ( t.still || t.then[0] == 0 ) )
            t.next = JOURNEY_GOES;
        if ( t.still )
            return;
        t.wait += ms;
        if ( t.wait < static_cast<uint32_t>( film.ms ) )
            return;
        t.wait = std::min<uint32_t>( t.wait - film.ms, film.ms ); /* a slow card: the film is longer */
        if ( film.next() )
            return filmed();
        if ( t.then[0] ) {
            char name[16];
            memcpy( name, t.then, sizeof name );
            t.then[0] = 0;
            if ( film.open( t.films, name ) && film.next() ) {
                colours();
                touch( 0, 0, GAME_W, GAME_H );
                return;
            }
            t.still = true;
            return touchAll();
        }
        if ( t.once ) {
            t.next = JOURNEY_GOES;
            t.still = true;
            return;
        }
        film.again();
        t.still = !film.next();
        filmed();
    }

    bool journeyTip( const int x, const int y, Tip & to, const Archives & a )
    {
        if ( t.kind == SET ) {
            const CampaignPlace p = campaignPlace( t.first + std::max( t.chosen, 0 ) );
            static Campaign c H3_COLD;
            if ( t.chosen < 0 || x < p.x || y < p.y || x >= p.x + PLATE_W || y >= p.y + PLATE_H || !c.load( a, t.first + t.chosen ) )
                return false;
            tipText( to, c.name, c.at( c.about ) );
            c.drop();
            return true;
        }
        if ( t.kind != STAGE )
            return false;
        if ( const int gift = giftAt( x, y ); gift >= 0 ) {
            static BoonLook look H3_COLD;
            boonLook( a, *t.c, t.chosen, gift, look );
            tipText( to, "", look.text );
            return look.text[0];
        }
        if ( x >= LEVEL_X && x < LEVEL_X + 30 && y >= LEVEL_Y && y < LEVEL_Y + 46 )
            return tipHelp( to, a, 24 + t.level );
        const int at = regionAt( x, y );
        if ( at < 0 || !t.c->stage[at].region )
            return false;
        tipText( to, "", t.c->at( t.c->stage[at].region ) );
        return true;
    }

    JourneyDo journeyNext()
    {
        const JourneyDo n = t.next;
        t.next = JOURNEY_STAY;
        return n;
    }
    void journeyBack()
    {
        if ( t.kind == FILM )
            t.next = JOURNEY_GOES;
        else if ( t.button[BACK] )
            t.next = JOURNEY_BACK;
    }
    void journeyDone()
    {
        if ( t.kind == FILM || t.chosen >= 0 )
            t.next = JOURNEY_GOES;
    }
    int journeyChosen()
    {
        return t.kind == SET && t.chosen >= 0 ? t.first + t.chosen : t.chosen;
    }
    int journeyTaken()
    {
        return t.gift;
    }
    int journeyLevel()
    {
        return t.level;
    }

    const char * journeyMusic( const int row )
    {
        static const char * const names[49] = {
            "CampainMusic01", "CampainMusic02", "CampainMusic03", "CampainMusic04", "CampainMusic05", "CampainMusic06", "CampainMusic07", "CampainMusic08", "CampainMusic09",
            "AiTheme0", "AiTheme1", "AiTheme2", "Combat01", "Combat02", "Combat03", "Combat04", "CstleTown", "TowerTown", "Rampart", "InfernoTown", "NecroTown", "Dungeon",
            "Stronghold", "FortressTown", "ElemTown", "Dirt", "Sand", "Grass", "Snow", "Swamp", "Rough", "Underground", "Lava", "Water", "GoodTheme", "NeutralTheme", "EvilTheme",
            "SecretTheme", "LoopLepr", "MainMenu", "Win Scenario", "CampainMusic10", "BladeABCampaign", "BladeDBCampaign", "BladeDSCampaign", "BladeFLCampaign", "BladeFWCampaign",
            "BladePFCampaign", "CampainMusic11" };
        return row >= 0 && row < 49 ? names[row] : "";
    }
}
