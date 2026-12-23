/* pico-heroes3 - see ask.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "ask.h"

#include <algorithm>

namespace h3
{
    namespace
    {
        constexpr int SIDE = 32, CORNER = 64, BUTTON_W = 64, BUTTON_H = 30, GAP = 40;
        const char * const PICTURES[ASK_SETS] = { "resour82.def", "pskill.def", "twcrport.def" };
        enum Button
        {
            TICK,
            REFUSE,
            NO_BUTTON
        };

        struct State
        {
            bool open, done, inside;
            int mark, choice, armed, answer;
            int x, y, w, h, textY, textH, pickY, pickH, buttonY;
            uint32_t cache;
            Ask q;
            Image back;
            Sprite *frame, *button[2], *set[ASK_SETS];
        };
        State t H3_COLD;

        int picks()
        {
            return t.q.options - t.q.refusal;
        }
        const Sprite & picture( const int i )
        {
            return *t.set[t.q.picture[i].set];
        }
        int pickX( const int i ) /* its middle */
        {
            int w = -GAP, x = 0;
            for ( int k = 0; k < picks(); ++k ) {
                if ( k == i )
                    x = w + GAP + picture( k ).fullW / 2;
                w += GAP + picture( k ).fullW;
            }
            return t.x + ( t.w - w ) / 2 + x;
        }
        int buttonX( const int i )
        {
            return t.x + ( t.q.refusal ? ( i == TICK ? t.w / 2 - BUTTON_W - 16 : t.w / 2 + 16 ) : ( t.w - BUTTON_W ) / 2 );
        }
        bool ready( const int i )
        {
            return i == REFUSE ? t.q.refusal : !picks() || t.choice >= 0;
        }
        int buttonAt( const int x, const int y )
        {
            for ( int i = 0; i < NO_BUTTON; ++i )
                if ( ready( i ) && x >= buttonX( i ) && x < buttonX( i ) + BUTTON_W && y >= t.buttonY && y < t.buttonY + BUTTON_H )
                    return i;
            return NO_BUTTON;
        }

        void drawFrame( const Band & b )
        {
            const Band in = b.cut( t.x, t.y, t.w, t.h );
            if ( !in.w )
                return;
            for ( int y = t.y; y < t.y + t.h; y += t.back.h )
                for ( int x = t.x; x < t.x + t.w; x += t.back.w )
                    t.back.draw( in, x, y );
            const int right = t.x + t.w - CORNER, low = t.y + t.h - CORNER;
            const Band across = b.cut( t.x + CORNER, t.y, t.w - 2 * CORNER, t.h ), down = b.cut( t.x, t.y + CORNER, t.w, t.h - 2 * CORNER );
            for ( int x = t.x + CORNER; across.w && x < right; x += CORNER ) {
                draw( across, *t.frame, 6, x, t.y );
                draw( across, *t.frame, 7, x, low );
            }
            for ( int y = t.y + CORNER; down.w && y < low; y += CORNER ) {
                draw( down, *t.frame, 4, t.x, y );
                draw( down, *t.frame, 5, right, y );
            }
            for ( int i = 0; i < 4; ++i )
                draw( b, *t.frame, i, i & 1 ? right : t.x, i & 2 ? low : t.y );
        }

        void drawAsk( const Band & b )
        {
            sceneUnder( b );
            textCover( t.x, t.y, t.w, t.h );
            drawFrame( b );
            textMiddle( b, t.x + t.w / 2, t.y + SIDE, t.q.title, inkYellow, MEDIUM );
            textBox( b, t.x + SIDE, t.textY, t.w - 2 * SIDE, t.textH, t.q.text, PAL_WHITE, MEDIUM );
            for ( int i = 0; i < picks(); ++i ) {
                Sprite & s = *t.set[t.q.picture[i].set];
                const int x = pickX( i ) - s.fullW / 2, y = t.pickY + t.pickH - s.fullH;
                draw( b, s, t.q.picture[i].frame, x, y );
                if ( i == t.choice && picks() > 1 ) {
                    frameDraw( b, x - 2, y - 2, s.fullW + 4, s.fullH + 4, inkYellow );
                    frameDraw( b, x - 3, y - 3, s.fullW + 6, s.fullH + 6, inkYellow );
                }
                textMiddle( b, x + s.fullW / 2, y + s.fullH + 8, t.q.option[i], PAL_WHITE );
                if ( i )
                    textMiddle( b, ( pickX( i - 1 ) + picture( i - 1 ).fullW / 2 + x ) / 2, t.pickY + t.pickH / 2 - 8, "or", PAL_WHITE, MEDIUM );
            }
            for ( int i = 0; i < NO_BUTTON; ++i )
                if ( i == TICK || t.q.refusal )
                    draw( b, *t.button[i], !ready( i ) ? 2 : t.armed == i && t.inside, buttonX( i ), t.buttonY );
        }

        void place()
        {
            int most = 0, wide = -GAP;
            for ( int i = 0; i < picks(); ++i ) {
                most = std::max<int>( most, picture( i ).fullH );
                wide += GAP + picture( i ).fullW;
            }
            t.w = std::max( 384, wide + 2 * SIDE + 40 );
            int lines = 0;
            for ( ;; t.w += 64 ) { /* a long text: a wider window */
                lines = textLines( Band{}, 0, 0, t.w - 2 * SIDE, 0, t.q.text, 0, MEDIUM, 0 );
                if ( lines <= 9 || t.w >= 600 )
                    break;
            }
            int y = SIDE + textHeight( MEDIUM ) + 12;
            t.textY = y;
            t.textH = lines * ( textHeight( MEDIUM ) + 1 );
            y += t.textH + 16;
            t.pickY = y;
            t.pickH = most;
            y += most ? most + 36 : 0;
            t.buttonY = y;
            t.h = std::max( 2 * CORNER, y + BUTTON_H + 28 );
            t.x = ( GAME_W - t.w ) / 2;
            t.y = std::max( 0, ( GAME_H - t.h ) / 2 );
            for ( int * const i : { &t.textY, &t.pickY, &t.buttonY } )
                *i += t.y;
        }

        void choose( const int i )
        {
            if ( i < 0 || i >= picks() || i == t.choice )
                return;
            t.choice = i;
            touch( t.x, t.pickY - 4, t.w, t.y + t.h - t.pickY + 4 );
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
        t.cache = cacheSize();
        cacheSize( 0 ); /* its memory is lent to the loading */
        t.mark = spritesMark();
        t.open = true;
        t.choice = -1;
        t.armed = NO_BUTTON;
        lastError = nullptr;
        bool ok = t.back.load( a.pictures, "diboxbck.pcx" ) && ( t.frame = spriteLoad( a.sprites, "dialgbox.def" ) ) && ( t.button[TICK] = spriteLoad( a.sprites, "iokay.def" ) )
                  && ( t.button[REFUSE] = spriteLoad( a.sprites, "icancel.def" ) );
        for ( int i = 0; ok && i < picks(); ++i ) {
            Sprite *& s = t.set[q.picture[i].set];
            if ( !s )
                s = spriteLoad( a.sprites, PICTURES[q.picture[i].set] );
            ok = s && q.picture[i].frame < s->frames;
        }
        ok = ok && swapSync();
        if ( !ok ) {
            const char * const why = lastError;
            askClose();
            lastError = why ? why : "a picture of the window is missing";
            return false;
        }
        t.back.remap();
        if ( picks() == 1 )
            t.choice = 0;
        place();
        cacheGive( t.cache );
        sceneCover( drawAsk );
        return true;
    }

    void askClose()
    {
        if ( !t.open )
            return;
        sceneCover( nullptr );
        t.back.drop();
        const uint32_t bytes = t.cache;
        cacheSize( 0 );
        spritesRelease( t.mark );
        t = {};
        cacheGive( bytes );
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
