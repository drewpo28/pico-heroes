/*
 * pico-heroes - see book.h. The window is the game's own (layers.dialog.spell_book, 800 x 600), 4/5 as large as all the others. Its layers say where
 * everything is: the first two spells of a row and the rows' beginnings are there, the others follow from them.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "book.h"
#include "table.h"
#include "window.h"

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
        const char *const GUILD_ = "layers.dialog.mage_guild.book", *const PRESSED[] = { "layers.button.mage_guild.close", "layers.button.mage_guild.next_spell", "layers.button.mage_guild.last_spell", "layers.button.mage_guild.last_spell", "layers.button.mage_guild.next_spell", "layers.button.spellbook.index", "layers.button.spellbook.last_hero", "layers.button.spellbook.next_hero" },
                          *const CASTING = "layers.button.spellbook.cast_spell", *const ARROWS = "layers.control.button_scroll", *const THINGS[] = { "layers.icons.artifacts.item", "layers.icons.artifacts.armor", "layers.icons.artifacts.weapon", "layers.icons.artifacts.special" };
        constexpr uint16_t PAPER = 0xF6D5, RED = 0xA800; /* of the pages; of what is too dear */
        constexpr int BETWEEN = 16; /* the help and the tale */
        const uint8_t MANY[2][5] = { { 3, 3, 2, 2, 1 }, { 2, 2, 2, 1, 1 } }; /* as World::guilds() has them */
        void words( const Canvas & c, const Font & f, const Box & b, const char * const s, const uint16_t colour )
        {
            f.draw( c, ( b.x0 + b.x1 - f.width( s ) ) / 2, ( b.y0 + b.y1 - f.height() ) / 2, s, colour, LIGHT );
        }
        /* an artifact is smaller than the place of a spell, which begins at 0, 0 */
        int middle_( const Part & p, const int way )
        {
            return way ? 44 * NUM / DEN / 2 - ( p.ref.y0 + p.ref.y1 ) / 2 : 62 * NUM / DEN / 2 - ( p.ref.x0 + p.ref.x1 ) / 2;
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

    /* ---- a page about one spell ---- */
    bool SpellPage::read( Pack & p, const World & w, const int spell, const uint32_t artifact, const char * const group, const char * const title, const char * const help, const char * const tale, const int wide, const Font & f, const Font & script )
    {
        drop();
        const Spell & s = w.spell( spell );
        const int school = s.school < 5 ? s.school : 0;
        char name_[48];
        const auto read = [&]( Part & to, const char * const from, const uint32_t what ) {
            Head * const h = p.group( from, NUM, DEN );
            const bool ok = h && partRead( p, to, h, what );
            bigFree( h );
            return ok;
        };
        snprintf( name_, sizeof name_, "layers.icons.spells.%s.%d", SMALL[school], 52 );
        frame = static_cast<uint8_t>( artifact ? 5 : school );
        bool ok = artifact ? read( icon, group, artifact ) : read( icon, name_, s.icon );
        snprintf( name_, sizeof name_, "layers.icons.spells.%s.%d", SMALL[school], 180 );
        ok = ok && read( shade, name_, s.icon );
        partFade( shade, PAPER );
        snprintf( name, sizeof name, "%s", title );
        rows = static_cast<int16_t>( wrapped( f, help, wide, words, sizeof words ) );
        const char * end = words;
        for ( int i = 0; i < rows; ++i )
            end += strlen( end ) + 1;
        tales = static_cast<int16_t>( end - words < static_cast<int>( sizeof words ) - 40 ? wrapped( script, tale, wide, words + ( end - words ), static_cast<int>( sizeof words - ( end - words ) ) ) : 0 );
        from = 0;
        return ok;
    }
    void SpellPage::drop()
    {
        bigFree( icon.data );
        bigFree( shade.data );
        icon = shade = {};
        rows = tales = 0;
    }
    int SpellPage::over( const Box & at, const Font & f, const Font & script ) const
    {
        const int high = rows * f.height() + BETWEEN + tales * script.height() - ( at.y1 - at.y0 );
        return high > 0 ? ( high + f.height() - 1 ) / f.height() : 0;
    }
    void SpellPage::draw( const Canvas & c, const Box & at, const Font & f, const Font & script ) const
    {
        int y = at.y0 - from * f.height();
        const char * s = words;
        for ( int i = 0; i < rows + tales; ++i, s += strlen( s ) + 1 ) {
            const Font & is = i < rows ? f : script;
            y += i == rows ? BETWEEN : 0;
            if ( y >= at.y0 && y + is.height() <= at.y1 + 2 && y < c.y + c.h && y + is.height() > c.y )
                is.draw( c, at.x0, y, s, BLACK, LIGHT );
            y += is.height();
        }
    }
    namespace
    {
        /* what the game says of a spell: 33 its help, 34 a tale, 35 of who knows it in a guild, 36 in the book of who has it */
        void told( const Store & store, const Spell & s, char * const help, const size_t room, char * const tale, const size_t more, char * const who, const size_t large, const int which )
        {
            help[0] = tale[0] = who[0] = 0;
            for ( Table t( store, "table.spells" ); t.row(); )
                if ( t.cell( 0 ).n && Store::hash( t.cell( 0 ).s, t.cell( 0 ).n ) == s.icon ) {
                    copy( help, room, t.cell( 33 ) );
                    copy( tale, more, t.cell( 34 ) );
                    copy( who, large, t.cell( which ) );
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
        for ( const char * const g : { BOOK, FRAMES, TITLES, GUILD_, PRESSED[0], PRESSED[1], PRESSED[2], PRESSED[5], PRESSED[6], PRESSED[7], CASTING, ARROWS, THINGS[0], THINGS[1], THINGS[2], THINGS[3] } )
            group( g );
        for ( const char * const s : SMALL ) {
            char name[48];
            snprintf( name, sizeof name, "layers.icons.spells.%s.52", s );
            group( name );
            snprintf( name, sizeof name, "layers.icons.spells.%s.180", s );
            group( name );
        }
        return p.sync() && ok;
    }

    bool Book::open( Pack & p, const World & w, const Battle * const b, const int hero, uint8_t * const screen, uint16_t * const canvas, const Stack & of )
    {
        close();
        _of = b || hero >= 0 ? Stack{ NONE, 0 } : of;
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
        _acts = b;
        _points = b ? ( who >= 0 ? b->fighter( who ).points : 0 ) : hero >= 0 ? w.deeds( hero ).points : _of.what != NONE ? w.creature( _of.what ).points : 0;
        uint8_t can[26] = {};
        if ( _of.what != NONE )
            Battle::taught( w, _of.what, can );
        _hero = !b ? hero : who >= 0 && b->fighter( who ).what & HERO ? b->fighter( who ).what & ~HERO : -1;
        for ( int i = 0; i < w.spells() && i < SPELL_ROOM; ++i ) /* its own; and what a wand or potions give, each for itself */
            for ( const Battle::Pays how : { Battle::OWN_POINTS, Battle::A_WAND, Battle::A_BOTTLE } ) {
                const int gift = how == Battle::OWN_POINTS || _hero < 0 ? -1 : w.holds( _hero, i, how == Battle::A_WAND );
                if ( _all == Room::ALL || ( b ? who < 0 || !b->pays( who, i, how ) : how == Battle::OWN_POINTS ? !( hero >= 0 ? w.knows( hero, i ) : can[i >> 3] >> ( i & 7 ) & 1 ) : gift < 0 ) || ( how != Battle::OWN_POINTS && gift < 0 ) )
                    continue;
                Entry & e = _r->entry[_all++];
                e = {};
                e.spell = static_cast<uint8_t>( i );
                e.how = how;
                e.gift = static_cast<int16_t>( gift );
                e.has = static_cast<int16_t>( how == Battle::A_WAND ? b ? b->fighter( who ).charge : 30 : _points );
                int cost = 0;
                if ( how == Battle::A_BOTTLE )
                    e.many = static_cast<uint8_t>( std::clamp( b ? b->bottles( who, i ) : w.bottles( hero, i ), 1, 99 ) );
                else if ( how == Battle::A_WAND )
                    cost = w.spell( i ).cost;
                else if ( b ) {
                    b->uses = how;
                    cost = b->costOf( who, i );
                }
                else
                    cost = hero >= 0 ? w.asks( hero, i ) : w.spell( i ).cost;
                e.cost = static_cast<uint8_t>( std::clamp( cost, 0, 255 ) );
                e.poor = cost > e.has;
                if ( b ) {
                    b->uses = how;
                    e.can = !e.poor && b->canCast( i );
                    b->uses = -1;
                }
                else
                    e.can = !e.poor && hero >= 0 && ( how == Battle::OWN_POINTS ? w.castable( hero, i, 1 ) : how == Battle::A_BOTTLE && w.castable( hero, i, 2 ) );
            }
        /* school by school, the lower levels first */
        std::sort( _r->entry, _r->entry + _all, [&w]( const Entry & a, const Entry & c ) {
            const Spell &s = w.spell( a.spell ), &t = w.spell( c.spell );
            if ( s.school != t.school )
                return s.school < t.school;
            if ( s.level != t.level )
                return s.level < t.level;
            const int by = strcasecmp( s.name, t.name );
            return by ? by < 0 : a.how < c.how;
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
        read( _r->charges, "Charges" );
        read( _r->info[0], "Information_Released" );
        read( _r->info[1], "Information_highlighted" );
        read( _r->under[0], "Spell_Name_Background" );
        read( _r->under[1], "Spell_Name_2_Background" );
        _r->title_[0] = box( "spell_name" );
        _r->title_[1] = box( "spell_name_2" );
        _r->text = box( "description_text" );
        _r->shadeAt = box( "icon_silhouette" );
        _r->spellAt = box( "spell_Details" );
        _r->far = box( "spell_Details2" ).x0 - _r->spellAt.x0;
        _r->down = box( "spell_Details2" ).y0 - _r->spellAt.y0;
        _r->castAt = box( "cast_spell_detail" );
        _r->indexAt = box( "index_button" );
        _r->arrowAt[0] = box( "spell_details_scroll_up" );
        _r->arrowAt[1] = box( "spell_details_scroll_down" );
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
        for ( Part * const a : { &_r->badge, &_r->plate, &_r->charges, &_r->info[0], &_r->info[1] } ) {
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
        const auto stands = []( Part & a, const Box & at ) {
            const Box b = a.ref.box().moved( at.x0 - a.ref.x0, at.y0 - a.ref.y0 );
            a.ref.x0 = static_cast<int16_t>( b.x0 ), a.ref.y0 = static_cast<int16_t>( b.y0 ), a.ref.x1 = static_cast<int16_t>( b.x1 ), a.ref.y1 = static_cast<int16_t>( b.y1 );
        };
        _r->spellAt = _r->spellAt.moved( icon.x0, icon.y0 );
        h = p.group( CASTING, NUM, DEN );
        ok = ok && h;
        read( _r->cast[0], "Released" );
        read( _r->cast[1], "Highlighted" );
        read( _r->cast[2], "Disabled" );
        for ( Part & a : _r->cast )
            stands( a, _r->castAt );
        bigFree( h );
        h = p.group( PRESSED[5], NUM, DEN );
        ok = ok && h;
        read( _r->index[0], "Released" );
        read( _r->index[1], "Highlighted" );
        for ( Part & a : _r->index )
            stands( a, _r->indexAt );
        bigFree( h );
        h = p.group( ARROWS, NUM, DEN );
        ok = ok && h;
        read( _r->arrow[0], "UP_Released" );
        read( _r->arrow[1], "Down_Released" );
        for ( int i = 0; i < 2; ++i )
            stands( _r->arrow[i], _r->arrowAt[i] );
        bigFree( h );
        w.phrase( "cost.mage_guild", _r->cost_, sizeof _r->cost_ );
        w.phrase( "potion.spellbook", _r->potion, sizeof _r->potion );
        w.phrase( "potions.spellbook", _r->potions, sizeof _r->potions );
        for ( Table t( p.store(), "table.interface" ); t.row(); )
            for ( int i = 0; i < CHAPTERS && t.cell( 0 ).is( "spellbook" ); ++i )
                if ( !_r->words[i][0] && t.cell( 1 ).is( TAB[i] ) )
                    copy( _r->words[i], sizeof _r->words[i], t.cell( 2 ) );
        ok = ok && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.12" ) && _fine.open( p.store(), "font.prose_antique.10" ) && _large.open( p.store(), "font.prose_antique.16" ) && _script.open( p.store(), "font.script.14" );
        ok = ok && turn( b ? IN_COMBAT : ON_MAP, 0 );
        if ( !ok )
            close();
        return ok;
    }
    void Book::drop()
    {
        for ( SpellPage & a : _r->page )
            a.drop();
        _detail = -1;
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
        for ( Part * a : { &_r->back, &_r->badge, &_r->plate, &_r->purse, &_r->title, &_r->titleBack, &_r->charges, &_r->info[0], &_r->info[1], &_r->under[0], &_r->under[1], &_r->cast[0], &_r->cast[1], &_r->cast[2], &_r->index[0], &_r->index[1], &_r->arrow[0], &_r->arrow[1] } )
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
        for ( Font * const f : { &_font, &_small, &_fine, &_large, &_script } )
            f->close();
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
            if ( tab == ITEMS_ ? _r->entry[i].how != Battle::OWN_POINTS : belongs( _world->spell( _r->entry[i].spell ), tab ) )
                _r->shown[_many++] = static_cast<uint8_t>( i );
        _page = std::clamp( page, 0, std::max( 0, ( _many - 1 ) / OPEN ) );
        Head * h = nullptr;
        int of = -1;
        bool ok = true;
        for ( int i = 0; i < OPEN && _page * OPEN + i < _many && ok; ++i ) {
            const Entry & e = _r->entry[_r->shown[_page * OPEN + i]];
            const Spell & s = _world->spell( e.spell );
            snprintf( _r->line[i], sizeof _r->line[i], "%s", s.name );
            if ( e.how != Battle::OWN_POINTS ) {
                Say::Set set;
                uint32_t layer;
                _world->looks( _world->gift( static_cast<uint32_t>( e.gift ) ).relic, set, layer );
                Head * const g = _pack->group( THINGS[set == Say::SPECIAL ? 3 : set - Say::ITEM], NUM, DEN );
                ok = g && partRead( *_pack, _r->icon[i], g, layer );
                bigFree( g );
                if ( ok && !e.can && _r->icon[i].data )
                    partGrey( _r->icon[i] );
                continue;
            }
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
        for ( Table t( _pack->store(), "table.spells" ); t.row(); )
            for ( int i = 0; i < OPEN && _page * OPEN + i < _many; ++i )
                if ( const int spell = _r->entry[_r->shown[_page * OPEN + i]].spell; t.cell( 0 ).n && Store::hash( t.cell( 0 ).s, t.cell( 0 ).n ) == _world->spell( spell ).icon && t.cell( 36 ).n )
                    copy( _r->line[i], sizeof _r->line[i], t.cell( 36 ) );
        for ( int i = 0; i < OPEN && _page * OPEN + i < _many; ++i )
            words_( _r->line[i], sizeof _r->line[i], _r->entry[_r->shown[_page * OPEN + i]].spell );
        return ok;
    }
    void Book::words_( char * const s, const uint32_t room, const int spell ) const
    {
        _world->spelled( s, room, spell, _acts ? _acts->powerOf( _acts->acting(), spell ) : _hero >= 0 ? _world->powerOf( _hero, spell ) : Battle::powerOf( *_world, _of, spell ), _hero >= 0 ? _world->hero( _hero ).name : nullptr, _hero < 0 || _world->hero( _hero ).man );
    }
    /* what stands for its price */
    void Book::price( char * const s, const size_t room, const int entry ) const
    {
        const Entry & e = _r->entry[entry];
        if ( e.how == Battle::A_BOTTLE )
            snprintf( s, room, "%d %s", e.many, e.many == 1 ? _r->potion : _r->potions );
        else
            snprintf( s, room, "%s %d", _r->cost_, e.cost );
    }
    /* it and the one beside it, each on its page */
    bool Book::detail( const int i )
    {
        const int to = i / 2 * 2;
        char * const help = static_cast<char *>( bigAlloc( 1600 ) );
        bool ok = help;
        for ( int k = 0; k < 2 && ok; ++k ) {
            if ( to + k >= _many ) {
                _r->page[k].drop();
                continue;
            }
            const Entry & e = _r->entry[_r->shown[to + k]];
            const Spell & s = _world->spell( e.spell );
            char * const tale = help + 1000, * const who = help + 1400;
            told( _pack->store(), s, help, 700, tale, 400, who, 200, 36 );
            char title[64], cost[32];
            snprintf( title, sizeof title, "%s", s.name );
            uint32_t layer = 0;
            const char * group = nullptr;
            if ( e.how != Battle::OWN_POINTS ) {
                const int relic = _world->gift( static_cast<uint32_t>( e.gift ) ).relic;
                Say::Set set;
                _world->looks( relic, set, layer );
                group = THINGS[set == Say::SPECIAL ? 3 : set - Say::ITEM];
                _world->nameOf( relic, false, title, sizeof title );
            }
            price( cost, sizeof cost, _r->shown[to + k] );
            const size_t n = strlen( help );
            snprintf( help + n, 1000 - n, "\n\n%s", cost );
            replaced( who, 200, "%Spell_Name", "" ); /* it is over the page */
            for ( const char * const key : { "%Spell_name\n", "%Spell_name", "%capitalize_spell_name\n", "%Capitalize_spell_name\n", "%spell_name" } )
                replaced( who, 200, key, "" );
            words_( who, 200, e.spell );
            if ( who[0] ) {
                const size_t m = strlen( help );
                snprintf( help + m, 1000 - m, "\n%s", who );
            }
            ok = _r->page[k].read( *_pack, *_world, e.spell, layer, group, title, help, tale, _r->text.x1 - _r->text.x0, _large, _script );
        }
        bigFree( help );
        _detail = ok ? to : -1;
        return ok;
    }
    void Book::wheel( const int by )
    {
        for ( int k = 0; k < 2 && _detail >= 0; ++k ) {
            SpellPage & a = _r->page[k];
            const int16_t was = a.from;
            a.from = static_cast<int16_t>( std::clamp( a.from + by, 0, a.over( _r->text, _large, _script ) ) );
            if ( was != a.from )
                paint( _r->text.moved( k * _r->far, k * _r->down ) );
        }
    }
    const char * Book::wrong() const
    {
        for ( int i = 0; i < OPEN && _page * OPEN + i < _many; ++i )
            if ( !_r->icon[i].data || strchr( _r->line[i], '%' ) || !_r->line[i][0] )
                return "a spell of the book has no picture or no words";
        for ( int k = 0; k < 2 && _detail >= 0 && _detail + k < _many; ++k )
            if ( const SpellPage & a = _r->page[k]; !a.icon.data || !a.name[0] || a.rows < 3 )
                return "a page about a spell is not whole";
        return nullptr;
    }

    Box Book::boxOf( const int what ) const
    {
        if ( what < 0 )
            return {};
        if ( what < TABS )
            return _r->tab[what][0].ref.box().with( _r->tab[what][1].ref.box() ).with( _r->tab[what][2].ref.box() );
        if ( what >= INDEX_ )
            return _r->index[0].ref.box().with( _r->index[1].ref.box() );
        if ( what >= UP_ )
            return _r->arrow[what >= DOWN_].ref.box().moved( ( what & 1 ) * _r->far, ( what & 1 ) * _r->down );
        if ( what >= CAST_ )
            return _r->cast[0].ref.box().with( _r->cast[1].ref.box() ).moved( ( what & 1 ) * _r->far, ( what & 1 ) * _r->down );
        if ( what >= INFO )
            return _r->info[0].ref.box().with( _r->info[1].ref.box() ).moved( _r->row[what - INFO].x0, _r->row[what - INFO].y0 );
        const Box & at_ = _r->row[what - TABS];
        return _r->frame[0].ref.box().with( _r->plate.ref.box() ).with( _r->badge.ref.box() ).moved( at_.x0, at_.y0 );
    }
    int Book::at( const int x, const int y ) const
    {
        for ( int i = 0; i < TABS; ++i )
            if ( in( _r->tab[i][0].ref.box(), x, y ) && ( i != BACK || back() ) && ( i != FORWARD || forward() ) )
                return i;
        if ( _detail >= 0 ) {
            for ( const int first : { CAST_, UP_, DOWN_ } )
                for ( int k = 0; k < 2 && _detail + k < _many; ++k )
                    if ( in( boxOf( first + k ), x, y ) && ( first == CAST_ ? _r->entry[_r->shown[_detail + k]].can : _r->page[k].over( _r->text, _large, _script ) > 0 ) )
                        return first + k;
            return in( boxOf( INDEX_ ), x, y ) ? int( INDEX_ ) : -1;
        }
        for ( int i = 0; i < OPEN && _page * OPEN + i < _many; ++i )
            if ( in( _r->info[0].ref.box().moved( _r->row[i].x0, _r->row[i].y0 ), x, y ) )
                return INFO + i;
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
            if ( ( i != BACK || back() ) && ( i != FORWARD || forward() ) )
                put( _r->tab[i][i == _tab ? 2 : i == _under ? 1 : 0] );
        put( _r->purse );
        char s[32];
        snprintf( s, sizeof s, "%d", _points );
        words( c, _font, _r->purse.ref.box(), s, BLACK );
        if ( _detail >= 0 ) {
            for ( int k = 0; k < 2 && _detail + k < _many; ++k ) {
                const SpellPage & a = _r->page[k];
                const int x = k * _r->far, y = k * _r->down;
                put( a.shade, _r->shadeAt.x0 + x - a.shade.ref.x0, _r->shadeAt.y0 + y - a.shade.ref.y0 );
                put( _r->under[k] );
                rows( c, _font.width( a.name ) <= _r->title_[k].x1 - _r->title_[k].x0 ? _font : _small, _r->title_[k], a.name, BLACK );
                put( _r->frame[a.frame], _r->spellAt.x0 + x, _r->spellAt.y0 + y );
                put( a.icon, _r->spellAt.x0 + x + ( a.frame == 5 ? middle_( a.icon, 0 ) : 0 ), _r->spellAt.y0 + y + ( a.frame == 5 ? middle_( a.icon, 1 ) : 0 ) );
                a.draw( c, _r->text.moved( x, y ), _large, _script );
                put( _r->cast[!_r->entry[_r->shown[_detail + k]].can ? 2 : _under == CAST_ + k], x, y );
                if ( a.over( _r->text, _large, _script ) )
                    for ( const Part & p : _r->arrow )
                        put( p, x, y );
            }
            put( _r->index[_under == INDEX_] );
            return;
        }
        put( _r->titleBack );
        words( c, _font, _r->header, _r->words[_tab], BLACK );
        put( _r->title, _r->ribbon.x0, _r->ribbon.y0 ); /* from the left page to the words */
        for ( int i = 0; i < OPEN && _page * OPEN + i < _many; ++i ) {
            const Entry & e = _r->entry[_r->shown[_page * OPEN + i]];
            const Spell & t = _world->spell( e.spell );
            const bool item = e.how != Battle::OWN_POINTS;
            const int x = _r->row[i].x0, y = _r->row[i].y0;
            if ( boxOf( TABS + i ).with( boxOf( INFO + i ) ).cut( c.box() ).empty() )
                continue;
            put( _r->plate, x, y );
            put( _r->badge, x, y );
            if ( e.how == Battle::A_WAND ) { /* so much of its points is left */
                const Box b = _r->charges.ref.box().moved( x, y );
                skinDraw( c, Box{ b.x0, b.y0, b.x0 + ( b.x1 - b.x0 ) * std::min<int>( e.has, 30 ) / 30, b.y1 }.cut( c.box() ), _r->charges.ref, _r->charges.data, true, x, y );
            }
            put( _r->frame[item || t.school >= MIGHT_ ? MIGHT_ : t.school], x, y );
            put( _r->icon[i], x + ( item ? middle_( _r->icon[i], 0 ) : 0 ), y + ( item ? middle_( _r->icon[i], 1 ) : 0 ), _under == TABS + i && e.can ? 20 : 16 );
            put( _r->info[_under == INFO + i], x, y );
            price( s, sizeof s, _r->shown[_page * OPEN + i] );
            words( c, _fine, _r->cost.moved( x, y + 2 ), s, e.poor ? RED : BLACK );
            const Box in = _r->name.moved( x, y );
            char lines[160];
            rows( c, wrapped( _small, _r->line[i], in.x1 - in.x0, lines, sizeof lines ) * _small.height() <= in.y1 - in.y0 ? _small : _fine, in, _r->line[i], e.can || e.poor ? BLACK : FAINT );
        }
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
        if ( _under >= INDEX_ ) {
            const int was = _detail;
            if ( !turn( _tab, was / OPEN ) )
                return LEAVES;
            _under = -1;
            all();
            return STAYS;
        }
        if ( _under >= UP_ ) {
            const int k = _under & 1;
            SpellPage & a = _r->page[k];
            a.from = static_cast<int16_t>( std::clamp( a.from + ( _under >= DOWN_ ? 1 : -1 ), 0, a.over( _r->text, _large, _script ) ) );
            paint( _r->text.moved( k * _r->far, k * _r->down ) );
            return STAYS;
        }
        if ( _under >= CAST_ )
            return casts( _r->shown[_detail + _under - CAST_] );
        if ( _under >= INFO ) {
            if ( !detail( _page * OPEN + _under - INFO ) )
                return LEAVES;
            _under = -1;
            all();
            return STAYS;
        }
        if ( _under >= TABS )
            return casts( _r->shown[_page * OPEN + _under - TABS] );
        if ( _under == DONE )
            return LEAVES;
        if ( _under < CHAPTERS )
            return turn( _under, 0 ) ? all(), STAYS : LEAVES;
        return key( _under == BACK ? '<' : '>' );
    }
    Book::Click Book::casts( const int entry )
    {
        const Entry & e = _r->entry[entry];
        _chosen = e.spell;
        _how = e.how;
        return e.can ? CASTS : STAYS;
    }
    Book::Click Book::key( const uint8_t letter )
    {
        if ( letter == '\n' || letter == 27 )
            return LEAVES;
        if ( _detail >= 0 ) {
            const int to = _detail + ( letter == '<' ? -2 : letter == '>' ? 2 : 0 );
            if ( to == _detail || to < 0 || to >= _many )
                return STAYS;
            if ( !detail( to ) )
                return LEAVES;
            _under = -1;
            all();
            return STAYS;
        }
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
        read( _r->nameBack, "Spell_Name_Background" );
        read( _r->listBack, "Hero_List_Background" );
        _r->title_ = box( "Spell_Name" );
        _r->text = box( "description_text" );
        _r->shadeAt = box( "icon_silhouette" );
        _r->spellAt = box( "spell_frame" );
        _r->list = box( "Hero_List" );
        for ( int i = 0; i < SEATS_; ++i ) {
            snprintf( name, sizeof name, "hero_frame_%d", i + 1 );
            _r->seatAt[i] = box( name );
        }
        const char * const PLACE[BUTTONS] = { "close_button", "Next_Page", "Previous_Page", "last_spell_button", "Next_Spell_Button", "index_button", "last_hero_button", "next_hero_button" };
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
        read( _r->seat, "Hero_Frame" );
        _r->faceBy = box( "hero_portrait" );
        _r->wordBy = box( "hero_text" );
        const Box icon = box( "spell_icon" );
        _r->spellAt = _r->spellAt.moved( icon.x0, icon.y0 );
        _r->name = _r->name.moved( -icon.x0, -icon.y0 );
        for ( Part * a : { &_r->frame[0], &_r->frame[1], &_r->frame[2], &_r->frame[3], &_r->frame[4], &_r->frame[5], &_r->plate } ) {
            a->ref.x0 -= icon.x0, a->ref.x1 -= icon.x0;
            a->ref.y0 -= icon.y0, a->ref.y1 -= icon.y0;
        }
        for ( int i = 0; i < _all; ++i ) /* where the picture inside of its frame is */
            _r->at[i] = _r->at[i].moved( icon.x0, icon.y0 );
        bigFree( h );
        w.phrase( "level_x_spells.mage_guild", _r->words, sizeof _r->words );
        w.phrase( "cost.mage_guild", _r->cost, sizeof _r->cost );
        w.phrase( "no_knowledge.mage_guild", _r->nobody, sizeof _r->nobody );
        w.phrase( "hero_list.mage_guild", _r->heads, sizeof _r->heads );
        _town = town;
        _detail = -1;
        ok = ok && _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.12" ) && _large.open( p.store(), "font.prose_antique.16" ) && _script.open( p.store(), "font.script.14" ) && turn( 0 );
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
        for ( Part & a : _r->face )
            bigFree( a.data );
        _r->page.drop();
        for ( Part * const a : { &_r->pages, &_r->plate, &_r->nameBack, &_r->listBack, &_r->seat } )
            bigFree( a->data );
        bigFree( _r );
        _r = nullptr;
        for ( Font * const f : { &_font, &_small, &_large, &_script } )
            f->close();
    }
    /* the page about a spell; those of the town's guests and of its own who know it */
    bool GuildBook::detail( const int i )
    {
        const int spell = _r->spell[i];
        const Spell & s = _world->spell( spell );
        char * const help = static_cast<char *>( bigAlloc( 1600 ) );
        if ( !help )
            return false;
        char * const tale = help + 1000, * const who = help + 1400;
        told( _pack->store(), s, help, 900, tale, 400, who, 200, 35 );
        const size_t n = strlen( help );
        snprintf( help + n, 1000 - n, "\n\n%s: %d", _r->cost, s.cost );
        const bool ok = _r->page.read( *_pack, *_world, spell, 0, nullptr, s.name, help, tale, _r->text.x1 - _r->text.x0, _large, _script );
        bigFree( help );
        _detail = i;
        _r->heroes = _r->first = 0;
        for ( int k = 0; k < 2 * STACKS; ++k )
            if ( const Stack a = _world->stackOf( _town, k / STACKS, k % STACKS ); a.what != NONE && a.what & HERO && _world->knows( a.what & ~HERO, spell ) )
                _r->hero[_r->heroes++] = static_cast<uint16_t>( a.what & ~HERO );
        seats();
        return ok;
    }
    void GuildBook::seats()
    {
        const int spell = _r->spell[_detail];
        char row[200], none[2], more[2];
        told( _pack->store(), _world->spell( spell ), none, sizeof none, more, sizeof more, row, sizeof row, 35 );
        for ( int i = 0; i < SEATS_; ++i ) {
            bigFree( _r->face[i].data );
            _r->face[i] = {};
            _r->knows[i][0] = 0;
            if ( _r->first + i >= _r->heroes )
                continue;
            const int who = _r->hero[_r->first + i];
            const Hero & h = _world->hero( who );
            for ( int k = 0; k < TOWNS && !_r->face[i].data; ++k ) { /* a map may give it the face of another school */
                static const char * const FACE[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
                char name[48];
                snprintf( name, sizeof name, "layers.icons.hero.%s.52", FACE[( _world->schoolOf( who ) + k ) % TOWNS] );
                Head * const g = _pack->group( name, NUM, DEN );
                if ( g )
                    partRead( *_pack, _r->face[i], g, h.face );
                bigFree( g );
            }
            snprintf( _r->knows[i], sizeof _r->knows[i], "%s", row );
            _world->spelled( _r->knows[i], sizeof _r->knows[i], spell, _world->powerOf( who, spell ), h.name, h.man );
        }
        if ( !_r->heroes ) {
            snprintf( _r->knows[0], sizeof _r->knows[0], "%s", _r->nobody );
            replaced( _r->knows[0], sizeof _r->knows[0], "%spell_name", _world->spell( spell ).name );
        }
    }
    bool GuildBook::has( const int b ) const
    {
        switch ( b ) {
        case CLOSE: return true;
        case NEXT: return _detail < 0 && !_leaf;
        case LAST: return _detail < 0 && _leaf;
        case BEFORE: return _detail > 0;
        case AFTER: return _detail >= 0 && _detail + 1 < _all;
        case INDEX: return _detail >= 0;
        case HEROES_UP: return _detail >= 0 && _r->first > 0;
        case HEROES_DOWN: return _detail >= 0 && _r->first + SEATS_ < _r->heroes;
        default: return false;
        }
    }
    bool GuildBook::turn( const int leaf )
    {
        _leaf = leaf;
        _detail = -1;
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
        if ( _detail >= 0 ) {
            if ( !_r->page.icon.data || _r->page.rows < 3 || !_r->knows[0][0] || strchr( _r->knows[0], '%' ) )
                return "the page about a spell is not whole";
            for ( int i = 0; i < SEATS_ && _r->first + i < _r->heroes; ++i )
                if ( !_r->face[i].data )
                    return "a hero of the guild has no face";
            return nullptr;
        }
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
            if ( has( i ) && in( _r->button[i][0].ref.box(), x, y ) )
                return i;
        for ( int i = 0; i < _all && _detail < 0; ++i )
            if ( const Spell & s = _world->spell( _r->spell[i] ); ( s.level > 2 ) == _leaf && in( _r->frame[s.school].ref.box().moved( _r->at[i].x0, _r->at[i].y0 ), x, y ) )
                return SPELLS_ + i;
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
        const auto buttons = [&]() {
            for ( int i = 0; i < BUTTONS; ++i )
                if ( has( i ) )
                    put( _r->button[i][_under == i] );
        };
        if ( _detail >= 0 ) {
            const SpellPage & a = _r->page;
            put( a.shade, _r->shadeAt.x0 - a.shade.ref.x0, _r->shadeAt.y0 - a.shade.ref.y0 );
            put( _r->nameBack );
            words( c, _large, _r->title_, a.name, BLACK );
            put( _r->frame[a.frame], _r->spellAt.x0, _r->spellAt.y0 );
            put( a.icon, _r->spellAt.x0, _r->spellAt.y0 );
            a.draw( c, _r->text, _large, _script );
            put( _r->listBack );
            words( c, _large, _r->list, _r->heads, BLACK );
            for ( int i = 0; i < SEATS_; ++i ) {
                const int x = _r->seatAt[i].x0, y = _r->seatAt[i].y0;
                if ( _r->face[i].data ) {
                    put( _r->face[i], x + _r->faceBy.x0 - _r->face[i].ref.x0, y + _r->faceBy.y0 - _r->face[i].ref.y0 );
                    put( _r->seat, x, y );
                }
                if ( _r->knows[i][0] ) {
                    const Box b = _r->wordBy.moved( x, y );
                    char s[200];
                    const char * p = s;
                    for ( int k = 0, n = wrapped( _small, _r->knows[i], b.x1 - b.x0, s, sizeof s ); k < n; ++k, p += strlen( p ) + 1 )
                        _small.draw( c, b.x0, b.y0 + k * _small.height(), p, BLACK, LIGHT );
                }
            }
            return buttons();
        }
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
            skinDraw( c, c.box(), _r->icon[i].ref, _r->icon[i].data, true, x, y, _under == SPELLS_ + i ? 20 : 16 );
            rows( c, _small, _r->name.moved( x, y ), s.name, BLACK );
        }
        buttons();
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
            if ( i >= SPELLS_ && was != _under && _detail < 0 )
                paint( _r->frame[_world->spell( _r->spell[i - SPELLS_] ).school].ref.box().moved( _r->at[i - SPELLS_].x0, _r->at[i - SPELLS_].y0 ) );
            else if ( i >= 0 && i < SPELLS_ && was != _under )
                paint( _r->button[i][0].ref.box().with( _r->button[i][1].ref.box() ) );
    }
    bool GuildBook::click( const int x, const int y )
    {
        point( x, y );
        if ( _under < 0 )
            return true;
        const int is = _under;
        if ( is >= SPELLS_ || is == BEFORE || is == AFTER ) {
            if ( !detail( is >= SPELLS_ ? is - SPELLS_ : _detail + ( is == AFTER ? 1 : -1 ) ) )
                return false;
        }
        else if ( is == INDEX ) {
            if ( !turn( _leaf ) )
                return false;
        }
        else if ( is == HEROES_UP || is == HEROES_DOWN ) {
            _r->first += is == HEROES_DOWN ? 1 : -1;
            seats();
        }
        else
            return key( is == CLOSE ? 27 : is == NEXT ? '>' : '<' );
        _under = -1;
        all();
        return true;
    }
    bool GuildBook::key( const uint8_t letter )
    {
        if ( letter == '\n' || letter == 27 )
            return false;
        if ( _detail >= 0 ) {
            const int to = _detail + ( letter == '<' ? -1 : letter == '>' ? 1 : 0 );
            if ( to != _detail && to >= 0 && to < _all ) {
                if ( !detail( to ) )
                    return false;
                _under = -1;
                all();
            }
            return true;
        }
        if ( letter != ( _leaf ? '<' : '>' ) )
            return true;
        if ( !turn( !_leaf ) )
            return false;
        _under = -1;
        all();
        return true;
    }
    void Book::hint( const int x, const int y, const bool held, char * const text, const uint32_t room ) const
    {
        static const char * const NAME[TABS] = { "damage_button", "curse_button", "blessings_button", "summoning_button", "combat_button", "adventure_button", "life_button", "order_button", "death_button", "chaos_button", "nature_button", "all_button", "items_button", "last_spell_button", "next_spell_button", "close_button" };
        const auto tell = [&]( const char * const item ) { _world->advice( "spellbook", item, held, text, room ); };
        text[0] = 0;
        const int is = at( x, y );
        if ( is < 0 )
            return;
        if ( is < TABS )
            return tell( NAME[is] );
        if ( is == INDEX_ )
            return tell( "index_button" );
        const bool casts = is >= CAST_ && is < CAST_ + 2;
        if ( is >= INFO && is < INFO + OPEN )
            return tell( "information" );
        const int i = casts ? _detail + is - CAST_ : is >= TABS && is < TABS + OPEN ? _page * OPEN + is - TABS : -1;
        if ( i < 0 || i >= _many )
            return;
        tell( "cast_spell" );
        replaced( text, room, "%spell_name", _world->spell( _r->entry[_r->shown[i]].spell ).name );
    }
    void GuildBook::hint( const int x, const int y, const bool held, char * const text, const uint32_t room ) const
    {
        static const char * const NAME[BUTTONS] = { "close", "next", "previous", "previous", "next", "back_to_index", nullptr, nullptr };
        text[0] = 0;
        const int is = under( x, y );
        if ( is >= SPELLS_ )
            snprintf( text, room, "%s", _world->spell( _r->spell[is - SPELLS_] ).name );
        else if ( is >= 0 && NAME[is] )
            _world->advice( is == CLOSE || is == INDEX ? "mage_guild" : "shared", NAME[is], held, text, room );
    }
}
