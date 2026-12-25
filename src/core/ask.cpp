/* pico-heroes3 - see ask.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "ask.h"

#include <algorithm>
#include <cstdio>

#include "box.h"
#include "cues.h"

namespace h3
{
    namespace
    {
        constexpr int A_ROW = 4, ROW_GAP = 28, BAR = 16, SIDE = 32, BUTTON_W = 64, BUTTON_H = 30, GAP = 40;
        const char * const PICTURES[ASK_HALL] = { "resour82.def", "pskill.def", "twcrport.def", "artifact.def", "imrl82.def", "ilck82.def", "secsk82.def", "spellscr.def" };
        const char * nameOf( const int set, char * to )
        {
            if ( set < ASK_HALL )
                return PICTURES[set];
            snprintf( to, 16, "%s.def", TOWNS[set - ASK_HALL].icons );
            return to;
        }
        enum Button
        {
            TICK,
            REFUSE,
            NO_BUTTON
        };

        struct State
        {
            Box box;
            bool done, inside;
            int choice, armed, answer;
            int textY, textH, pickY, pickH, buttonY;
            int first, most; /* a long text: the line it is seen from, the last this can be */
            int bar;         /* its slider's thing the button went down on: 1 up, 2 down, 3 the thumb */
            Sprite * slide[3];
            Ask q;
            Sprite *button[2], *set[ASK_SETS];
        };
        State t H3_COLD;

        int picks()
        {
            return t.q.plain ? 0 : t.q.options - t.q.refusal;
        }
        const Sprite & picture( const int i )
        {
            return *t.set[t.q.picture[i].set];
        }
        int cellW( const int i ) /* with what is written under it */
        {
            return std::max<int>( picture( i ).fullW, textWidth( t.q.option[i] ) );
        }
        int inRow() /* so many beside each other */
        {
            return picks() > A_ROW + 1 ? A_ROW : std::max( picks(), 1 );
        }
        int pickY( const int i ) /* the row's */
        {
            return t.pickY + i / inRow() * ( t.pickH + ROW_GAP );
        }
        int pickX( const int i ) /* its middle */
        {
            int w = -GAP, x = 0;
            for ( int k = i / inRow() * inRow(), end = std::min( k + inRow(), picks() ); k < end; ++k ) {
                if ( k == i )
                    x = w + GAP + cellW( k ) / 2;
                w += GAP + cellW( k );
            }
            return t.box.x + ( t.box.w - w ) / 2 + x;
        }
        int buttonX( const int i )
        {
            return t.box.x + ( t.q.refusal ? ( i == TICK ? t.box.w / 2 - BUTTON_W - 16 : t.box.w / 2 + 16 ) : ( t.box.w - BUTTON_W ) / 2 );
        }
        bool ready( const int i )
        {
            return i == REFUSE ? t.q.refusal : !picks() || t.q.all || t.choice >= 0;
        }
        int buttonAt( const int x, const int y )
        {
            for ( int i = 0; i < NO_BUTTON; ++i )
                if ( ready( i ) && x >= buttonX( i ) && x < buttonX( i ) + BUTTON_W && y >= t.buttonY && y < t.buttonY + BUTTON_H )
                    return i;
            return NO_BUTTON;
        }

        int barX()
        {
            return t.box.x + t.box.w - SIDE - BAR;
        }
        void scroll( const int to )
        {
            const int at = std::max( 0, std::min( to, t.most ) );
            if ( at == t.first )
                return;
            t.first = at;
            touch( t.box.x + SIDE, t.textY, t.box.w - 2 * SIDE, t.textH );
        }

        void drawAsk( const Band & b )
        {
            t.box.draw( b );
            if ( t.q.title[0] )
                textMiddle( b, t.box.x + t.box.w / 2, t.box.y + SIDE, t.q.title, inkYellow, MEDIUM );
            if ( t.most ) {
                textLines( b, t.box.x + SIDE, t.textY, t.box.w - 2 * SIDE - BAR - 8, t.textH, t.q.text, PAL_WHITE, MEDIUM, t.first );
                draw( b, *t.slide[0], t.bar == 1, barX(), t.textY );
                draw( b, *t.slide[1], t.bar == 2, barX(), t.textY + t.textH - BAR );
                draw( b, *t.slide[2], t.bar == 3, barX(), t.textY + BAR + ( t.textH - 3 * BAR ) * t.first / t.most );
            }
            else
                textBox( b, t.box.x + SIDE, t.textY, t.box.w - 2 * SIDE, t.textH, t.q.text, PAL_WHITE, MEDIUM );
            for ( int i = 0; i < picks(); ++i ) {
                Sprite & s = *t.set[t.q.picture[i].set];
                const int x = pickX( i ) - s.fullW / 2, y = pickY( i ) + t.pickH - s.fullH;
                draw( b, s, t.q.picture[i].frame, x, y );
                if ( i == t.choice && picks() > 1 ) {
                    frameDraw( b, x - 2, y - 2, s.fullW + 4, s.fullH + 4, inkYellow );
                    frameDraw( b, x - 3, y - 3, s.fullW + 6, s.fullH + 6, inkYellow );
                }
                textMiddle( b, x + s.fullW / 2, y + s.fullH + 8, t.q.option[i], PAL_WHITE );
                if ( i && !t.q.all )
                    textMiddle( b, ( pickX( i - 1 ) + picture( i - 1 ).fullW / 2 + x ) / 2, t.pickY + t.pickH / 2 - 8, "or", PAL_WHITE, MEDIUM );
            }
            for ( int i = 0; i < NO_BUTTON; ++i )
                if ( i == TICK || t.q.refusal )
                    draw( b, *t.button[i], !ready( i ) ? 2 : t.armed == i && t.inside, buttonX( i ), t.buttonY );
        }

        void size( int & w, int & h ) /* and the places, from the window's top */
        {
            int most = 0, wide = 0, row = 0;
            for ( int i = 0; i < picks(); ++i ) {
                most = std::max<int>( most, picture( i ).fullH );
                row = i % inRow() ? row + GAP + cellW( i ) : cellW( i );
                wide = std::max( wide, row );
            }
            const int rows = picks() ? ( picks() - 1 ) / inRow() + 1 : 0;
            w = std::max( 384, wide + 2 * SIDE + 40 );
            int lines = 0;
            for ( ;; w += 64 ) { /* a long text: a wider window */
                lines = textLines( Band{}, 0, 0, w - 2 * SIDE, 0, t.q.text, 0, MEDIUM, 0 );
                if ( lines <= 9 || w >= 600 )
                    break;
            }
            w = std::min( w, 760 );
            const int line = textHeight( MEDIUM ), under = 16 + ( rows ? rows * ( most + ROW_GAP ) + 8 : 0 ) + BUTTON_H + 28;
            t.textY = SIDE + ( t.q.title[0] ? line + 12 : 0 );
            t.textH = lines * ( line + 1 );
            if ( t.textY + t.textH + under > GAME_H - 8 ) { /* it does not go into the screen */
                lines = textLines( Band{}, 0, 0, w - 2 * SIDE - BAR - 8, 0, t.q.text, 0, MEDIUM, 0 );
                const int seen = ( GAME_H - 8 - t.textY - under ) / line;
                t.textH = seen * line;
                t.most = std::max( 0, lines - seen );
            }
            t.pickY = t.textY + t.textH + 16;
            t.pickH = most;
            t.buttonY = t.pickY + ( rows ? rows * ( most + ROW_GAP ) + 8 : 0 );
            h = t.buttonY + BUTTON_H + 28;
        }

        int pickAt( const int x, const int y )
        {
            for ( int i = 0; i < picks(); ++i )
                if ( std::abs( x - pickX( i ) ) <= picture( i ).fullW / 2 && y >= pickY( i ) && y < pickY( i ) + t.pickH + 24 )
                    return i;
            return -1;
        }
        void choose( const int i )
        {
            if ( i < 0 || i >= picks() || i == t.choice || t.q.all )
                return;
            t.choice = i;
            touch( t.box.x, t.pickY - 4, t.box.w, t.box.y + t.box.h - t.pickY + 4 );
        }
        void press( const int i )
        {
            t.done = true;
            t.answer = i == REFUSE ? t.q.options - 1 : std::max( t.choice, 0 );
        }
    }

    void askShow( Ask & to, const AskSet set, const int frame, const char * const under )
    {
        if ( to.options >= 8 )
            return;
        to.all = true;
        to.picture[to.options] = { static_cast<uint8_t>( set ), static_cast<uint8_t>( frame ) };
        snprintf( to.option[to.options++], sizeof to.option[0], "%.27s", under );
    }
    void askOr( Ask & to )
    {
        to.plain = !to.options;
        to.options = to.plain ? 2 : to.options + 1;
        to.refusal = true;
    }

    bool askOpen( const Archives & a, const Ask & q )
    {
        t = {};
        t.q = q;
        t.choice = -1;
        t.armed = NO_BUTTON;
        bool ok = t.box.begin( a ) && ( t.button[TICK] = spriteLoad( a.sprites, "iokay.def" ) ) && ( t.button[REFUSE] = spriteLoad( a.sprites, "icancel.def" ) )
                  && ( t.slide[0] = spriteLoad( a.sprites, "scnrbup.def" ) ) && ( t.slide[1] = spriteLoad( a.sprites, "scnrbdn.def" ) )
                  && ( t.slide[2] = spriteLoad( a.sprites, "scnrbsl.def" ) );
        char name[16];
        for ( int i = 0; ok && i < picks(); ++i ) {
            Sprite *& s = t.set[q.picture[i].set];
            if ( !s )
                s = spriteLoad( a.sprites, nameOf( q.picture[i].set, name ) );
            ok = s && q.picture[i].frame < s->frames;
        }
        int w = 0, h = 0;
        if ( ok )
            size( w, h );
        if ( !t.box.show( ok, w, h, drawAsk ) )
            return false;
        for ( int * const i : { &t.textY, &t.pickY, &t.buttonY } )
            *i += t.box.y;
        if ( picks() == 1 )
            t.choice = 0;
        return true;
    }

    void askClose()
    {
        t.box.close();
    }

    void askMouse( const int x, const int y, const bool click, const bool held, const int wheel )
    {
        if ( t.most ) {
            const bool on = x >= barX() && x < barX() + BAR && y >= t.textY && y < t.textY + t.textH;
            const int was = t.bar;
            if ( click && on ) {
                t.bar = y < t.textY + BAR ? 1 : y >= t.textY + t.textH - BAR ? 2 : 3;
                if ( t.bar < 3 )
                    scroll( t.first + ( t.bar == 1 ? -1 : 1 ) );
            }
            if ( t.bar == 3 )
                scroll( ( ( y - t.textY - BAR - BAR / 2 ) * t.most * 2 + t.textH - 3 * BAR ) / ( 2 * ( t.textH - 3 * BAR ) ) );
            if ( !held && !click )
                t.bar = 0;
            if ( t.bar != was )
                touch( barX(), t.textY, BAR, t.textH );
            if ( wheel )
                scroll( t.first - wheel );
        }
        const int under = buttonAt( x, y );
        const auto look = [] { touch( buttonX( t.armed ), t.buttonY, BUTTON_W, BUTTON_H ); };
        if ( click ) {
            choose( pickAt( x, y ) );
            if ( t.armed != NO_BUTTON )
                look();
            t.armed = under;
            if ( under != NO_BUTTON )
                buttonSound();
            t.inside = under != NO_BUTTON;
            if ( t.inside )
                look();
        }
        else if ( t.armed != NO_BUTTON ) {
            const bool on = under == t.armed;
            if ( on != t.inside || !held )
                look();
            t.inside = on;
            if ( !held ) {
                if ( on )
                    press( t.armed );
                t.armed = NO_BUTTON;
            }
        }
    }

    void askKey( const char k )
    {
        if ( k == 27 ? t.q.refusal || !picks() || t.q.all : k == '\r' && ready( TICK ) )
            press( k == 27 && t.q.refusal ? REFUSE : TICK );
        else if ( k == 'u' || k == 'd' )
            scroll( t.first + ( k == 'u' ? -1 : 1 ) );
        else if ( k == 'l' || k == 'r' )
            choose( t.choice < 0 ? ( k == 'l' ? 0 : picks() - 1 ) : t.choice + ( k == 'l' ? -1 : 1 ) );
    }

    bool askDone( int & option )
    {
        option = t.answer;
        return t.done;
    }

    bool askTip( const int x, const int y, Tip & to, const Archives & a )
    {
        const int i = pickAt( x, y );
        if ( i < 0 )
            return false;
        const int frame = t.q.picture[i].frame;
        switch ( t.q.picture[i].set ) {
        case ASK_ART:
            tipArt( to, static_cast<uint16_t>( frame ) );
            return true;
        case ASK_ABLE:
            if ( frame < 3 )
                return false;
            tipAble( to, frame / 3 - 1, frame % 3 + 1 );
            return true;
        case ASK_SPELL:
            tipSpell( to, a, frame );
            return true;
        case ASK_ARMY:
            if ( frame < 2 || frame - 2 >= FIGHTING )
                return false;
            tipBeast( to, frame - 2, 0, nullptr, nullptr );
            return true;
        case ASK_RESOURCE:
            worldResource( frame, to.title, sizeof to.title );
            return true;
        default:
            return false;
        }
    }
}
