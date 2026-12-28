/*
 * pico-heroes - see smith.h. The game's own window of 800 x 600, 4/5 as large. What a town's smith sells is what the picture of his shop has a place for.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "smith.h"
#include "sheet.h"
#include "table.h"
#include "window.h"

#include <cstdio>
#include <new>

namespace h4
{
    using namespace skill;
    namespace
    {
        const char *const WHOLE = "layers.dialog.blacksmith.layout", *const ANY = "layers.dialog.blacksmith.generic", *const SHOP = "layers.dialog.blacksmith.%s", *const LEFT = "layers.dialog.blacksmith.l_arrow", *const RIGHT = "layers.dialog.blacksmith.r_arrow",
                          *const COUNT = "layers.dialog.blacksmith.center_box", *const RINGS = "layers.icons.creature_rings", *const OK = "layers.button.ok", *const BUY = "layers.button.buy";
        const char * const SHEET[2] = { "layers.dialog.blacksmith.parchment.potion", "layers.dialog.blacksmith.parchment.item" };
        constexpr int RING_BY = 58, LINE_BY = 65;
        constexpr int to( const int v )
        {
            return v * 4 / 5;
        }
        const Ref * find( Head * const h, const char * const layer )
        {
            for ( int i = 0; h && i < h->refs; ++i )
                if ( h->ref()[i].name == hashed( layer ) )
                    return h->ref() + i;
            return nullptr;
        }
    }

    bool Smith::prepare( Pack & p )
    {
        const char * const names[] = { WHOLE, ANY, LEFT, RIGHT, COUNT, RINGS, OK, BUY, SHEET[0], SHEET[1] };
        bool ok = groups( p, names, sizeof names / sizeof *names );
        for ( const char * const s : SCHOOL ) {
            char name[56];
            snprintf( name, sizeof name, SHOP, s );
            const char * const one = name;
            ok = groups( p, &one, 1 ) && ok;
        }
        Table t( p.store(), "table.artifacts" ); /* each ware has a file */
        while ( t.row() ) {
            char name[80], file[90];
            snprintf( name, sizeof name, "layers.dialog.blacksmith.%.*s", static_cast<int>( std::min<uint32_t>( t.cell( 0 ).n, 40 ) ), t.cell( 0 ).s );
            snprintf( file, sizeof file, "%s.h4d", name );
            const char * const one = name;
            if ( t.cell( 0 ).n && p.store().find( hashed( file ) ) )
                ok = groups( p, &one, 1 ) && ok;
        }
        return ok;
    }

    const Part * Smith::part( const char * const group, const uint32_t name )
    {
        const uint32_t id = hashed( group ) * 31 + name;
        int i = 0;
        while ( i < PARTS && _r->id[i] && _r->id[i] != id )
            ++i;
        if ( i == PARTS ) {
            lastError = "too many pictures in a window";
            _ok = false;
            return nullptr;
        }
        if ( _r->id[i] )
            return &_r->part[i];
        Head * const h = _pack->group( group, 4, 5 );
        _ok = h && partRead( *_pack, _r->part[i], h, name ) && _ok;
        bigFree( h );
        _r->id[i] = id;
        h3::alive();
        return &_r->part[i];
    }
    const Part * Smith::part( const char * const group, const char * const layer )
    {
        return part( group, hashed( layer ) );
    }
    const Part * Smith::faceOf( const Stack & s, const int size )
    {
        char name[48];
        snprintf( name, sizeof name, "layers.icons.creatures.%d", size );
        if ( !( s.what & HERO ) )
            return part( name, _world->creature( s.what ).word );
        const int hero = s.what & ~HERO;
        const uint32_t face = _world->hero( hero ).face;
        for ( int i = 0; i < TOWNS && _ok; ++i ) { /* a map may give it the face of another school */
            snprintf( name, sizeof name, "layers.icons.hero.%s.%d", SCHOOL[( _world->schoolOf( hero ) + i ) % TOWNS], size );
            Head * const h = _pack->group( name, 4, 5 );
            bool has = false;
            for ( int k = 0; h && k < h->refs; ++k )
                has = has || h->ref()[k].name == face;
            bigFree( h );
            if ( has )
                return part( name, face );
        }
        return nullptr;
    }

    /* a ware at the place that is called so; x, y: the shop's corner */
    bool Smith::sells( Head * const h, const char * const key, const int relic, const int x, const int y )
    {
        char name[80];
        const auto at = [&]( const char * const before ) {
            snprintf( name, sizeof name, "%s%s", before, key );
            const Ref * const r = find( h, name );
            return r ? r->box().moved( x, y ) : Box{};
        };
        if ( _shown == WARES_ )
            return false;
        Ware & w = _r->ware[_shown];
        const Box place = at( "" );
        w = {};
        w.relic = static_cast<uint16_t>( relic );
        w.cost = _world->costOf( relic );
        w.less = at( "l_arrow_" );
        w.more = at( "r_arrow_" );
        w.number = at( "number_" );
        w.price = at( "text_" );
        w.x = place.x0;
        w.y = place.y0;
        if ( place.empty() || w.less.empty() || w.more.empty() || w.number.empty() ) {
            lastError = "a shop has no place for a ware";
            return false;
        }
        Say::Set set;
        uint32_t layer;
        if ( relic & A_PARCHMENT ) {
            const bool item = strchr( key, 'I' ) || strchr( key, 'i' ) == key;
            w.is = part( SHEET[item], "Released" );
            w.iconAt = at( "icon_" );
            _world->looks( relic, set, layer );
            snprintf( name, sizeof name, "layers.icons.spells.%s.52", SCHOOL[set - Say::SPELL] );
            w.icon = part( name, layer );
        }
        else {
            Table t( _pack->store(), "table.artifacts" );
            for ( int i = -2; t.row() && i <= relic; ++i )
                if ( i == relic )
                    snprintf( name, sizeof name, "layers.dialog.blacksmith.%.*s", static_cast<int>( std::min<uint32_t>( t.cell( 0 ).n, 40 ) ), t.cell( 0 ).s );
            w.is = part( name, "Released" );
        }
        if ( !_ok || !w.is )
            return false;
        w.at = w.is->ref.box().moved( w.x, w.y );
        ++_shown;
        return true;
    }

    bool Smith::open( Pack & p, World & w, const int where, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _where = where;
        _screen = screen;
        _canvas = canvas;
        _ok = true;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a window";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        new ( &_r->notice ) Notice;
        _ok = _font.open( p.store(), "font.prose_antique.18" ) && _small.open( p.store(), "font.prose_antique.14" ) && _tiny.open( p.store(), "font.prose_antique.12" );
        const bool town = !( where & World::SITE );
        for ( int i = 0; i < STACKS && town; ++i )
            _two = _two || w.customer( where, 1, i ).what != NONE;
        _r->back = part( WHOLE, "Background" );
        _r->border = _two ? nullptr : part( WHOLE, "Border" );
        _r->frame = part( WHOLE, "large_portrait_frame" );
        _r->arrow[0] = part( LEFT, "Released" );
        _r->arrow[1] = part( RIGHT, "Released" );
        _r->box = part( COUNT, "Box" );
        _r->buy[0] = part( BUY, "Released" );
        _r->buy[1] = part( BUY, "Disabled" );
        _r->okay = part( OK, "Released" );
        _r->inset = part( RINGS, "inset" );
        static const char * const NAME[] = { "Left", "Middle", "Right" };
        for ( int row = 0; row < 1 + _two; ++row )
            for ( int i = 0; i < 3; ++i ) {
                char is[28];
                snprintf( is, sizeof is, "%s%s", row ? "Bottom" : NAME[i], !row || i == 1 ? "" : i ? "_Right" : "_Left" );
                _r->ring[row][i] = part( RINGS, is );
                snprintf( is + strlen( is ), sizeof is - strlen( is ), "_Highlight" );
                _r->lit[row][i] = part( RINGS, is );
            }
        Box shop{};
        if ( Head * const h = _ok ? p.group( WHOLE, 4, 5 ) : nullptr ) {
            const auto at = [&]( const char * const layer ) {
                const Ref * const r = find( h, layer );
                _ok = _ok && r;
                return r ? r->box() : Box{};
            };
            _r->title = at( "title_banner" );
            _r->gold = at( "Kingdom_gold_text" );
            _r->total = at( "total_spent_text" );
            _r->face_ = at( "Hero_Portrait" );
            _r->okayAt = at( "Close_button" );
            _r->buyAt = at( "Purchase_Button_Released" );
            _r->row = at( _two ? "Army_display" : "Army_display_single" );
            shop = at( "Picture" );
            bigFree( h );
        }
        else
            _ok = false;
        char name[60];
        snprintf( name, sizeof name, SHOP, town ? SCHOOL[w.town( where ).type] : "generic" );
        _r->shop = part( name, "BG_Picture" );
        Head * const h = _ok ? p.group( name, 4, 5 ) : nullptr;
        if ( h && town ) {
            w.titleOf( w.town( where ).type, SMITHY, _r->head, sizeof _r->head );
            Table t( p.store(), "table.artifacts" );
            for ( int i = -2; t.row() && _ok; ++i ) {
                char key[48];
                copy( key, sizeof key, t.cell( 0 ) );
                if ( i >= 0 && key[0] && find( h, key ) )
                    _ok = sells( h, key, i, shop.x0, shop.y0 ) && _ok;
            }
        }
        else if ( h ) {
            uint16_t has[World::WARES];
            const int place = where & ~World::SITE;
            w.wares( place, has );
            w.nameOf( w.thingAt( place ), _r->head, sizeof _r->head );
            for ( int i = 0; i < World::WARES && _ok; ++i ) {
                const bool potion = i < World::POTIONS;
                char key[16];
                snprintf( key, sizeof key, "%s_%d", potion ? "Potion" : "Item", potion ? i + 1 : i + 1 - World::POTIONS );
                if ( has[i] != NONE )
                    _ok = sells( h, key, has[i], shop.x0, shop.y0 ) && _ok;
            }
        }
        _ok = _ok && h && _shown;
        bigFree( h );
        for ( int k = 0; k < 2 * STACKS && _ok; ++k )
            if ( const Stack s = w.customer( where, k / STACKS, k % STACKS ); s.what != NONE ) {
                _r->face[k / STACKS][k % STACKS] = faceOf( s, 52 );
                /* a hero first, of those at the gate */
                const Stack is = _on < 0 ? Stack{ NONE, 0 } : w.customer( where, _on / STACKS, _on % STACKS );
                if ( is.what == NONE || ( s.what & HERO && ( !( is.what & HERO ) || ( _on < STACKS && k >= STACKS ) ) ) )
                    _on = k;
            }
        looks();
        if ( _ok )
            return true;
        const char * const why = lastError ? lastError : "the pictures of a shop are not there";
        close();
        lastError = why;
        return false;
    }
    void Smith::close()
    {
        if ( !_r )
            return;
        _r->notice.close();
        for ( Part & a : _r->part )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        _font.close();
        _small.close();
        _tiny.close();
        _on = -1;
        _shown = 0;
        _two = false;
    }

    void Smith::looks()
    {
        if ( _on < 0 || !_ok )
            return;
        /* the last large picture gives way */
        for ( int i = 0; i < PARTS && _r->large; ++i )
            if ( _r->large == &_r->part[i] && i + 1 < PARTS && !_r->id[i + 1] ) {
                bigFree( _r->part[i].data );
                _r->part[i] = {};
                _r->id[i] = 0;
                break;
            }
        _r->large = faceOf( _world->customer( _where, _on / STACKS, _on % STACKS ), 82 );
    }
    int32_t Smith::sum() const
    {
        int32_t n = 0;
        for ( int i = 0; i < _shown; ++i )
            n += _r->ware[i].cost * _r->ware[i].n;
        return n;
    }
    bool Smith::pays() const
    {
        return _on >= 0 && sum() && sum() <= _world->funds[_world->me][GOLD];
    }
    void Smith::buy()
    {
        if ( !pays() )
            return;
        for ( int i = 0; i < _shown; ++i )
            for ( Ware & w = _r->ware[i]; w.n && _world->buys( _where, _on / STACKS, _on % STACKS, w.relic, w.cost ); )
                --w.n;
        all();
    }

    Box Smith::seat( const int i ) const
    {
        const int x = _r->row.x0 + to( 12 + i % STACKS * RING_BY ), y = _r->row.y0 + to( 10 + i / STACKS * LINE_BY );
        return { x, y, x + to( RING_BY ), y + to( LINE_BY - 3 ) };
    }
    Smith::Did Smith::click( const int x, const int y )
    {
        Box b;
        if ( _r->notice.is() ) {
            const int choice = _r->notice.click( x, y, b );
            if ( choice >= 0 ) {
                b = _r->notice.box();
                _r->notice.close();
            }
            if ( !b.empty() )
                paint( b );
            return STAYS;
        }
        if ( in( _r->okayAt, x, y ) )
            return CLOSES;
        if ( in( _r->buyAt, x, y ) ) {
            buy();
            return STAYS;
        }
        for ( int i = 0; i < 2 * STACKS; ++i )
            if ( in( seat( i ), x, y ) && _world->customer( _where, i / STACKS, i % STACKS ).what != NONE ) {
                _on = i;
                looks();
                all();
                return STAYS;
            }
        int by = 0, best = -1, far = 0;
        for ( int i = 0; i < _shown; ++i ) {
            const Ware & w = _r->ware[i];
            if ( in( w.less, x, y ) || in( w.more, x, y ) ) {
                best = i;
                by = in( w.more, x, y ) ? 1 : -1;
                break;
            }
            const int d = std::abs( x - ( w.at.x0 + w.at.x1 ) / 2 ) + std::abs( y - ( w.at.y0 + w.at.y1 ) / 2 );
            if ( in( w.at, x, y ) && ( best < 0 || d < far ) )
                best = i, far = d, by = 1;
        }
        if ( best >= 0 && _on >= 0 ) {
            Ware & w = _r->ware[best];
            w.n = std::clamp( w.n + by, 0, 99 );
            paint( Box{ 0, 0, to( 44 ) + 1, to( 34 ) + 1 }.moved( w.number.x0, w.number.y0 ) );
            paint( _r->total );
            paint( _r->buyAt );
        }
        return STAYS;
    }
    void Smith::ask( const int x, const int y )
    {
        if ( _r->notice.is() ) {
            const Box b = _r->notice.box();
            _r->notice.close();
            return paint( b );
        }
        for ( int i = 0; i < _shown; ++i )
            if ( in( _r->ware[i].at, x, y ) ) {
                Say & s = _r->say;
                memset( static_cast<void *>( &s ), 0, sizeof s );
                _world->describe( _r->ware[i].relic, s );
                s.kind = Say::TELLS;
                s.x = SHOW_W / 2;
                s.y = 300;
                if ( _r->notice.open( *_pack, _small, s, 0, 0 ) )
                    paint( _r->notice.box() );
                return;
            }
    }
    Smith::Did Smith::key( const uint8_t k )
    {
        if ( _r->notice.is() ) {
            ask( 0, 0 );
            return STAYS;
        }
        if ( k == '\n' || k == 27 )
            return CLOSES;
        if ( k == 'b' )
            buy();
        for ( int i = _on + ( k == '<' ? -1 : 1 ); ( k == '<' || k == '>' ) && i >= 0 && i < 2 * STACKS; i += k == '<' ? -1 : 1 )
            if ( _world->customer( _where, i / STACKS, i % STACKS ).what != NONE ) {
                _on = i;
                looks();
                all();
                break;
            }
        return STAYS;
    }

    void Smith::draw( const Canvas & c ) const
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Box all_ = c.box();
        const World & w = *_world;
        const auto at = [&]( const Part * const p, const Box & b ) {
            if ( p && p->data )
                put( c, all_, *p, b.x0 - p->ref.x0, b.y0 - p->ref.y0 );
        };
        const auto middle = [&]( const Part * const p, const Box & b ) {
            if ( p && p->data )
                put( c, b.cut( all_ ), *p, ( b.x0 + b.x1 - p->ref.x0 - p->ref.x1 ) / 2, ( b.y0 + b.y1 - p->ref.y0 - p->ref.y1 ) / 2 );
        };
        if ( _r->back )
            put( c, all_, *_r->back );
        at( _r->shop, { to( 49 ), to( 42 ), 0, 0 } );
        if ( _r->border )
            put( c, all_, *_r->border );
        middle( _r->large, _r->face_ );
        if ( _r->frame )
            put( c, all_, *_r->frame );
        for ( int i = 0; i < _shown; ++i ) {
            const Ware & a = _r->ware[i];
            char s[12];
            if ( a.is )
                put( c, all_, *a.is, a.x, a.y );
            middle( a.icon, a.iconAt );
            at( _r->arrow[0], a.less );
            at( _r->arrow[1], a.more );
            at( _r->box, a.number );
            const Box in_ = Box{ 0, 0, to( 44 ), to( 34 ) }.moved( a.number.x0, a.number.y0 );
            snprintf( s, sizeof s, "%d", a.n );
            h4::words( c, _small, in_, s, true, INK, GLINT );
            snprintf( s, sizeof s, "%ld", static_cast<long>( a.cost ) );
            h4::words( c, _tiny, a.price, s, true, INK, GLINT );
        }
        for ( int k = 0; k < 2 * STACKS; ++k ) {
            const int row = k / STACKS, i = k % STACKS, of = !i ? 0 : i < STACKS - 1 ? 1 : 2;
            if ( row && !_two )
                break;
            const int x = _r->row.x0 + to( i * RING_BY ), y = _r->row.y0 + to( row * LINE_BY );
            if ( _r->face[row][i] )
                put( c, all_, *_r->face[row][i], x + to( 15 ), y + to( 15 ) );
            if ( const Part * const ring = k == _on ? _r->lit[row][of] : _r->ring[row][of] )
                put( c, all_, *ring, x, y );
        }
        for ( int k = 0; k < 2 * STACKS; ++k )
            if ( const Stack is = w.customer( _where, k / STACKS, k % STACKS ); is.what != NONE ) {
                char n[8];
                shorten( is.many, _tiny, NUMBER_W, n, sizeof n );
                const int x = _r->row.x0 + to( k % STACKS * RING_BY ), y = _r->row.y0 + to( k / STACKS * LINE_BY );
                if ( _r->inset )
                    put( c, all_, *_r->inset, x, y );
                if ( is.what & HERO )
                    heroBars( c, all_, x, y, w.barsOf( is.what & ~HERO ) );
                else
                    _tiny.draw( c, x + ( to( 16 ) + to( 68 ) - _tiny.width( n ) ) / 2, y + ( to( 61 ) + to( 83 ) - _tiny.height() ) / 2, n, 0x0020, 0xCE59 );
            }
        at( _r->buy[!pays()], _r->buyAt );
        at( _r->okay, _r->okayAt );
        char s[16];
        h4::words( c, _font, _r->title, _r->head, true, INK, GLINT );
        shorten( w.funds[w.me][GOLD], _tiny, _r->gold.x1 - _r->gold.x0, s, sizeof s );
        h4::words( c, _tiny, _r->gold, s, true, INK, GLINT );
        snprintf( s, sizeof s, "%ld", static_cast<long>( sum() ) );
        h4::words( c, _small, _r->total, s, true, INK, GLINT );
        if ( _r->notice.is() )
            _r->notice.draw( c );
    }
    void Smith::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Smith::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }
    const char * Smith::wrong() const
    {
        if ( !_ok )
            return lastError ? lastError : "its pictures";
        if ( !_r->head[0] || strchr( _r->head, '%' ) )
            return "words of a shop";
        for ( int i = 0; i < _shown; ++i )
            if ( !_r->ware[i].cost || !_r->ware[i].is->data || _r->ware[i].price.empty() || ( _r->ware[i].relic & A_PARCHMENT && ( !_r->ware[i].icon || !_r->ware[i].icon->data ) ) )
                return "a ware";
        if ( _on >= 0 && ( !_r->large || !_r->large->data ) )
        {
            static char what[80] H3_COLD;
            const Stack is = _world->customer( _where, _on / STACKS, _on % STACKS );
            snprintf( what, sizeof what, "no face of %x, seat %d, %s", is.what, _on, _r->large ? "empty" : "none" );
            return what;
        }
        return nullptr;
    }
}
