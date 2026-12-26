/* pico-heroes - see options.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "options.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "box.h"
#include "cues.h"
#include "prefs.h"
#include "world.h"

namespace h3
{
    namespace
    {
        constexpr int W = 481, H = 487;
        const char * const DEFS[OPTION_BOARD] = { "soload.def", "sosave.def", "sorstrt.def", "somain.def", "soquit.def", "soretrn.def" };

        /* the rows of the left side, the check boxes */
        enum Row
        {
            HERO_SPEED,
            ENEMY_SPEED,
            SCROLL_SPEED,
            OUTPUT, /* the original has the films' quality here */
            MUSIC,
            EFFECTS,
            REMINDER,
            OUTLINES,
            QUICK,
            CORNER,
            ROWS
        };
        struct Line
        {
            int16_t x, y, w, h, step, count; /* its first field, from the window's corner */
            int * value;
            uint16_t text, help; /* rows of genrltxt.txt and help.txt: of the first field's */
        };
        const Line LINE[ROWS] = { { 28, 77, 46, 32, 48, 4, &prefs.hero, 570, 349 },    { 28, 144, 46, 32, 48, 4, &prefs.enemy, 571, 353 }, { 28, 210, 62, 32, 64, 3, &prefs.scroll, 572, 357 },
                                  { 28, 276, 94, 32, 96, 2, &prefs.hdmi, 0, 0 },         { 29, 359, 18, 36, 19, 10, &prefs.music, 395, 326 }, { 29, 425, 18, 36, 19, 10, &prefs.sounds, 396, 336 },
                                  { 246, 55, 32, 24, 0, 1, &prefs.reminder, 574, 361 }, { 246, 87, 32, 24, 0, 1, &prefs.outlines, 577, 366 },
                                  { 246, 119, 32, 24, 0, 1, &prefs.quick, 575, 362 },   { 246, 151, 32, 24, 0, 1, &prefs.corner, 0, 0 } };
        constexpr int PICTURES = 11; /* of the first three rows */

        struct State
        {
            Box box;
            Image back;
            Sprite *button[OPTION_BOARD], *speed[PICTURES], *level, *check;
            int lit, armed, done;
            int slides; /* the slider that is held, -1 */
            bool inside;
            char under[64], title[40], text[ROWS][40];
        };
        State t H3_COLD;

        struct Place
        {
            int x, y, w, h;
            bool has( const int u, const int v ) const
            {
                return u >= x && v >= y && u < x + w && v < y + h;
            }
        };
        Place place( const int i )
        {
            if ( i == OPTION_BOARD )
                return { t.box.x + 247, t.box.y + 193, 209, 28 };
            return { t.box.x + 246 + i % 2 * 111, t.box.y + ( i < 2 ? 298 : i < 4 ? 357 : 415 ), 100, 48 };
        }
        Place field( const int row, const int i )
        {
            const Line & l = LINE[row];
            return { t.box.x + l.x + i * l.step, t.box.y + l.y, l.w, l.h };
        }
        void touchRow( const int row )
        {
            const Line & l = LINE[row];
            touch( t.box.x + l.x, t.box.y + l.y, l.step * ( l.count - 1 ) + l.w, l.h );
        }
        void touchOne( const int i )
        {
            const Place p = place( i );
            touch( p.x - 3, p.y - 3, p.w + 6, p.h + 6 );
        }
        void light( const int i )
        {
            touchOne( t.lit );
            t.lit = i;
            touchOne( t.lit );
        }

        void drawOptions( const Band & b )
        {
            sceneUnder( b );
            textCover( t.box.x, t.box.y, W, H );
            t.back.draw( b, t.box.x, t.box.y );
            textMiddle( b, t.box.x + 242, t.box.y + 22, t.title, inkYellow, BIG );
            for ( int r = 0; r < ROWS; ++r ) {
                const int value = *LINE[r].value;
                if ( r < REMINDER )
                    textMiddle( b, t.box.x + 122, field( r, 0 ).y - 19, t.text[r], PAL_WHITE );
                else {
                    const Place p = field( r, 0 );
                    draw( b, *t.check, value != 0, p.x, p.y );
                    textDraw( b, p.x + 42, p.y + 6, t.text[r], PAL_WHITE );
                }
                for ( int i = 0; i < LINE[r].count && r < REMINDER; ++i ) {
                    const Place p = field( r, i );
                    if ( r < OUTPUT )
                        draw( b, *t.speed[4 * r + i], i == value ? 2 : 0, p.x, p.y );
                    else if ( r == OUTPUT ) {
                        const bool on = i == ( value && prefs.hdmiThere );
                        if ( on ) {
                            frameDraw( b, p.x, p.y, p.w, p.h, inkYellow );
                            frameDraw( b, p.x + 1, p.y + 1, p.w - 2, p.h - 2, inkGold );
                        }
                        if ( !i || prefs.hdmiThere )
                            textMiddle( b, p.x + p.w / 2, p.y + 9, i ? "HDMI" : "Board", on ? inkYellow : PAL_WHITE, MEDIUM );
                    }
                    else if ( i == value )
                        draw( b, *t.level, i, p.x, p.y );
                }
            }
            for ( int i = 0; i < OPTIONS; ++i ) {
                const Place p = place( i );
                const bool down = t.armed == i && t.inside;
                if ( i < OPTION_BOARD )
                    draw( b, *t.button[i], !down, p.x, p.y );
                else {
                    frameDraw( b, p.x, p.y, p.w, p.h, inkGold );
                    textMiddle( b, p.x + p.w / 2, p.y + 8 + down, "Settings of the board", PAL_WHITE );
                }
                if ( i == t.lit )
                    frameDraw( b, p.x - 2, p.y - 2, p.w + 4, p.h + 4, inkYellow );
            }
            textMiddle( b, t.box.x + 351, t.box.y + 238, t.under, PAL_WHITE );
        }

        int at( const int x, const int y )
        {
            for ( int i = 0; i < OPTIONS; ++i )
                if ( place( i ).has( x, y ) )
                    return i;
            return -1;
        }
        /* the row and the field in it; false: none is there */
        bool fieldAt( const int x, const int y, int & row, int & i )
        {
            for ( row = 0; row < ROWS; ++row )
                for ( i = 0; i < LINE[row].count; ++i )
                    if ( field( row, i ).has( x, y ) )
                        return row != OUTPUT || !i || prefs.hdmiThere;
            return false;
        }
        void set( const int row, const int value )
        {
            if ( *LINE[row].value == value )
                return;
            *LINE[row].value = value;
            touchRow( row );
            if ( row == MUSIC || row == EFFECTS )
                soundLevel( prefs.sounds, prefs.music );
        }
    }

    bool optionsOpen( const Archives & a, const char * const under )
    {
        t = {};
        t.lit = OPTION_BACK;
        t.armed = t.done = t.slides = -1;
        snprintf( t.under, sizeof t.under, "%s", under );
        static const int title = 569;
        worldLine( a.pictures, &title, 1, t.title, sizeof t.title );
        for ( int r = 0; r < ROWS; ++r ) {
            const int row = LINE[r].text;
            if ( row )
                worldLine( a.pictures, &row, 1, t.text[r], sizeof t.text[r] );
            else
                strcpy( t.text[r], r == OUTPUT ? "Sound Output" : "Messages in the corner" );
        }
        bool ok = t.box.begin( a ) && t.back.load( a.pictures, "sysopbck.pcx" );
        for ( int i = 0; i < OPTION_BOARD; ++i )
            ok = ok && ( t.button[i] = spriteLoad( a.sprites, DEFS[i] ) ) && t.button[i]->frames > 1;
        for ( int i = 0; i < PICTURES; ++i ) {
            char name[16];
            snprintf( name, sizeof name, i < 9 ? "sysopb%d.def" : "sysob%d.def", i + 1 );
            ok = ok && ( t.speed[i] = spriteLoad( a.sprites, name ) ) && t.speed[i]->frames > 2;
        }
        ok = ok && ( t.level = spriteLoad( a.sprites, "syslb.def" ) ) && t.level->frames > SOUND_LEVELS && ( t.check = spriteLoad( a.sprites, "sysopchk.def" ) ) && t.check->frames > 1;
        ok = t.box.show( ok, W, H, drawOptions );
        if ( !ok ) {
            t.back.drop();
            return false;
        }
        t.back.remap();
        /* two of the check boxes are for what is not here: the leather beside them goes over them */
        for ( int y = 181; y < 243 && y < t.back.h; ++y )
            memcpy( t.back.px + y * t.back.w + 244, t.back.px + y * t.back.w + 288, 38 );
        return true;
    }

    void optionsClose()
    {
        t.back.drop();
        t.box.close();
    }

    void optionsMouse( const int x, const int y, const bool click, const bool held )
    {
        int under = at( x, y ), row, i;
        if ( click && fieldAt( x, y, row, i ) ) {
            if ( row == MUSIC || row == EFFECTS )
                t.slides = row;
            else
                buttonSound();
            set( row, row >= REMINDER ? !*LINE[row].value : i );
            return;
        }
        if ( t.slides >= 0 ) { /* it follows the mouse */
            const Line & l = LINE[t.slides];
            set( t.slides, std::clamp( ( x - t.box.x - l.x ) / l.step, 0, l.count - 1 ) );
            if ( !held ) {
                if ( t.slides == EFFECTS )
                    buttonSound(); /* so loud it is */
                t.slides = -1;
            }
            return;
        }
        if ( click && under >= 0 ) {
            light( under );
            t.armed = under;
            buttonSound();
            t.inside = true;
        }
        else if ( t.armed >= 0 ) {
            const bool on = under == t.armed;
            if ( on != t.inside || !held )
                touchOne( t.armed );
            t.inside = on;
            if ( !held ) {
                if ( on )
                    t.done = t.armed;
                t.armed = -1;
            }
        }
    }

    void optionsKey( const int byX, const int byY, const bool enter )
    {
        if ( enter )
            t.done = t.lit;
        else if ( t.lit == OPTION_BOARD )
            light( byY < 0 ? static_cast<int>( OPTION_QUIT ) : byY > 0 ? static_cast<int>( OPTION_LOAD ) : t.lit );
        else if ( byX )
            light( t.lit ^ 1 );
        else if ( byY )
            light( byY > 0 && t.lit >= OPTION_QUIT ? static_cast<int>( OPTION_BOARD ) : byY < 0 && t.lit < 2 ? static_cast<int>( OPTION_BOARD ) : t.lit + 2 * byY );
    }

    int optionsDone()
    {
        const int d = t.done;
        t.done = -1;
        return d;
    }

    bool optionsTip( const int x, const int y, Tip & to, const Archives & a )
    {
        static const uint16_t lines[OPTION_BOARD] = { 321, 322, 323, 320, 324, 325 };
        int row, field;
        if ( fieldAt( x, y, row, field ) && LINE[row].help )
            return tipHelp( to, a, LINE[row].help + field );
        const int i = at( x, y );
        return i >= 0 && i < OPTION_BOARD && tipHelp( to, a, lines[i] );
    }

    /* ---- the other menu ---- */
    namespace
    {
        constexpr int MW = 289, MH = 387;
        constexpr int16_t MORE_AT[MORES][2] = { { 24, 23 }, { 24, 81 }, { 24, 139 }, { 24, 198 }, { 24, 257 }, { 203, 313 } };
        const char * const MORE_DEFS[MORES] = { "advview.def", "advpuz.def", "advdig.def", "advinfo.def", "advturn.def", "iok6432.def" };
        constexpr uint16_t MORE_HELP[MORES] = { 370, 371, 373, 372, 374, 376 };
        struct
        {
            Box box;
            Image back;
            Sprite * button[MORES];
            int armed, done, under;
            bool inside, digs, replays;
        } o H3_COLD;

        bool moreWorks( const int i )
        {
            return ( i != MORE_REPLAY || o.replays ) && ( i != MORE_DIG || o.digs );
        }
        void moreTouch( const int i )
        {
            touch( o.box.x + MORE_AT[i][0], o.box.y + MORE_AT[i][1], o.button[i]->fullW, o.button[i]->fullH );
        }
        int moreAt( const int x, const int y )
        {
            for ( int i = 0; i < MORES; ++i ) {
                const int u = x - o.box.x - MORE_AT[i][0], v = y - o.box.y - MORE_AT[i][1];
                if ( u >= 0 && v >= 0 && u < o.button[i]->fullW && v < o.button[i]->fullH )
                    return i;
            }
            return -1;
        }
        void drawMore( const Band & b )
        {
            sceneUnder( b );
            textCover( o.box.x, o.box.y, MW, MH );
            o.back.draw( b, o.box.x, o.box.y );
            for ( int i = 0; i < MORES; ++i )
                draw( b, *o.button[i], !moreWorks( i ) ? 2 : o.armed == i && o.inside, o.box.x + MORE_AT[i][0], o.box.y + MORE_AT[i][1] );
            if ( o.under >= 0 && b.y < o.box.y + MH && b.y + b.h > o.box.y + 355 ) {
                char s[64];
                said( s, sizeof s, "help.txt", MORE_HELP[o.under], 0 );
                textMiddle( b, o.box.x + MW / 2, o.box.y + 364, s, PAL_WHITE );
            }
        }
    }

    bool moreOpen( const Archives & a, const bool digs, const bool replays )
    {
        o = {};
        o.armed = o.done = o.under = -1;
        o.digs = digs;
        o.replays = replays;
        bool ok = o.box.begin( a ) && o.back.load( a.pictures, "advopts.pcx" );
        for ( int i = 0; i < MORES; ++i )
            ok = ok && ( o.button[i] = spriteLoad( a.sprites, MORE_DEFS[i] ) ) && o.button[i]->frames > 2;
        ok = o.box.show( ok, MW, MH, drawMore );
        ok ? o.back.remap() : o.back.drop();
        return ok;
    }

    void moreClose()
    {
        o.back.drop();
        o.box.close();
    }

    void moreMouse( const int x, const int y, const bool click, const bool held )
    {
        const int under = moreAt( x, y );
        if ( under != o.under ) {
            o.under = under;
            touch( o.box.x, o.box.y + 355, MW, MH - 355 );
        }
        if ( click && under >= 0 && moreWorks( under ) ) {
            o.armed = under;
            o.inside = true;
            buttonSound();
            moreTouch( under );
        }
        else if ( o.armed >= 0 ) {
            const bool on = under == o.armed;
            if ( on != o.inside || !held )
                moreTouch( o.armed );
            o.inside = on;
            if ( !held ) {
                if ( on )
                    o.done = o.armed;
                o.armed = -1;
            }
        }
    }

    void moreEnd()
    {
        o.done = MORE_BACK;
    }

    int moreDone()
    {
        const int d = o.done;
        o.done = -1;
        return d;
    }

    bool moreTip( const int x, const int y, Tip & to, const Archives & a )
    {
        const int i = moreAt( x, y );
        return i >= 0 && tipHelp( to, a, MORE_HELP[i] );
    }
}
