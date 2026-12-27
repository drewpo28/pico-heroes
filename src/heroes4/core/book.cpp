/*
 * pico-heroes - see book.h. The window is the game's own (layers.dialog.spell_book, 800 x 600), 4/5 as large as all the others. Its layers say where
 * everything is: the first two spells of a row and the rows' beginnings are there, the others follow from them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "book.h"
#include "table.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace h4
{
    namespace
    {
        const char *const BOOK = "layers.dialog.spell_book", *const FRAMES = "layers.icons.spellbook_frames", *const TITLES = "layers.icons.spells.type";
        const char * const SCHOOL[] = { "Life", "Order", "Death", "Chaos", "Nature", "Generic" }; /* as the towns are numbered */
        const char * const SMALL[] = { "life", "order", "death", "chaos", "nature" };
        const char * const TAB[] = { "Damage", "Curse", "Blessings", "Summoning", "Combat", "Adventure", "Life", "Order", "Death", "Chaos", "Nature", "All", "Items", "Back", "Forward", "Done" };
        const char * const STATE[] = { "Released", "Highlighted", "Pressed" };
        constexpr int NUM = 4, DEN = 5;
        constexpr uint16_t BLACK = 0x0020, LIGHT = 0xCE59, FAINT = 0x6B2A;
        uint32_t hashed( const char * const s )
        {
            return Store::hash( s, static_cast<uint32_t>( strlen( s ) ) );
        }
        const char *const GUILD_ = "layers.dialog.mage_guild.book", *const PRESSED[] = { "layers.button.mage_guild.close", "layers.button.mage_guild.next_spell", "layers.button.mage_guild.last_spell" };
        const uint8_t MANY[2][5] = { { 3, 3, 2, 2, 1 }, { 2, 2, 2, 1, 1 } }; /* as World::guilds() has them */
        bool in( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1;
        }
        /* a part of the screen, or its colours for the palette */
        template <typename D> void pieces( Box b, uint8_t * const screen, uint16_t * const canvas, const D & draw )
        {
            b = b.cut( { 0, 0, SHOW_W, SHOW_H } );
            constexpr int WIDE = 160, HIGH = CANVAS / WIDE;
            for ( int y = b.y0; y < b.y1; y += HIGH )
                for ( int x = b.x0; x < b.x1; x += WIDE ) {
                    const Canvas c{ canvas, x, y, std::min( WIDE, b.x1 - x ), std::min( HIGH, b.y1 - y ) };
                    draw( c );
                    if ( h3::paletteCounting() )
                        for ( int i = 0; i < c.w * c.h; ++i )
                            h3::paletteCount( ( c.px[i] >> 11 ) << 3, ( c.px[i] >> 5 & 63 ) << 2, ( c.px[i] & 31 ) << 3, 1 );
                    else
                        toPalette( c, screen + y * SHOW_W + x, SHOW_W );
                    h3::alive();
                }
        }
        void words( const Canvas & c, const Font & f, const Box & b, const char * const s, const uint16_t colour )
        {
            f.draw( c, ( b.x0 + b.x1 - f.width( s ) ) / 2, ( b.y0 + b.y1 - f.height() ) / 2, s, colour, LIGHT );
        }
        /* in as many rows as it takes, in the middle */
        void rows( const Canvas & c, const Font & f, const Box & n, const char * const name, const uint16_t colour )
        {
            char s[80];
            const int many = wrapped( f, name, n.x1 - n.x0, s, sizeof s );
            const char * p = s;
            for ( int k = 0; k < many; ++k, p += strlen( p ) + 1 ) {
                const int top = ( n.y0 + n.y1 - many * f.height() ) / 2 + k * f.height();
                words( c, f, { n.x0, top, n.x1, top + f.height() }, p, colour );
            }
        }
    }

    bool Book::prepare( Pack & p )
    {
        bool ok = true;
        const auto group = [&]( const char * const g ) {
            Head * const h = p.group( g, NUM, DEN );
            ok = ok && h;
            bigFree( h );
            h3::alive();
        };
        for ( const char * const g : { BOOK, FRAMES, TITLES, GUILD_, PRESSED[0], PRESSED[1], PRESSED[2] } )
            group( g );
        for ( const char * const s : SMALL ) {
            char name[48];
            snprintf( name, sizeof name, "layers.icons.spells.%s.52", s );
            group( name );
        }
        return p.sync() && ok;
    }

    bool Book::open( Pack & p, const World & w, const Battle * const b, const int hero, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _screen = screen;
        _canvas = canvas;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for the spell book";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        _all = 0;
        _chosen = _under = -1;
        const int who = b ? b->acting() : -1;
        _points = b ? ( who >= 0 ? b->fighter( who ).points : 0 ) : w.deeds( hero ).points;
        for ( int i = 0; i < w.spells() && i < SPELL_ROOM; ++i ) {
            const Spell & s = w.spell( i );
            if ( b ? who < 0 || !( b->fighter( who ).book[i >> 3] >> ( i & 7 ) & 1 ) : !w.knows( hero, i ) )
                continue;
            const int cost = b ? b->costOf( who, i ) : s.cost;
            _r->entry[_all++] = { static_cast<uint8_t>( i ), static_cast<uint8_t>( std::clamp( cost, 0, 255 ) ), b && b->canCast( i ) };
        }
        /* school by school, the lower levels first */
        std::sort( _r->entry, _r->entry + _all, [&w]( const Entry & a, const Entry & c ) {
            const Spell &s = w.spell( a.spell ), &t = w.spell( c.spell );
            if ( s.school != t.school )
                return s.school < t.school;
            if ( s.level != t.level )
                return s.level < t.level;
            return strcasecmp( s.name, t.name ) < 0;
        } );

        Head * h = p.group( BOOK, NUM, DEN );
        bool ok = h != nullptr;
        const auto read = [&]( Part & to, const char * const name ) { ok = ok && partRead( p, to, h, hashed( name ) ); };
        const auto box = [&]( const char * const name ) {
            Part a = {};
            read( a, name );
            bigFree( a.data );
            return a.ref.box();
        };
        read( _r->back, "Background" );
        read( _r->edge[0], "Left" );
        read( _r->edge[1], "Right" );
        read( _r->edge[2], "Top" );
        read( _r->edge[3], "Bottom" );
        for ( int i = 0; i < TABS; ++i )
            for ( int k = 0; k < 3; ++k ) {
                char name[32];
                snprintf( name, sizeof name, "%s_%s", TAB[i], STATE[k] );
                read( _r->tab[i][k], name );
            }
        read( _r->badge, "Cost_Background" );
        read( _r->plate, "Name_Background" );
        read( _r->purse, "Points_Frame" );
        read( _r->titleBack, "Header_Background" );
        const Box first = box( "spell_1_row_1" ), second = box( "spell_2_row_1" );
        const char * const ROW[] = { nullptr, "row_2", "row_3", "row_4", "row_5", "row_6" };
        for ( int i = 0; i < 6; ++i ) {
            const Box to = i ? box( ROW[i] ) : first;
            for ( int k = 0; k < 2; ++k ) {
                const int x = to.x0 + k * ( second.x0 - first.x0 );
                _r->row[i * 2 + k] = { x, to.y0, x + first.x1 - first.x0, to.y0 + first.y1 - first.y0 };
            }
        }
        _r->header = box( "header" );
        /* the pictures begin 73 pixels from their left edge */
        _r->ribbon = box( "header_icon" ).moved( -73 * NUM / DEN, 0 );
        _r->name = box( "name" ).moved( -first.x0, -first.y0 );
        _r->cost = box( "cost" ).moved( -first.x0, -first.y0 );
        /* what is around a spell is kept from its corner */
        for ( Part * const a : { &_r->badge, &_r->plate } ) {
            a->ref.x0 -= first.x0, a->ref.x1 -= first.x0;
            a->ref.y0 -= first.y0, a->ref.y1 -= first.y0;
        }
        bigFree( h );
        h = p.group( FRAMES, NUM, DEN );
        ok = ok && h;
        for ( int i = 0; i < TOWNS; ++i )
            read( _r->frame[i], SCHOOL[i] );
        const Box icon = box( "spell_icon" );
        for ( Part & a : _r->frame ) {
            a.ref.x0 -= icon.x0, a.ref.x1 -= icon.x0;
            a.ref.y0 -= icon.y0, a.ref.y1 -= icon.y0;
        }
        bigFree( h );
        for ( Table t( p.store(), "table.interface" ); t.row(); )
            for ( int i = 0; i < CHAPTERS && t.cell( 0 ).is( "spellbook" ); ++i )
                if ( !_r->words[i][0] && t.cell( 1 ).is( TAB[i] ) )
                    copy( _r->words[i], sizeof _r->words[i], t.cell( 2 ) );
        ok = ok && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.12" );
        ok = ok && turn( b ? IN_COMBAT : EVERYTHING, 0 );
        if ( !ok )
            close();
        return ok;
    }
    void Book::drop()
    {
        for ( Part & a : _r->icon ) {
            bigFree( a.data );
            a = {};
        }
    }
    void Book::close()
    {
        if ( !_r )
            return;
        drop();
        for ( Part * a : { &_r->back, &_r->badge, &_r->plate, &_r->purse, &_r->title, &_r->titleBack } )
            bigFree( a->data );
        for ( Part & a : _r->edge )
            bigFree( a.data );
        for ( auto & t : _r->tab )
            for ( Part & a : t )
                bigFree( a.data );
        for ( Part & a : _r->frame )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        _font.close();
        _small.close();
    }

    bool Book::belongs( const Spell & s, const int tab ) const
    {
        switch ( tab ) {
        case DAMAGING:
            return s.is( DAMAGE );
        case CURSES:
            return s.is( CURSING );
        case BLESSINGS:
            return s.is( BLESSING );
        case SUMMONINGS:
            return s.is( SUMMONING );
        case IN_COMBAT:
            return s.is( COMBAT );
        case ON_MAP:
            return s.is( ADVENTURE );
        case EVERYTHING:
            return true;
        case ITEMS_: /* scrolls, wands and potions: nobody has them yet */
            return false;
        default:
            return s.school == tab - LIFE_;
        }
    }
    bool Book::turn( const int tab, const int page )
    {
        drop();
        if ( tab != _tab || !_r->title.data ) {
            bigFree( _r->title.data );
            _r->title = {};
            Head * const h = _pack->group( TITLES, NUM, DEN );
            const bool ok = h && partRead( *_pack, _r->title, h, hashed( TAB[tab] ) );
            bigFree( h );
            if ( !ok )
                return false;
        }
        _tab = tab;
        _many = 0;
        for ( int i = 0; i < _all; ++i )
            if ( belongs( _world->spell( _r->entry[i].spell ), tab ) )
                _r->shown[_many++] = static_cast<uint8_t>( i );
        _page = std::clamp( page, 0, std::max( 0, ( _many - 1 ) / OPEN ) );
        Head * h = nullptr;
        int of = -1;
        bool ok = true;
        for ( int i = 0; i < OPEN && _page * OPEN + i < _many && ok; ++i ) {
            const Entry & e = _r->entry[_r->shown[_page * OPEN + i]];
            const Spell & s = _world->spell( e.spell );
            if ( s.school != of ) {
                bigFree( h );
                char name[48];
                snprintf( name, sizeof name, "layers.icons.spells.%s.52", SMALL[s.school < MIGHT_ ? s.school : 0] );
                h = _pack->group( name, NUM, DEN );
                of = s.school;
            }
            ok = h && partRead( *_pack, _r->icon[i], h, s.icon );
            if ( ok && !e.can && _r->icon[i].data )
                partGrey( _r->icon[i] );
        }
        bigFree( h );
        return ok;
    }

    Box Book::boxOf( const int what ) const
    {
        if ( what < 0 )
            return {};
        if ( what < TABS )
            return _r->tab[what][0].ref.box().with( _r->tab[what][1].ref.box() ).with( _r->tab[what][2].ref.box() );
        const Box & at_ = _r->row[what - TABS];
        return _r->frame[0].ref.box().with( _r->plate.ref.box() ).with( _r->badge.ref.box() ).moved( at_.x0, at_.y0 );
    }
    int Book::at( const int x, const int y ) const
    {
        for ( int i = 0; i < TABS; ++i )
            if ( in( _r->tab[i][0].ref.box(), x, y ) && ( i != BACK || _page ) && ( i != FORWARD || ( _page + 1 ) * OPEN < _many ) )
                return i;
        for ( int i = 0; i < OPEN && _page * OPEN + i < _many; ++i )
            if ( in( boxOf( TABS + i ), x, y ) )
                return TABS + i;
        return -1;
    }

    void Book::draw( const Canvas & c )
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const auto put = [&c]( const Part & p, const int x = 0, const int y = 0, const int light = 16 ) {
            if ( p.data )
                skinDraw( c, c.box(), p.ref, p.data, true, x, y, light );
        };
        put( _r->back );
        for ( const Part & e : _r->edge )
            put( e );
        for ( int i = 0; i < TABS; ++i )
            if ( ( i != BACK || _page ) && ( i != FORWARD || ( _page + 1 ) * OPEN < _many ) )
                put( _r->tab[i][i == _tab ? 2 : i == _under ? 1 : 0] );
        put( _r->titleBack );
        words( c, _font, _r->header, _r->words[_tab], BLACK );
        put( _r->title, _r->ribbon.x0, _r->ribbon.y0 ); /* from the left page to the words */
        char s[12];
        for ( int i = 0; i < OPEN && _page * OPEN + i < _many; ++i ) {
            const Entry & e = _r->entry[_r->shown[_page * OPEN + i]];
            const Spell & t = _world->spell( e.spell );
            const int x = _r->row[i].x0, y = _r->row[i].y0;
            if ( boxOf( TABS + i ).cut( c.box() ).empty() )
                continue;
            put( _r->plate, x, y );
            put( _r->badge, x, y );
            put( _r->frame[t.school < MIGHT_ ? t.school : MIGHT_], x, y );
            put( _r->icon[i], x, y, _under == TABS + i && e.can ? 20 : 16 );
            const uint16_t colour = e.can ? BLACK : FAINT;
            snprintf( s, sizeof s, "%d", e.cost );
            words( c, _small, _r->cost.moved( x, y ), s, colour );
            rows( c, _small, _r->name.moved( x, y ), t.name, colour );
        }
        put( _r->purse );
        snprintf( s, sizeof s, "%d", _points );
        words( c, _font, _r->purse.ref.box(), s, BLACK );
    }
    void Book::paint( const Box b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Book::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    void Book::point( const int x, const int y )
    {
        const int was = _under;
        _under = at( x, y );
        if ( _under == was )
            return;
        for ( const int i : { was, _under } )
            if ( i >= 0 )
                paint( boxOf( i ) );
    }
    Book::Click Book::click( const int x, const int y )
    {
        point( x, y );
        if ( _under < 0 )
            return STAYS;
        if ( _under >= TABS ) {
            const Entry & e = _r->entry[_r->shown[_page * OPEN + _under - TABS]];
            _chosen = e.spell;
            return e.can ? CASTS : STAYS;
        }
        if ( _under == DONE )
            return LEAVES;
        if ( _under < CHAPTERS )
            return turn( _under, 0 ) ? all(), STAYS : LEAVES;
        return key( _under == BACK ? '<' : '>' );
    }
    Book::Click Book::key( const uint8_t letter )
    {
        if ( letter == '\n' || letter == 27 )
            return LEAVES;
        const int to = _page + ( letter == '<' ? -1 : letter == '>' ? 1 : 0 );
        if ( to == _page || to < 0 || to * OPEN >= _many )
            return STAYS;
        if ( !turn( _tab, to ) )
            return LEAVES;
        _under = -1;
        all();
        return STAYS;
    }

    /* ---- the guild's ---- */
    bool GuildBook::open( Pack & p, const World & w, const int town, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _screen = screen;
        _canvas = canvas;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for the guild's book";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        _all = 0;
        _under = -1;
        Head * h = p.group( GUILD_, NUM, DEN );
        bool ok = h != nullptr;
        const auto read = [&]( Part & to, const char * const name ) { ok = ok && partRead( p, to, h, hashed( name ) ); };
        const auto box = [&]( const char * const name ) {
            Part a = {};
            read( a, name );
            bigFree( a.data );
            return a.ref.box();
        };
        read( _r->pages, "Book_Pages" );
        char name[40];
        for ( int i = 0; i < LEVELS; ++i ) {
            /* the third is where the first one is, the fourth where the second */
            snprintf( name, sizeof name, "Level_%d_Spells_Background", i == 2 ? 1 : i == 3 ? 2 : i + 1 );
            read( _r->title[i], name );
            snprintf( name, sizeof name, "level_%d_spells", i + 1 );
            _r->level[i] = box( name );
        }
        const Box first = box( "level_1_frame_1" );
        read( _r->plate, "Spell_Background" );
        _r->plate.ref.x0 -= first.x0, _r->plate.ref.x1 -= first.x0;
        _r->plate.ref.y0 -= first.y0, _r->plate.ref.y1 -= first.y0;
        _r->name = box( "Level_1_name_1" ).moved( -first.x0, -first.y0 );
        /* of each level those of the town's own school first, then those of the two beside it */
        const int own = w.town( town ).type;
        for ( int level = 1; level <= LEVELS; ++level )
            for ( const int far : { 0, 1, 4 } ) {
                int n = !far ? 0 : MANY[0][level - 1] + ( far == 4 ? MANY[1][level - 1] : 0 );
                for ( int i = 0; i < w.spells(); ++i )
                    if ( const Spell & s = w.spell( i ); s.level == level && s.school == ( own + far ) % 5 && w.teaches( town, i ) && _all < MOST ) {
                        snprintf( name, sizeof name, "level_%d_frame_%d", level, ++n );
                        _r->at[_all] = box( name );
                        _r->spell[_all++] = static_cast<uint8_t>( i );
                    }
            }
        const char * const PLACE[BUTTONS] = { "close_button", "Next_Page", "Previous_Page" };
        Box on[BUTTONS];
        for ( int i = 0; i < BUTTONS; ++i )
            on[i] = box( PLACE[i] );
        bigFree( h );
        for ( int i = 0; i < BUTTONS; ++i ) {
            h = p.group( PRESSED[i], NUM, DEN );
            ok = ok && h;
            for ( int k = 0; k < 2; ++k ) {
                Part & b = _r->button[i][k];
                read( b, STATE[k] );
                b.ref.x0 += on[i].x0, b.ref.x1 += on[i].x0;
                b.ref.y0 += on[i].y0, b.ref.y1 += on[i].y0;
            }
            bigFree( h );
        }
        h = p.group( FRAMES, NUM, DEN );
        ok = ok && h;
        for ( int i = 0; i < TOWNS; ++i )
            read( _r->frame[i], SCHOOL[i] );
        const Box icon = box( "spell_icon" );
        _r->name = _r->name.moved( -icon.x0, -icon.y0 );
        for ( Part * a : { &_r->frame[0], &_r->frame[1], &_r->frame[2], &_r->frame[3], &_r->frame[4], &_r->frame[5], &_r->plate } ) {
            a->ref.x0 -= icon.x0, a->ref.x1 -= icon.x0;
            a->ref.y0 -= icon.y0, a->ref.y1 -= icon.y0;
        }
        for ( int i = 0; i < _all; ++i ) /* where the picture inside of its frame is */
            _r->at[i] = _r->at[i].moved( icon.x0, icon.y0 );
        bigFree( h );
        w.phrase( "level_x_spells.mage_guild", _r->words, sizeof _r->words );
        ok = ok && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.12" ) && turn( 0 );
        if ( !ok )
            close();
        return ok;
    }
    void GuildBook::close()
    {
        if ( !_r )
            return;
        for ( Part & a : _r->icon )
            bigFree( a.data );
        for ( Part & a : _r->title )
            bigFree( a.data );
        for ( Part & a : _r->frame )
            bigFree( a.data );
        for ( auto & b : _r->button )
            for ( Part & a : b )
                bigFree( a.data );
        bigFree( _r->pages.data );
        bigFree( _r->plate.data );
        bigFree( _r );
        _r = nullptr;
        _font.close();
        _small.close();
    }
    bool GuildBook::turn( const int leaf )
    {
        _leaf = leaf;
        Head * h = nullptr;
        int of = -1;
        bool ok = true;
        for ( Part & a : _r->icon ) {
            bigFree( a.data );
            a = {};
        }
        for ( int i = 0; i < _all && ok; ++i ) {
            const Spell & s = _world->spell( _r->spell[i] );
            if ( ( s.level > 2 ) != leaf )
                continue;
            if ( s.school != of ) {
                bigFree( h );
                char name[48];
                snprintf( name, sizeof name, "layers.icons.spells.%s.52", SMALL[s.school] );
                h = _pack->group( name, NUM, DEN );
                of = s.school;
            }
            ok = h && partRead( *_pack, _r->icon[i], h, s.icon );
        }
        bigFree( h );
        return ok;
    }
    const char * GuildBook::wrong() const
    {
        for ( int i = 0; i < _all; ++i ) {
            if ( _r->at[i].empty() || _r->at[i].x0 < 10 )
                return "a spell of the guild has no place";
            if ( ( _world->spell( _r->spell[i] ).level > 2 ) == _leaf && !_r->icon[i].data )
                return "a spell of the guild has no picture";
            for ( int k = 0; k < i; ++k )
                if ( _r->at[i].x0 == _r->at[k].x0 && _r->at[i].y0 == _r->at[k].y0 && ( _world->spell( _r->spell[i] ).level > 2 ) == ( _world->spell( _r->spell[k] ).level > 2 ) )
                    return "two spells of the guild in one place";
        }
        return nullptr;
    }

    int GuildBook::under( const int x, const int y ) const
    {
        for ( int i = 0; i < BUTTONS; ++i )
            if ( ( i == CLOSE || ( i == NEXT ) == !_leaf ) && in( _r->button[i][0].ref.box(), x, y ) )
                return i;
        return -1;
    }
    void GuildBook::draw( const Canvas & c )
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const auto put = [&c]( const Part & p, const int x = 0, const int y = 0 ) {
            if ( p.data )
                skinDraw( c, c.box(), p.ref, p.data, true, x, y );
        };
        put( _r->pages );
        for ( int i = _leaf * 2; i < ( _leaf ? LEVELS : 2 ); ++i ) {
            put( _r->title[i] );
            char s[60];
            const char * const p = strstr( _r->words, "%level" );
            snprintf( s, sizeof s, "%.*s%d%s", static_cast<int>( p ? p - _r->words : 0 ), _r->words, i + 1, p ? p + 6 : "" );
            words( c, _font, _r->level[i], s, BLACK );
        }
        for ( int i = 0; i < _all; ++i ) {
            const Spell & s = _world->spell( _r->spell[i] );
            const int x = _r->at[i].x0, y = _r->at[i].y0;
            if ( ( s.level > 2 ) != _leaf || _r->plate.ref.box().with( _r->frame[s.school].ref.box() ).moved( x, y ).cut( c.box() ).empty() )
                continue;
            put( _r->plate, x, y );
            put( _r->frame[s.school], x, y );
            put( _r->icon[i], x, y );
            rows( c, _small, _r->name.moved( x, y ), s.name, BLACK );
        }
        for ( int i = 0; i < BUTTONS; ++i )
            if ( i == CLOSE || ( i == NEXT ) == !_leaf )
                put( _r->button[i][_under == i] );
    }
    void GuildBook::paint( const Box b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void GuildBook::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }
    void GuildBook::point( const int x, const int y )
    {
        const int was = _under;
        _under = under( x, y );
        for ( const int i : { was, _under } )
            if ( i >= 0 && was != _under )
                paint( _r->button[i][0].ref.box().with( _r->button[i][1].ref.box() ) );
    }
    bool GuildBook::click( const int x, const int y )
    {
        point( x, y );
        return _under < 0 || key( _under == CLOSE ? 27 : _under == NEXT ? '>' : '<' );
    }
    bool GuildBook::key( const uint8_t letter )
    {
        if ( letter == '\n' || letter == 27 )
            return false;
        if ( letter != ( _leaf ? '<' : '>' ) )
            return true;
        if ( !turn( !_leaf ) )
            return false;
        _under = -1;
        all();
        return true;
    }
}
