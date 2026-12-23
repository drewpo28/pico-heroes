/* pico-heroes3 - see ask.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "ask.h"

#include <algorithm>

#include "box.h"

namespace h3
{
    namespace
    {
        constexpr int SIDE = 32, BUTTON_W = 64, BUTTON_H = 30, GAP = 40;
        const char * const PICTURES[ASK_SETS] = { "resour82.def", "pskill.def", "twcrport.def", "artifact.def", "imrl82.def", "ilck82.def", "secsk82.def", "spellscr.def" };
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
        int pickX( const int i ) /* its middle */
        {
            int w = -GAP, x = 0;
            for ( int k = 0; k < picks(); ++k ) {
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

        void drawAsk( const Band & b )
        {
            t.box.draw( b );
            textMiddle( b, t.box.x + t.box.w / 2, t.box.y + SIDE, t.q.title, inkYellow, MEDIUM );
            textBox( b, t.box.x + SIDE, t.textY, t.box.w - 2 * SIDE, t.textH, t.q.text, PAL_WHITE, MEDIUM );
            for ( int i = 0; i < picks(); ++i ) {
                Sprite & s = *t.set[t.q.picture[i].set];
                const int x = pickX( i ) - s.fullW / 2, y = t.pickY + t.pickH - s.fullH;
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
            int most = 0, wide = -GAP;
            for ( int i = 0; i < picks(); ++i ) {
                most = std::max<int>( most, picture( i ).fullH );
                wide += GAP + cellW( i );
            }
            w = std::max( 384, wide + 2 * SIDE + 40 );
            int lines = 0;
            for ( ;; w += 64 ) { /* a long text: a wider window */
                lines = textLines( Band{}, 0, 0, w - 2 * SIDE, 0, t.q.text, 0, MEDIUM, 0 );
                if ( lines <= 9 || w >= 600 )
                    break;
            }
            t.textY = SIDE + textHeight( MEDIUM ) + 12;
            t.textH = lines * ( textHeight( MEDIUM ) + 1 );
            t.pickY = t.textY + t.textH + 16;
            t.pickH = most;
            t.buttonY = t.pickY + ( most ? most + 36 : 0 );
            h = t.buttonY + BUTTON_H + 28;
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

    bool askOpen( const Archives & a, const Ask & q )
    {
        t = {};
        t.q = q;
        t.choice = -1;
        t.armed = NO_BUTTON;
        bool ok = t.box.begin( a ) && ( t.button[TICK] = spriteLoad( a.sprites, "iokay.def" ) ) && ( t.button[REFUSE] = spriteLoad( a.sprites, "icancel.def" ) );
        for ( int i = 0; ok && i < picks(); ++i ) {
            Sprite *& s = t.set[q.picture[i].set];
            if ( !s )
                s = spriteLoad( a.sprites, PICTURES[q.picture[i].set] );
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

    void askMouse( const int x, const int y, const bool click, const bool held )
    {
        const int under = buttonAt( x, y );
        const auto look = [] { touch( buttonX( t.armed ), t.buttonY, BUTTON_W, BUTTON_H ); };
        if ( click ) {
            for ( int i = 0; i < picks(); ++i )
                if ( std::abs( x - pickX( i ) ) <= picture( i ).fullW / 2 && y >= t.pickY && y < t.pickY + t.pickH + 24 )
                    choose( i );
            t.armed = under;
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
        if ( k == 27 ? t.q.refusal || !picks() : k == '\r' && ready( TICK ) )
            press( k == 27 && t.q.refusal ? REFUSE : TICK );
        else if ( k == 'l' || k == 'r' )
            choose( t.choice < 0 ? ( k == 'l' ? 0 : picks() - 1 ) : t.choice + ( k == 'l' ? -1 : 1 ) );
    }

    bool askDone( int & option )
    {
        option = t.answer;
        return t.done;
    }
}
