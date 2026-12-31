/*
 * pico-heroes - see h4.h: the windows of a town: what is built, who is hired, how a group is divided. Each is a file of layers for
 * 800 x 600, 4/5 as large here; where a layer has no picture it says where a text or a button is.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "figure.h"
#include "table.h"
#include "battle.h"
#include "sheet.h"
#include "skills.h"

#include <algorithm>
#include <cstdarg>
#include <new>

namespace h4
{
    namespace
    {
        constexpr int NUM = 4, DEN = 5;
        constexpr uint16_t BLACK = 0x0020, LIGHT = 0xCE59, WHITE = 0xFFFF;
        const char *const LIST = "layers.dialog.buy_building", *const ONE = "layers.dialog.buy_building_detail", *const ALL = "layers.dialog.castle_screen", *const RECRUIT = "layers.dialog.recruit",
                          *const CALLS = "layers.dialog.creature_portal", *const TAVERN_ = "layers.dialog.hire_hero", *const HALVES = "layers.dialog.split_creatures", *const BOX = "layers.dialog.generic", *const TRADING = "layers.dialog.marketplace", *const RIDDLE = "layers.dialog.puzzle", *const SHARE = "layers.dialog.kindom_trade", *const PENNONS = "layers.icons.flags.55", *const HEAPS = "layers.icons.materials.64";
        const char *const OK = "layers.button.ok", *const CLOSE = "layers.button.close", *const CANCEL = "layers.button.cancel", *const BUY = "layers.button.buy", *const EVERY = "layers.button.max",
                          *const CHECK = "layers.button.checkbox", *const SCROLL = "layers.control.horizontal_scroll", *const COINS = "layers.icons.materials.32", *const FACES = "layers.icons.creatures.82",
                          *const SMALL = "layers.icons.creatures.52", *const GIFTS = "layers.icons.skills.creature.52", *const RINGS = "layers.icons.creature_rings", *const MODEL = "layers.control.creature_model.%s";
        const char * const TYPES[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" };
        const char * const MATERIAL_[MATERIALS] = { "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems" };
        const char * const TRADE[World::TRADES_] = { "knight", "priest", "lord", "mage", "death_knight", "necromancer", "thief", "sorcerer", "archer", "druid", "barbarian" };
        const char * const AVAILABLE[MATERIALS] = { "available_gold", "available_wood", "available_ore", "available_crystal", "available_sulfur", "available_mercury", "available_gems" };
        const struct
        {
            const char *layer, *window, *item;
        } VALUE[] = { { "damage", "shared", "damage" },           { "hit_points", "shared", "hit_points" },         { "melee_attack", "army_screen", "melee_attack" },
                      { "melee_defense", "army_screen", "melee_defense" }, { "ranged_attack", "army_screen", "ranged_attack" }, { "ranged_defense", "army_screen", "ranged_defense" },
                      { "shots", "shared", "shots" },             { "speed", "shared", "speed" },                   { "movement", "shared", "movement" } };
        /* what heroes of the tavern know: the pictures' files and names */
        const char * const KNOWS[World::TRADES_][3] = { { "tactics|Tactics", "tactics|Defense", nullptr }, { "life|Life", "life|Healing", nullptr },         { "nobility|Nobility", "nobility|Estates", nullptr },
                                                        { "order|Order", "order|Enchantment", nullptr },   { "tactics|Tactics", "tactics|Offense", nullptr }, { "death|Death", "death|Black", nullptr },
                                                        { "scouting|Scouting", "scouting|Stealth", nullptr }, { "chaos|Chaos", "chaos|Conjuration", nullptr }, { "combat|Combat", "combat|Archery", nullptr },
                                                        { "nature|Nature", "nature|Herbalism", nullptr },  { "combat|Combat", "combat|Toughness", "combat|Resistance" } };
        /* the places of the list, four in a row; one building stands for those that follow it. The first three rows are the same in all towns */
        constexpr uint8_t NO_ = 255;
        const uint8_t COMMON[12] = { VILLAGE_HALL, FORT, TAVERN, SMITHY, DWELLING, DWELLING + 2, DWELLING + 4, DWELLING + 6, DWELLING + 1, DWELLING + 3, DWELLING + 5, DWELLING + 7 };
        const uint8_t OWN[TOWNS][8] = { { GUILD, LIBRARY, LIBRARY + 1, STABLES, CARAVAN, SHIPYARD, ABBEY, SEMINARY },
                                        { GUILD, LIBRARY, LIBRARY + 1, NO_, CARAVAN, SHIPYARD, TREASURY, UNIVERSITY },
                                        { GUILD, LIBRARY, LIBRARY + 1, AMPLIFIER, CARAVAN, SHIPYARD, TRANSFORMER, NO_ },
                                        { GUILD, LIBRARY, LIBRARY + 1, VORTEX, CARAVAN, SHIPYARD, ACADEMY, GROUNDS_OF_TRAINING },
                                        { GUILD, LIBRARY, LIBRARY + 1, PORTAL, CARAVAN, SHIPYARD, RAINBOW, GROVE },
                                        { GROUNDS_OF_TRAINING, ARENA_OF_HONOR, DAMPENER, PENS, CARAVAN, SHIPYARD, NO_, NO_ } };
        int lastOf( const int b ) /* of what stands in one place, one after the other */
        {
            return b == VILLAGE_HALL ? int( CITY_HALL ) : b == FORT ? int( CASTLE ) : b == GUILD ? GUILD + 4 : b;
        }

        uint32_t hashed( const char * const s, const uint32_t from = 2166136261u )
        {
            return Store::hash( s, static_cast<uint32_t>( strlen( s ) ), from );
        }
        bool in( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1;
        }
        void change( char * const s, const size_t room, const char * const what, const char * const by )
        {
            for ( char * p = s; ( p = strstr( p, what ) ) != nullptr; ) {
                char rest[128];
                snprintf( rest, sizeof rest, "%s", p + strlen( what ) );
                const size_t at = static_cast<size_t>( p - s );
                const int n = snprintf( p, room - at, "%s%s", by, rest );
                p += n < 0 ? 0 : std::min( strlen( by ), strlen( p ) );
            }
        }
    }

    bool Deal::prepare( Pack & p )
    {
        bool ok = true;
        const auto group = [&]( const char * const g ) {
            Head * const h = p.group( g, NUM, DEN );
            ok = ok && h;
            bigFree( h );
            h3::alive();
        };
        for ( const char * const g : { LIST, ONE, ALL, RECRUIT, CALLS, TAVERN_, HALVES, BOX, OK, CLOSE, CANCEL, BUY, EVERY, CHECK, SCROLL, COINS, FACES, SMALL, GIFTS, RINGS, TRADING, RIDDLE, HEAPS, SHARE, PENNONS } )
            group( g );
        char name[64];
        for ( const char * const t : TYPES ) {
            snprintf( name, sizeof name, "layers.town.%s.thumbnails", t );
            group( name );
            snprintf( name, sizeof name, "layers.icons.hero.%s.82", t );
            group( name );
            snprintf( name, sizeof name, "layers.icons.hero.%s.52", t );
            group( name );
        }
        for ( const char * const t : { "tactics", "life", "nobility", "order", "death", "scouting", "chaos", "combat", "nature" } ) {
            snprintf( name, sizeof name, "layers.icons.skills.%s.52", t );
            group( name );
        }
        return p.sync() && ok;
    }

    /* a few pixels of what is in the windows, for the palette of the town */
    void Deal::count( Pack & p, const int type, uint16_t * const canvas )
    {
        const auto group = [&]( const char * const g, const int by, const uint32_t weight, const int num = NUM, const int den = DEN ) {
            Head * const h = p.group( g, num, den );
            for ( int i = 0; h && i < h->refs; i += by ) {
                const Ref & r = h->ref()[i];
                uint8_t * const data = r.bytes ? static_cast<uint8_t *>( bigAlloc( r.bytes + 4 ) ) : nullptr;
                if ( data && p.read( r.at, data, r.bytes ) ) {
                    const Canvas c{ canvas, r.x0, r.y0, std::min( r.x1 - r.x0, 128 ), std::min( r.y1 - r.y0, 64 ) };
                    memset( canvas, 0, c.w * c.h * sizeof *canvas );
                    skinDraw( c, c.box(), r, data, true, 0, 0 );
                    for ( int k = 0; k < c.w * c.h; k += 5 )
                        if ( const uint16_t v = canvas[k] )
                            h3::paletteCount( ( v >> 11 ) << 3, ( v >> 5 & 63 ) << 2, ( v & 31 ) << 3, weight );
                }
                bigFree( data );
            }
            bigFree( h );
            h3::alive();
        };
        char name[64];
        group( LIST, 1, 3 );
        group( BUY, 1, 2 );
        group( FACES, 7, 1 );
        snprintf( name, sizeof name, "layers.town.%s.thumbnails", TYPES[type] );
        group( name, 3, 1 );
        snprintf( name, sizeof name, MODEL, TYPES[type] );
        group( name, 1, 1, 35, GROUND_DEN );
    }

    bool Deal::open( Pack & p, World & w, const int town, const Kind k, const int what, View * const gives )
    {
        close();
        _gives = gives;
        _pack = &p;
        _world = &w;
        _town = town;
        _what = what;
        _from = k;
        _all = true;
        _r = static_cast<Room *>( h3::roomAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a window";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof( Room ) );
        if ( void * const live = bigAlloc( sizeof( Figures ) ) )
            _r->figures = new ( live ) Figures{};
        const char * const why = lastError;
        lastError = nullptr;
        _kind = k;
        const struct
        {
            const char * key;
            char * to;
            uint32_t room;
        } words[] = { { "recruit_creatures.recruit", _r->recruit, sizeof _r->recruit }, { "total_cost.recruit", _r->total, sizeof _r->total },       { "available.recruit", _r->available, sizeof _r->available },
                      { "recruit.recruit", _r->hired, sizeof _r->hired },               { "town_hall.title", _r->title, sizeof _r->title },         { "buy_building.title", _r->purchase, sizeof _r->purchase },
                      { "tavern_male.text", _r->male, sizeof _r->male },                { "tavern_female.text", _r->female, sizeof _r->female },    { "weekly_growth.castle_window", _r->growth, sizeof _r->growth },
                      { "tavern.misc", _r->requires_, sizeof _r->requires_ },        { k == PUZZLE ? "puzzle_title.misc" : k == GIVE ? "title.kingdom_trade" : what == 2 ? "trading_post.misc" : "market_place.misc", _r->heading, sizeof _r->heading },
                      { k == PUZZLE ? "puzzle_intro.misc" : k == GIVE ? "description.kingdom_trade" : "market_place_intro.misc", _r->intro, sizeof _r->intro }, { k == GIVE ? "allies.kingdom_trade" : "not_applicable.misc", _r->no, sizeof _r->no }, { "puzzle_visit.misc", _r->told, sizeof _r->told } };
        for ( Table t( p.store(), "strings.text" ); t.row(); ) {
            for ( const auto & s : words )
                if ( t.cell( 0 ).is( s.key ) )
                    copy( s.to, s.room, t.cell( 1 ) );
            for ( int i = 0; i < World::TRADES_; ++i )
                if ( t.cell( 0 ).is( TRADE[i] ) )
                    copy( _r->trade[i], sizeof _r->trade[i], t.cell( 1 ) );
        }
        if ( k == HERO_ )
            w.offers( town, _man, _r->offer );
        bool ok = _font.open( p.store(), "font.prose_antique.14" ) && _small.open( p.store(), "font.prose_antique.10" );
        if ( k == SPLIT )
            ok = ok && frameRead( p, _frame, BOX );
        if ( ok )
            lay();
        if ( !ok || lastError ) {
            const char * const now = lastError;
            _gives = nullptr; /* the grounds stay given: open() is called again after View::yield() */
            close();
            lastError = now ? now : "a window's pictures cannot be read";
            return false;
        }
        lastError = why;
        return true;
    }

    void Deal::close()
    {
        for ( int i = 0; _r && i < _parts; ++i )
            bigFree( _r->part[i].data );
        if ( _r && _r->figures )
            _r->figures->close();
        if ( _r )
            bigFree( _r->figures );
        bigFree( _r );
        bigFree( _head );
        frameDrop( _frame );
        _font.close();
        _small.close();
        if ( _gives )
            _gives->regain();
        _gives = nullptr;
        _r = nullptr;
        _head = nullptr;
        _pack = nullptr;
        _world = nullptr;
        _kind = NONE_;
        _group = nullptr;
        _n = _most = _over = _parts = _items = _spots = _letters = _told = 0;
        _man = 1;
        _trade = _for = -1;
        _box = _bar = {};
    }

    /* ---- what the window is put together of ---- */
    const Part * Deal::part( const char * const group, const uint32_t name, const int num )
    {
        const uint32_t id = ( hashed( group ) ^ name * 31u ) + static_cast<uint32_t>( num );
        for ( int i = 0; i < _parts; ++i )
            if ( _r->id[i] == id )
                return _r->part + i;
        if ( _parts == PARTS ) { /* those of an earlier state of the window go */
            return nullptr;
        }
        Head * const h = _group == group ? _head : ( num ? _pack->group( group, num, GROUND_DEN ) : _pack->group( group, NUM, DEN ) );
        Part & to = _r->part[_parts];
        const bool is = h && partRead( *_pack, to, h, name );
        if ( !is ) {
            if ( !lastError )
                lastError = "a window's pictures cannot be read";
        }
        else
            _r->id[_parts++] = id;
        if ( _group != group )
            bigFree( h );
        return _parts && _r->id[_parts - 1] == id ? &to : nullptr;
    }
    const Part * Deal::part( const char * const group, const char * const name )
    {
        return part( group, hashed( name ) );
    }
    Box Deal::at( const char * const layer ) const
    {
        const uint32_t name = hashed( layer );
        for ( int i = 0; _head && i < _head->refs; ++i )
            if ( _head->ref()[i].name == name )
                return _head->ref()[i].box().moved( _box.x0, _box.y0 );
        return {};
    }
    void Deal::put( const Part * const p, const int x, const int y, const Box & clip ) /* x, y: where the layer's 0, 0 is */
    {
        if ( !p || !p->data || _items == ITEMS )
            return;
        Item & i = _r->item[_items++];
        i = {};
        i.part = p;
        i.x = static_cast<int16_t>( x );
        i.y = static_cast<int16_t>( y );
        i.box = p->ref.box().moved( x, y ).cut( clip );
    }
    void Deal::own( const char * const layer, const int dx, const int dy )
    {
        put( part( _group, layer ), _box.x0 + dx, _box.y0 + dy );
    }
    void Deal::middle( const Part * const p, const Box & b )
    {
        if ( p )
            put( p, ( b.x0 + b.x1 - p->ref.x0 - p->ref.x1 ) / 2, ( b.y0 + b.y1 - p->ref.y0 - p->ref.y1 ) / 2 );
    }
    /* a creature as it lives, on the ground of its town; its face where there is no room for that */
    void Deal::lives( const int i, const uint16_t who, const Box & in )
    {
        const Creature & c = _world->creature( who );
        char model[64];
        snprintf( model, sizeof model, MODEL, TYPES[c.alignment % TOWNS] );
        if ( const Part * const p = part( model, hashed( c.alignment == 1 ? "Layer 1" : "background" ) /* so the order's file has it */, groundNum( in ) ) )
            put( p, ( in.x0 + in.x1 - p->ref.x0 - p->ref.x1 ) / 2, ( in.y0 + in.y1 - p->ref.y0 - p->ref.y1 ) / 2, in );
        _world->called( model, sizeof model, who );
        if ( !_r->figures || !_r->figures->set( i, model, in ) )
            middle( part( FACES, c.word ), in );
        else if ( _items < ITEMS ) {
            Item & to = _r->item[_items++];
            to = {};
            to.box = in;
            to.letters = FIGURE;
            to.font = static_cast<uint8_t>( i );
        }
    }
    bool Deal::step( const uint32_t ms, Box & changed )
    {
        return _r && _r->figures && _r->figures->step( ms, changed );
    }
    void Deal::words( const Box & b, const char * const s, const uint16_t colour, const int font, const bool left )
    {
        const size_t n = strlen( s ) + 1;
        if ( !*s || b.empty() || _items == ITEMS || _letters + n > LETTERS )
            return;
        const Font * f = font ? &_font : &_small;
        if ( f->width( s ) > b.x1 - b.x0 )
            f = &_small;
        const int w = f->width( s );
        Item & i = _r->item[_items++];
        i = {};
        memcpy( _r->letters + _letters, s, n );
        i.letters = static_cast<uint16_t>( _letters );
        _letters += static_cast<int>( n );
        i.x = static_cast<int16_t>( left ? b.x0 : ( b.x0 + b.x1 - w ) / 2 );
        i.y = static_cast<int16_t>( ( b.y0 + b.y1 - f->height() ) / 2 );
        i.box = { i.x - 1, i.y - 1, i.x + w + 2, i.y + f->height() + 2 };
        i.colour = colour;
        i.font = f == &_font;
    }
    void Deal::lines( const Box & b, const char * const s, const uint16_t colour )
    {
        char rows[700];
        const Font * f = &_font;
        int n = wrapped( *f, s, b.x1 - b.x0, rows, sizeof rows );
        if ( n * f->height() > b.y1 - b.y0 ) {
            f = &_small;
            n = wrapped( *f, s, b.x1 - b.x0, rows, sizeof rows );
        }
        const int high = f->height(), y = b.y0 + std::max( 0, b.y1 - b.y0 - n * high ) / 2;
        const char * p = rows;
        for ( int i = 0; i < n && ( i + 1 ) * high <= b.y1 - b.y0 + high / 2; ++i, p += strlen( p ) + 1 )
            words( { b.x0, y + i * high, b.x1, y + ( i + 1 ) * high }, p, colour, f == &_font );
    }
    void Deal::number( const char * const layer, const int32_t n )
    {
        char s[16];
        const Box b = at( layer );
        shorten( n, _font, b.x1 - b.x0, s, sizeof s );
        words( b, s );
    }
    void Deal::button( const int id, const char * const group, const char * const layer, const bool dead )
    {
        if ( _spots == SPOTS )
            return;
        Spot_ & s = _r->spot[_spots++];
        s = {};
        s.is = part( group, "released" );
        s.lit = part( group, "highlighted" );
        s.off = part( group, "disabled" );
        const Box b = at( layer );
        const int w = s.is ? s.is->ref.x1 : 0, h = s.is ? s.is->ref.y1 : 0;
        s.box = { b.x0, b.y0, b.x0 + w, b.y0 + h };
        s.id = static_cast<uint8_t>( id );
        s.dead = dead;
    }
    void Deal::tells( const Box & b, const char * const window, const char * const item, const int material )
    {
        if ( _told < TOLD && !b.empty() )
            _r->told_[_told++] = { b, window, item, 0, static_cast<uint16_t>( material ), 0 };
    }
    void Deal::gives( const Box & b, const uint32_t gift, const uint16_t what, const uint8_t well )
    {
        if ( _told < TOLD && !b.empty() )
            _r->told_[_told++] = { b, nullptr, nullptr, gift, what, well };
    }
    /* the picture of a number between its arrows */
    void Deal::bar( const char * const layer )
    {
        const Part *const up = part( SCROLL, "up_released" ), *const down = part( SCROLL, "down_released" ), *const back = part( SCROLL, "background" ), *const thumb = part( SCROLL, "thumb" );
        const Box b = at( layer );
        if ( !up || !down || !back || !thumb || b.empty() )
            return;
        const int left = b.x0 + up->ref.x1, right = b.x1 - ( down->ref.x1 - down->ref.x0 ), by = std::max( 8, back->ref.x1 - back->ref.x0 - 4 );
        for ( int x = left - 2; x < right; x += by )
            put( back, std::min( x, right + 2 - ( back->ref.x1 - back->ref.x0 ) ) - back->ref.x0, b.y0 );
        put( up, b.x0, b.y0 );
        put( down, right - down->ref.x0, b.y0 );
        const int w = thumb->ref.x1 - thumb->ref.x0;
        _bar = { left, b.y0, right, b.y0 + back->ref.y1 };
        put( thumb, left + ( _most ? ( right - left - w ) * _n / _most : 0 ) - thumb->ref.x0, b.y0 );
        for ( const int id : { LESS, MORE, BAR } )
            if ( _spots < SPOTS ) {
                Spot_ & s = _r->spot[_spots++];
                s = {};
                s.id = static_cast<uint8_t>( id );
                s.box = id == LESS ? Box{ b.x0, b.y0, left, _bar.y1 } : id == MORE ? Box{ right, b.y0, b.x1, _bar.y1 } : _bar;
                s.dead = !_most;
            }
    }
    int Deal::fromBar( const int x ) const
    {
        const int half = 11, wide = std::max( 1, _bar.x1 - _bar.x0 - 2 * half );
        return std::clamp( ( ( x - _bar.x0 - half ) * _most + wide / 2 ) / wide, 0, _most );
    }
    void Deal::purse( const char * const ( &names )[7] )
    {
        for ( int k = 0; k < MATERIALS; ++k ) {
            number( names[k], _world->funds[_world->me][k] );
            const Box b = at( names[k] ), icon = at( MATERIAL_[k] );
            tells( icon.empty() ? Box{ b.x0, b.y0 - 26, b.x1, b.y1 } : b.with( icon ), "shared", MATERIAL_[k] );
        }
    }
    /* the materials it costs in so many places, whose layers are icon and text with a number */
    void Deal::cost( const uint16_t * const cost, const int n, const char * const icon, const char * const text, const int places )
    {
        int used = 0;
        for ( int k = 0; k < MATERIALS; ++k )
            used += cost[k] != 0;
        int i = used == 1 && places >= 3 ? 1 : 0; /* one alone stands in the middle */
        for ( int k = 0; k < MATERIALS && i < places; ++k ) {
            if ( !cost[k] )
                continue;
            char where[40], number_[24];
            ++i;
            snprintf( where, sizeof where, icon, i );
            middle( part( COINS, MATERIAL_[k] ), at( where ) );
            const Box icon_ = at( where );
            snprintf( where, sizeof where, text, i );
            if ( _kind == HIRE )
                tells( icon_.with( at( where ) ), "creature_purchase", *icon == 'i' ? "unit_cost" : "total_cost", k );
            else
                tells( icon_.with( at( where ) ), "material_display", MATERIAL_[k] );
            snprintf( number_, sizeof number_, "%ld", static_cast<long>( cost[k] ) * n );
            words( at( where ), number_, _world->funds[_world->me][k] < static_cast<int32_t>( cost[k] ) * std::max( n, 1 ) ? 0xA800 : BLACK );
        }
    }

    /* ---- the windows ---- */
    void Deal::lay()
    {
        const char * const group = _kind == HALL ? LIST : _kind == STRUCTURE ? ONE : _kind == WALLS ? ALL : _kind == HERO_ ? TAVERN_ : _kind == SPLIT ? HALVES : _kind == MARKET ? TRADING : _kind == GIVE ? SHARE : _kind == PUZZLE ? RIDDLE : _what == SUMMONED ? CALLS : RECRUIT;
        _items = _spots = _letters = _told = 0; /* nothing of it stays when the memory ends */
        _bar = {};
        if ( group != _group || _parts > PARTS - 40 ) {
            for ( int i = 0; i < _parts; ++i )
                bigFree( _r->part[i].data );
            _parts = 0;
            bigFree( _head );
            _group = group;
            _head = _pack->group( group, NUM, DEN );
            if ( !_head ) {
                lastError = lastError ? lastError : "a window's layers cannot be read";
                _group = nullptr;
                return;
            }
        }
        /* the whole of it in the middle of the screen */
        Box all{};
        for ( int i = 0; i < _head->refs; ++i )
            all = all.with( _head->ref()[i].box() );
        if ( _kind == SPLIT )
            all = { 0, 0, all.x1 + 12, all.y1 };
        const int w = std::min( all.x1, SHOW_W ), h = std::min( all.y1, SHOW_H );
        _box = Box{ 0, 0, w, h }.moved( ( SHOW_W - w ) / 2, ( SHOW_H - h ) / 2 );
        switch ( _kind ) {
        case HALL:
            hall();
            break;
        case STRUCTURE:
            structure();
            break;
        case WALLS:
            walls();
            break;
        case HIRE:
            hire();
            break;
        case HERO_:
            hero();
            break;
        case MARKET:
            market();
            break;
        case GIVE:
            give();
            break;
        case PUZZLE:
            puzzle();
            break;
        default:
            split();
        }
        h3::alive();
    }

    void Deal::hall()
    {
        own( "background" );
        const Town & t = _world->town( _town );
        words( at( "title" ), _r->title, BLACK, 1 );
        char group[48];
        snprintf( group, sizeof group, "layers.town.%s.thumbnails", TYPES[t.type] );
        /* the names of all at once */
        char name[20][32] = {};
        int is[20];
        for ( int i = 0; i < 20; ++i ) {
            is[i] = -1;
            const int first = i < 12 ? COMMON[i] : OWN[t.type][i - 12];
            if ( first == NO_ )
                continue;
            is[i] = first;
            while ( is[i] < lastOf( first ) && t.built >> is[i] & 1 )
                ++is[i];
        }
        {
            Table b( _pack->store(), "table.buildings" );
            b.row();
            for ( int type = -1; b.row(); )
                if ( !b.cell( 0 ).n && b.cell( 1 ).n )
                    ++type;
                else if ( type == t.type )
                    for ( int i = 0; i < 20; ++i )
                        if ( const char * const w = World::wordOf( t.type, is[i] ); w && b.cell( 0 ).is( w ) )
                            copy( name[i], sizeof name[i], b.cell( 1 ) );
        }
        const Box row = at( "row 1" ), row2 = at( "row 2" ), cell = at( "frame" );
        for ( int i = 0; i < 20; ++i ) {
            if ( is[i] < 0 )
                continue;
            const int dx = i % 4 * ( row.x1 - row.x0 ) / 4, dy = i / 4 * ( row2.y0 - row.y0 );
            const May may = _world->may( _town, is[i] );
            put( part( group, World::wordOf( t.type, is[i] ) ), at( "thumbnail" ).x0 + dx, at( "thumbnail" ).y0 + dy );
            own( may == BUILT ? "gold bar" : may == MAY ? "green bar" : may == NEVER ? "gray bar" : "red bar", dx, dy );
            own( "frame", dx, dy );
            if ( may != BUILT && may != MAY && may != NEVER )
                own( "cannot build", dx, dy );
            words( at( "building_text" ).moved( dx, dy ), name[i], BLACK, 1 );
            if ( _spots < SPOTS ) {
                Spot_ & s = _r->spot[_spots++];
                s = {};
                s.box = cell.with( at( "gold bar" ) ).moved( dx, dy );
                s.id = static_cast<uint8_t>( CELL + i );
            }
        }
        for ( const char * const m : MATERIAL_ )
            own( m );
        purse( { "gold_number", "wood_number", "ore_number", "crystal_number", "sulfur_number", "mercury_number", "gems_number" } );
        button( NO, OK, "ok_button", false );
    }

    void Deal::structure()
    {
        own( "background" );
        const Town & t = _world->town( _town );
        char name[40], help[360], needs[300], group[48];
        words( at( "title" ), _r->purchase, BLACK, 1 );
        snprintf( group, sizeof group, "layers.town.%s.thumbnails", TYPES[t.type] );
        put( part( group, World::wordOf( t.type, _what ) ), at( "thumbnail" ).x0, at( "thumbnail" ).y0 );
        _world->titleOf( t.type, _what, name, sizeof name, help, sizeof help );
        words( at( "structure_name" ), name, BLACK, 1 );
        lines( at( "description" ), help );
        const May may = _world->may( _town, _what );
        const char * const key = may == BUILT ? "built_building.dialog" : may == NEVER ? "disabled_building.dialog" : may == TODAY ? "already_built_for_day.dialog" : may == POOR ? "not_enough_resources_to_build.dialog"
                                 : may == FOREIGN ? "town.buy_building_not_owner"
                                                  : nullptr;
        if ( key ) {
            _world->phrase( key, needs, sizeof needs );
            change( needs, sizeof needs, "%building", name );
        }
        else
            _world->needs( _town, _what, needs, sizeof needs );
        lines( at( "requirements" ), needs );
        /* three in the upper row, four in the lower */
        const uint16_t * const cost_ = _world->costOf( t.type, _what );
        cost( cost_, 1, "resource_%d", "resource_%d_text", 7 );
        if ( may != BUILT ) /* what is built has no button of a purchase at all in the original, only its cross */
            button( YES, BUY, "buy_button", may != MAY );
        button( NO, CANCEL, "cancel_button", false );
    }

    /* what is peculiar to creatures: the hashes of its pictures. The words of the game's table say it in another way in each language */
    void Deal::gifts( const uint16_t * const who, const int n, uint32_t ( *const gift )[4] ) const
    {
        memset( gift, 0, n * sizeof *gift );
        for ( int i = 0; i < n; ++i )
            giftsOf( _world->creature( who[i] ), gift[i], 4 );
    }

    void Deal::walls()
    {
        own( "background" );
        own( "resource_layer" );
        /* those that are built one after the other, grey places up to five, and the portal's in the sixth */
        constexpr int PLACES = 5;
        const bool calls = _world->livesIn( _town, SUMMONED ) >= 0;
        const int places = PLACES + calls;
        int home[PLACES + 1], n = 0;
        uint16_t who[PLACES + 1];
        for ( int d = 0; d < DWELLINGS && n < PLACES; ++d )
            if ( const int c = _world->livesIn( _town, d ); c >= 0 )
                who[n] = static_cast<uint16_t>( c ), home[n++] = d;
        const int own_ = n;
        if ( calls )
            who[n] = static_cast<uint16_t>( _world->livesIn( _town, SUMMONED ) ), home[n++] = SUMMONED;
        uint32_t gift[PLACES + 1][4];
        gifts( who, n, gift );
        const Box first = at( "monster_1" );
        char s[48];
        for ( int place = 0; place < places; ++place ) {
            snprintf( s, sizeof s, place < 3 ? "monster_%d" : "monster_%d_of_%d", place + 1, places );
            const Box pane = at( s );
            const int dx = pane.x0 - first.x0, dy = pane.y0 - first.y0, i = place < PLACES ? place : own_;
            if ( place >= own_ && place < PLACES ) {
                own( "blank_background", dx, dy );
                continue;
            }
            const Creature & c = _world->creature( who[i] );
            own( "creature_background", dx, dy );
            for ( const char * const l : { "damage", "hit_points", "melee_attack", "melee_defense", "ranged_attack", "ranged_defense", "shots", "speed", "movement" } )
                own( l, dx, dy );
            lives( i, who[i], at( "animation" ).moved( dx, dy ) );
            gives( at( "animation" ).with( at( "creature_name" ) ).moved( dx, dy ), 0, who[i] );
            for ( const auto & l : VALUE ) {
                snprintf( s, sizeof s, "%s_text", l.layer );
                tells( at( l.layer ).with( at( s ) ).moved( dx, dy ), l.window, l.item );
            }
            const auto text = [&]( const char * const where, const char * const what ) { words( at( where ).moved( dx, dy ), what ); };
            const auto value = [&]( const char * const where, const int v ) {
                snprintf( s, sizeof s, "%d", v );
                text( where, s );
            };
            const int waits = _world->waiting( _town, home[i] );
            snprintf( s, sizeof s, "%d %s", waits, waits == 1 && c.one[0] ? c.one : c.name );
            text( "creature_name", s );
            char g[32], v[12];
            snprintf( g, sizeof g, "%s", _r->growth );
            snprintf( v, sizeof v, "%d", _world->growth( _town, home[i] ) );
            change( g, sizeof g, "%number", v );
            text( "creature_growth", g );
            snprintf( s, sizeof s, c.least == c.most ? "%d" : "%d-%d", c.least, c.most );
            text( "damage_text", s );
            value( "hit_points_text", c.health );
            const uint64_t can = abilities( c.word );
            value( "melee_attack_text", can >> SHOOTS & 1 && !( can >> HAND_TO_HAND & 1 ) ? c.attack / 2 : c.attack );
            value( "ranged_attack_text", c.attack );
            value( "melee_defense_text", c.defence );
            value( "ranged_defense_text", c.defence );
            if ( can >> SHOOTS & 1 && !( can >> ENDLESS & 1 ) )
                value( "shots_text", c.shots );
            else {
                char none[16];
                _world->phrase( can >> SHOOTS & 1 ? "infinity_abbreviation.misc" : "not_applicable.dialog", none, sizeof none );
                text( "shots_text", none );
            }
            value( "speed_text", c.speed );
            value( "movement_text", c.move );
            uint16_t price[MATERIALS];
            _world->prices( _town, _world->livesIn( _town, home[i] ), price );
            for ( int k = 0, m = 0; k < MATERIALS && m < 3; ++k )
                if ( price[k] ) {
                    ++m;
                    snprintf( s, sizeof s, "resource_%d", m );
                    const Part * const coin = part( COINS, MATERIAL_[k] );
                    middle( coin, at( s ).moved( dx, dy ) );
                    snprintf( s, sizeof s, "resource_%d_text", m );
                    const Box b = at( s );
                    tells( b.with( { b.x0, b.y0 - 24, b.x1, b.y0 } ).moved( dx, dy ), "material_display", MATERIAL_[k] );
                    snprintf( s, sizeof s, "%d", price[k] );
                    words( b.moved( dx, dy ), s );
                }
            own( "abilities_frame", dx, dy );
            for ( int k = 0; k < 4 && gift[i][k]; ++k ) {
                snprintf( s, sizeof s, "ability_%d", k + 1 );
                middle( part( GIFTS, gift[i][k] ), at( s ).moved( dx, dy ) );
                gives( at( s ).moved( dx, dy ), gift[i][k] );
            }
            if ( _spots < SPOTS ) {
                Spot_ & spot_ = _r->spot[_spots++];
                spot_ = {};
                spot_.box = pane;
                spot_.id = static_cast<uint8_t>( PANE + home[i] );
            }
        }
        purse( { "text_gold", "text_wood", "text_ore", "text_crystal", "text_sulfur", "text_mercury", "text_gems" } );
        bool some = false;
        for ( int d = 0; d <= DWELLINGS; ++d )
            some = some || _world->payable( _town, d );
        button( YES, EVERY, "purchase_all_button", !some );
        button( NO, OK, "close_button", false );
    }

    void Deal::hire()
    {
        const int who = _world->livesIn( _town, _what ), called = _town & World::SITE ? int( NONE ) : _world->town( _town ).summons;
        own( "background" );
        if ( who < 0 )
            return button( NO, CANCEL, "cancel_button", false );
        const Creature & c = _world->creature( who );
        _most = _world->payable( _town, _what );
        _n = _all ? _most : std::min( _n, _most ); /* all of them, till another number is chosen */
        _all = false;
        uint32_t gift[1][4];
        const uint16_t what = static_cast<uint16_t>( who );
        gifts( &what, 1, gift );
        for ( const char * const l : { "abilities_frame", "damage", "hit_points", "melee_attack", "melee_defense", "movement", "speed", "total_cost_text", "available_number", "recruit_number", "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems" } )
            own( l );
        char s[96];
        snprintf( s, sizeof s, "%s", _r->recruit );
        change( s, sizeof s, "%creatures", c.name );
        words( at( "title" ), s, BLACK, 1 );
        lives( 0, static_cast<uint16_t>( who ), at( "creature_box" ) );
        gives( at( "creature_box" ), 0, what );
        for ( const auto & l : VALUE ) {
            snprintf( s, sizeof s, "%s_text", l.layer );
            tells( at( l.layer ).with( at( s ) ), l.window, l.item );
        }
        tells( at( "available_number" ), "creature_purchase", "available" );
        tells( at( "recruit_number" ), "creature_purchase", "recruit" );
        own( "animation_frame" );
        for ( int i = 0; i < 4 && gift[0][i]; ++i ) {
            snprintf( s, sizeof s, "ability_%d", i + 1 );
            middle( part( GIFTS, gift[0][i] ), at( s ) );
            gives( at( s ), gift[0][i] );
        }
        const auto value = [&]( const char * const where, const int v ) { number( where, v ); };
        snprintf( s, sizeof s, c.least == c.most ? "%d" : "%d-%d", c.least, c.most );
        words( at( "damage_text" ), s );
        value( "hit_points_text", c.health );
        value( "melee_attack_text", c.attack );
        value( "melee_defense_text", c.defence );
        value( "movement_text", c.move );
        value( "speed_text", c.speed );
        uint16_t price[MATERIALS];
        _world->prices( _town, who, price );
        cost( price, 1, "individual_resource_%d", "individual_resource_text_%d", 3 );
        words( at( "total_cost_text" ), _r->total );
        cost( price, _n, "resource_%d", "resource_text_%d", 3 );
        const auto two = [&]( const char * const where, const char * const what, const int n ) {
            const Box b = at( where );
            const int half = ( b.y0 + b.y1 ) / 2;
            words( { b.x0, b.y0 + 2, b.x1, half + 1 }, what );
            shorten( n, _font, b.x1 - b.x0, s, sizeof s );
            words( { b.x0, half - 1, b.x1, b.y1 - 2 }, s );
        };
        two( "available_number", _r->available, _world->waiting( _town, _what ) );
        two( "recruit_number", _r->hired, _n );
        purse( { "gold_text", "wood_text", "ore_text", "crystal_text", "sulfur_text", "mercury_text", "gems_text" } );
        if ( _what == SUMMONED ) {
            int n = 0;
            const uint16_t * const call = _world->summoned( n );
            for ( int i = 0; i < n; ++i ) {
                char ring[20];
                snprintf( ring, sizeof ring, "ring_%d", i + 1 );
                const Box b = at( ring );
                const Creature & k = _world->creature( call[i] );
                middle( part( SMALL, k.word ), b );
                const Part * const r = part( RINGS, call[i] == called ? "middle_highlight" : "middle" );
                if ( r )
                    put( r, ( b.x0 + b.x1 ) / 2 - ( r->ref.x0 + r->ref.x1 ) / 2, ( b.y0 + b.y1 ) / 2 - ( r->ref.y0 + r->ref.y1 ) / 2 );
                if ( _spots < SPOTS ) {
                    Spot_ & spot_ = _r->spot[_spots++];
                    spot_ = {};
                    spot_.box = b;
                    spot_.id = static_cast<uint8_t>( CALLED + i );
                }
            }
        }
        bar( "scrollbar" );
        button( YES, BUY, "buy_button", !_n );
        button( NO, CANCEL, "cancel_button", false );
    }

    void Deal::hero()
    {
        own( "background" );
        own( "foreground" );
        words( at( "title" ), _r->requires_, BLACK, 1 );
        const auto may = [this]( const int i ) { return _r->offer[i].cost >= 0 && _r->offer[i].name[0]; };
        for ( int i = 0; _trade < 0 && i < World::TRADES_; ++i )
            if ( may( i ) && _r->offer[i].cost == 1500 )
                _trade = i;
        char group[48], s[40];
        for ( int i = 0; i < World::TRADES_; ++i ) {
            if ( !may( i ) )
                continue;
            snprintf( group, sizeof group, "layers.icons.hero.%s.52", TYPES[i / 2] );
            snprintf( s, sizeof s, "%s_portrait", TRADE[i] );
            const Box b = at( s );
            middle( part( group, _r->offer[i].face ), b );
            if ( _spots < SPOTS ) {
                Spot_ & spot_ = _r->spot[_spots++];
                spot_ = {};
                spot_.box = b;
                spot_.id = static_cast<uint8_t>( PORTRAIT + i );
            }
        }
        /* man or woman */
        for ( int man = 0; man < 2; ++man ) {
            const Box b = at( man ? "male_checkbox" : "female_checkbox" );
            put( part( CHECK, man == _man ? "pressed" : "released" ), b.x0, b.y0 );
            const Box label = at( man ? "male_text" : "female_text" );
            words( label, man ? _r->male : _r->female, BLACK, 0, true );
            if ( _spots < SPOTS ) {
                Spot_ & spot_ = _r->spot[_spots++];
                spot_ = {};
                spot_.box = b.with( label );
                spot_.id = static_cast<uint8_t>( man ? MAN : WOMAN );
                tells( spot_.box, "tavern", "gender" );
            }
        }
        bool can = false;
        if ( _trade >= 0 ) {
            const Offer & o = _r->offer[_trade];
            snprintf( group, sizeof group, "layers.icons.hero.%s.82", TYPES[_trade / 2] );
            middle( part( group, o.face ), at( "selected_portrait" ) );
            own( "selected_ring" );
            words( at( "hero_name" ), o.name, BLACK, 1 );
            words( at( "hero_class" ), _r->trade[_trade], BLACK );
            own( "skill_frame" );
            for ( int k = 0; k < 3; ++k )
                if ( const char * const know = KNOWS[_trade][k] ) {
                    const char * const name = strchr( know, '|' );
                    snprintf( group, sizeof group, "layers.icons.skills.%.*s.52", static_cast<int>( name - know ), know );
                    snprintf( s, sizeof s, "skill_%d", k + 1 );
                    middle( part( group, name + 1 ), at( s ) );
                    for ( int k_ = 0; k_ < skill::SKILLS; ++k_ )
                        if ( hashed( skill::WORD[k_] ) == hashed( name + 1 ) )
                            gives( at( s ), 0, static_cast<uint16_t>( k_ ), 1 );
                }
            own( "gold" );
            number( "gold_number", o.cost );
            lines( at( "biography" ), o.life );
            tells( at( "biography" ), "tavern", "biography" );
            tells( at( "selected_portrait" ), "tavern", "portrait" );
            tells( at( "hero_name" ), "tavern", "name" );
            tells( at( "gold" ).with( at( "gold_number" ) ), "material_display", "gold" );
            can = _world->funds[_world->me][GOLD] >= o.cost && _world->roomFor( _town, HERO );
        }
        button( YES, BUY, "buy_button", !can );
        button( NO, CLOSE, "ok_button", false );
    }

    void Deal::split()
    {
        const Stack from = _world->stackOf( _town, _what >> 9 & 7, _what >> 6 & 7 ), to = _world->stackOf( _town, _what >> 3 & 7, _what & 7 );
        _most = from.what == NONE ? 0 : from.many;
        _n = std::min( _n, _most );
        for ( int i = 0; i < _head->refs; ++i ) /* its frame and the boxes are one */
            if ( _head->ref()[i].name == hashed( "background" ) )
                own( "background" );
        if ( from.what == NONE || from.what & HERO )
            return button( NO, CANCEL, "cancel_button", false );
        const Creature & c = _world->creature( from.what );
        words( at( "title" ), c.name, BLACK, 1 );
        lives( 0, from.what, at( "left_box" ) );
        lives( 1, from.what, at( "right_box" ) );
        gives( at( "left_box" ), 0, from.what );
        gives( at( "right_box" ), 0, from.what );
        number( "source_number", from.many - _n );
        number( "dest_number", ( to.what == from.what ? to.many : 0 ) + _n );
        bar( "scrollbar" );
        button( YES, OK, "ok_button", !_n );
        button( NO, CANCEL, "cancel_button", false );
    }

    void Deal::market()
    {
        static const char * const KEY[MATERIALS] = { "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems" };
        own( "background" );
        words( at( "title" ), _r->heading, BLACK, 1 );
        lines( at( "text" ), _r->intro );
        const int32_t * const has = _world->funds[_world->me];
        int gives = 1, gets = 0;
        const bool both = _trade >= 0 && _for >= 0 && _trade != _for;
        if ( both )
            World::rate( _trade, _for, _what, gives, gets );
        _most = both ? static_cast<int>( has[_trade] / gives ) : 0;
        _n = std::min( _n, _most );
        const Box first = at( "wood_icon" );
        char s[40];
        for ( int k = 0; k < MATERIALS; ++k )
            for ( int side = 0; side < 2; ++side ) {
                snprintf( s, sizeof s, side ? "%s_icon_2" : "%s_icon", KEY[k] );
                const Box b = at( s );
                middle( part( HEAPS, MATERIAL_[k] ), b );
                tells( b, "marketplace", KEY[k] );
                if ( k == ( side ? _for : _trade ) )
                    own( "frame", b.x0 - first.x0, b.y0 - first.y0 );
                if ( _spots < SPOTS ) {
                    Spot_ & spot_ = _r->spot[_spots++];
                    spot_ = {};
                    spot_.box = b;
                    spot_.id = static_cast<uint8_t>( ( side ? THEIRS : OURS ) + k );
                }
                snprintf( s, sizeof s, side ? "%s_exchange" : "kingdom_%s", KEY[k] );
                if ( !side ) {
                    tells( at( s ), "marketplace", AVAILABLE[k] );
                    number( s, has[k] - ( k == _trade && both ? _n * gives : 0 ) + ( k == _for && both ? _n * gets : 0 ) );
                }
                else if ( _trade >= 0 ) {
                    const Box to = at( s );
                    int a = 1, c = 0;
                    if ( k != _trade )
                        World::rate( _trade, k, _what, a, c );
                    snprintf( s, sizeof s, k == GOLD ? "%d" : "%d / %d", c, a );
                    words( to, k == _trade ? _r->no : s );
                }
            }
        if ( _trade >= 0 )
            middle( part( HEAPS, MATERIAL_[_trade] ), at( "selling_icon" ) );
        if ( _for >= 0 )
            middle( part( HEAPS, MATERIAL_[_for] ), at( "buying_icon" ) );
        if ( both ) {
            number( "qty_selling", _n * gives );
            number( "exchange_rate", _n * gets );
        }
        bar( "scrollbar" );
        button( UTMOST, EVERY, "max_button", !_most );
        button( YES, BUY, "sell_button", !_n );
        button( NO, OK, "close_button", false );
    }

    /* the original's window for allies: of whom, what and how much */
    void Deal::give()
    {
        static const char * const KEY[MATERIALS] = { "gold", "wood", "ore", "crystal", "sulfur", "mercury", "gems" };
        static const char * const COLOUR_[PLAYERS] = { "red", "blue", "green", "orange", "purple", "teal" };
        own( "background" );
        words( at( "title" ), _r->heading, BLACK, 1 );
        lines( at( "text" ), _r->intro );
        words( at( "allies" ), _r->no, BLACK, 1 );
        const int me = _world->me;
        const Box first = at( "flag_1" ), heap = at( "gold_icon" );
        char s[24];
        const auto spot = [this]( const Box & b, const int id ) {
            if ( _spots < SPOTS ) {
                Spot_ & to = _r->spot[_spots++];
                to = {};
                to.box = b;
                to.id = static_cast<uint8_t>( id );
            }
        };
        for ( int p = 0, n = 0; p < PLAYERS; ++p ) {
            if ( !_world->shares( p ) )
                continue;
            snprintf( s, sizeof s, "flag_%d", ++n );
            const Box b = at( s );
            if ( _for < 0 )
                _for = p;
            middle( part( PENNONS, COLOUR_[p] ), b );
            if ( p == _for )
                own( "flag_highlight", b.x0 - first.x0, b.y0 - first.y0 );
            spot( b, FLAG + p );
        }
        _trade = std::max( _trade, 0 );
        _most = _for < 0 ? 0 : _world->funds[me][_trade];
        _n = std::min( _n, _most );
        for ( int k = 0; k < MATERIALS; ++k ) {
            snprintf( s, sizeof s, "%s_icon", KEY[k] );
            const Box b = at( s );
            middle( part( HEAPS, MATERIAL_[k] ), b );
            if ( k == _trade )
                own( "frame", b.x0 - heap.x0, b.y0 - heap.y0 );
            spot( b, OURS + k );
            tells( b, "kingdom_trade", KEY[k] );
            snprintf( s, sizeof s, "%s_text", KEY[k] );
            number( s, _world->funds[me][k] );
        }
        middle( part( HEAPS, MATERIAL_[_trade] ), at( "give_icon" ) );
        tells( at( "give_icon" ), "kingdom_trade", MATERIAL_[_trade] );
        number( "give_text", _n );
        bar( "scrollbar" );
        button( UTMOST, EVERY, "max_button", !_most );
        button( NO, CLOSE, "close_button", false );
        if ( _spots < SPOTS ) { /* its pictures are the window's own */
            Spot_ & to = _r->spot[_spots++];
            to = {};
            to.is = part( SHARE, "give_released" );
            to.lit = part( SHARE, "give_highlighted" );
            to.off = part( SHARE, "give_disabled" );
            to.box = at( "give_released" );
            to.id = YES;
            to.dead = !_n;
            to.own = true;
        }
    }

    void Deal::puzzle()
    {
        static const char * const NAME[COLOURS] = { "gold", "red", "blue", "white", "black", "green", "purple", "orange", "yellow", "brown", "silver", "bronze" };
        own( "background" );
        words( at( "title" ), _r->heading, BLACK, 1 );
        char s[80];
        const int needs = _what >= 0 ? _world->needed( _what ) : 0, seen = needs ? _world->seen( _what ) : 0;
        if ( needs ) {
            char n[12];
            snprintf( s, sizeof s, "%s", _r->told );
            snprintf( n, sizeof n, "%d", seen );
            change( s, sizeof s, "%visited", n );
            snprintf( n, sizeof n, "%d", needs );
            change( s, sizeof s, "%required", n );
            words( at( "text" ), s, BLACK, 1 );
        }
        else
            words( at( "text" ), _r->intro, BLACK, 1 );
        for ( int i = 0; needs && !_world->buried( _what ) && i < std::min( 30, seen * 30 / needs ); ++i ) {
            snprintf( s, sizeof s, "piece_%d", i + 1 );
            own( s );
        }
        for ( int c = 0; c < COLOURS; ++c ) {
            if ( !_world->needed( c ) )
                continue;
            snprintf( s, sizeof s, "%s_%s", NAME[c], c == _what ? "pressed" : "released" );
            own( s );
            if ( _spots < SPOTS ) {
                Spot_ & spot_ = _r->spot[_spots++];
                spot_ = {};
                spot_.box = at( s );
                spot_.id = static_cast<uint8_t>( ORACLE + c );
                tells( spot_.box, "puzzle_map", NAME[c] );
            }
        }
        button( NO, OK, "close_button", false );
    }
    const Spot * Deal::looks( Box & on ) const
    {
        on = _kind == PUZZLE ? at( "puzzle_area" ) : Box{};
        return _kind == PUZZLE ? _world->buried( _what ) : nullptr;
    }

    /* ---- on the screen ---- */
    void Deal::draw( const Canvas & c ) const
    {
        if ( _kind == NONE_ || _box.cut( c.box() ).empty() )
            return;
        if ( _kind == SPLIT )
            frameDraw( c, _frame, _box );
        const Box all = c.box();
        for ( int n = 0; n < _items; ++n ) {
            const Item & i = _r->item[n];
            if ( i.box.cut( all ).empty() )
                continue;
            if ( i.part )
                skinDraw( c, i.box.cut( all ), i.part->ref, i.part->data, true, i.x, i.y );
            else if ( i.letters == FIGURE )
                _r->figures->draw( c, i.font );
            else
                ( i.font ? _font : _small ).draw( c, i.x, i.y, _r->letters + i.letters, i.colour, i.colour == WHITE ? uint16_t( 0 ) : LIGHT );
        }
        for ( int n = 0; n < _spots; ++n ) {
            const Spot_ & s = _r->spot[n];
            const Part * const p = s.dead ? s.off : _over == s.id ? s.lit : s.is;
            if ( p && p->data && !s.box.cut( all ).empty() )
                skinDraw( c, all, p->ref, p->data, true, s.own ? _box.x0 : s.box.x0, s.own ? _box.y0 : s.box.y0 );
        }
    }

    int Deal::spot( const int x, const int y ) const
    {
        for ( int n = _spots; n--; )
            if ( const Spot_ & s = _r->spot[n]; !s.dead && in( s.box, x, y ) )
                return s.id;
        return 0;
    }
    bool Deal::point( const int x, const int y, Box & changed )
    {
        const int is = _r ? spot( x, y ) : 0, was = _over;
        changed = {};
        if ( is == was )
            return false;
        _over = is;
        for ( int n = 0; n < _spots; ++n )
            if ( const Spot_ & s = _r->spot[n]; s.is && ( s.id == is || s.id == was ) )
                changed = changed.with( s.box );
        return !changed.empty();
    }
    bool Deal::drag( const int x, const int y, Box & changed )
    {
        changed = {};
        if ( !_r || _bar.empty() || !_most || !in( { _bar.x0 - 30, _bar.y0 - 20, _bar.x1 + 30, _bar.y1 + 20 }, x, y ) || _over != BAR )
            return false;
        const int n = fromBar( x );
        if ( n == _n )
            return false;
        _n = n;
        lay();
        changed = _box;
        return true;
    }

    Deal::Answer Deal::does( const int id )
    {
        const int was = _n;
        switch ( id ) {
        case LESS:
        case MORE:
            _n = std::clamp( _n + ( id == MORE ? 1 : -1 ), 0, _most );
            if ( _n != was )
                lay();
            return STAYS;
        case MAN:
        case WOMAN:
            if ( _man == ( id == MAN ) )
                return STAYS;
            _man = id == MAN;
            _world->offers( _town, _man, _r->offer );
            lay();
            return STAYS;
        case NO:
            if ( _kind != _from ) { /* back to the list it was chosen in */
                _kind = static_cast<Kind>( _from );
                _n = 0;
                lay();
                return STAYS;
            }
            return SHUT;
        case YES:
            break;
        case UTMOST:
            _n = _most;
            lay();
            return STAYS;
        default:
            if ( id >= FLAG )
                _for = id - FLAG;
            else if ( id >= ORACLE )
                _what = id - ORACLE;
            else if ( id >= OURS ) {
                ( id >= THEIRS ? _for : _trade ) = ( id - OURS ) % 10;
                _n = 0;
            }
            else if ( id >= CALLED ) {
                int n = 0;
                const uint16_t * const call = _world->summoned( n );
                if ( id - CALLED < n )
                    _world->summon( _town, call[id - CALLED] );
                _all = true;
            }
            else if ( id >= PANE ) {
                _kind = HIRE;
                _what = id - PANE;
                _all = true;
            }
            else if ( id >= PORTRAIT )
                _trade = id - PORTRAIT;
            else if ( id >= CELL ) {
                const int i = id - CELL;
                const Town & t = _world->town( _town );
                const int first = i < 12 ? COMMON[i] : OWN[t.type][i - 12];
                _what = first;
                while ( _what < lastOf( first ) && t.built >> _what & 1 )
                    ++_what;
                _kind = STRUCTURE;
            }
            else
                return STAYS;
            lay();
            return STAYS;
        }
        switch ( _kind ) {
        case STRUCTURE:
            return _world->build( _town, _what ) ? DEALT : STAYS;
        case WALLS:
            if ( !_world->hireAll( _town ) )
                return STAYS;
            lay();
            return DEALT;
        case HIRE:
            if ( !_world->hire( _town, _what, _n ) )
                return STAYS;
            if ( _kind != _from ) {
                _kind = static_cast<Kind>( _from );
                _n = 0;
                lay();
            }
            return DEALT;
        case HERO_:
            return _trade >= 0 && _world->hireHero( _town, _r->offer[_trade] ) ? DEALT : STAYS;
        case MARKET:
            if ( !_world->trade( _trade, _for, _what, _n ) )
                return STAYS;
            _trade = _for = -1;
            _n = 0;
            lay();
            return DEALT;
        case GIVE:
            if ( !_world->share( _for, _trade, _n ) )
                return STAYS;
            _n = 0;
            lay();
            return DEALT;
        case SPLIT:
            return _world->move( _town, _what >> 9 & 7, _what >> 6 & 7, _what >> 3 & 7, _what & 7, _n ) ? DEALT : STAYS;
        default:
            return STAYS;
        }
    }
    Deal::Answer Deal::click( const int x, const int y, Box & changed )
    {
        changed = {};
        if ( !_r || !_head ) /* there was no memory for it */
            return changed = _box, SHUT;
        const int id = spot( x, y );
        if ( !id )
            return STAYS;
        if ( id == BAR ) {
            _over = BAR;
            drag( x, y, changed );
            return STAYS;
        }
        const Box before = _box;
        const Answer a = does( id );
        _over = 0;
        changed = before.with( _box );
        return a;
    }
    Deal::Answer Deal::key( const bool yes, Box & changed )
    {
        changed = {};
        if ( !_r || !_head )
            return changed = _box, SHUT;
        for ( int n = 0; n < _spots && yes && _kind != MARKET && _kind != GIVE; ++n )
            if ( const Spot_ & s = _r->spot[n]; s.id == YES && s.dead )
                return STAYS;
        const Box before = _box;
        const Answer a = does( yes && _kind != HALL && _kind != MARKET && _kind != GIVE && _kind != PUZZLE ? YES : NO );
        changed = before.with( _box );
        return a;
    }
    void Deal::hint( const int x, const int y, const bool held, char * const to_, const uint32_t room ) const
    {
        to_[0] = 0;
        if ( !_r )
            return;
        int id = 0;
        for ( int n = _spots; !id && n--; ) /* a dead button, too */
            if ( in( _r->spot[n].box, x, y ) )
                id = _r->spot[n].id;
        if ( _kind == HALL && id >= CELL && id < CELL + 20 ) {
            const Town & t = _world->town( _town );
            const int i = id - CELL, first = i < 12 ? COMMON[i] : OWN[t.type][i - 12];
            int is = first;
            while ( is < lastOf( first ) && t.built >> is & 1 )
                ++is;
            const May may = _world->may( _town, is );
            char name[48];
            if ( held )
                _world->titleOf( t.type, is, name, sizeof name, to_, room );
            else
                _world->advice( "town_hall", may == MAY ? "green_bar" : may == BUILT ? "gold_bar" : may == NEVER ? "gray_bar" : may == POOR ? "red_bar_$" : may == FOREIGN ? "red_bar_owner" : "red_bar_x", false, to_, room );
        }
        else if ( id == YES || id == NO || id == UTMOST ) {
            /* the windows' own words for the button that does it, for the one that closes them, and for all there is */
            static const char * const PRESS[][3][2] = { {},
                                                        { {}, { "town_hall", "ok" }, {} },
                                                        { { "shared", "buy" }, { "shared", "cancel" }, {} },
                                                        { { "castle", "maximum" }, { "castle", "ok" }, {} },
                                                        { { "creature_purchase", "pay" }, { "creature_purchase", "cancel" }, { "creature_purchase", "hire_all" } },
                                                        { { "tavern", "purchase" }, { "tavern", "ok" }, {} },
                                                        { { "shared", "ok" }, { "shared", "cancel" }, {} },
                                                        { { "marketplace", "purchase" }, { "marketplace", "ok" }, { "marketplace", "maximum" } },
                                                        { {}, { "puzzle_map", "ok" }, {} },
                                                        { { "kingdom_trade", "trade" }, { "kingdom_trade", "ok" }, { "marketplace", "maximum" } } };
            if ( const auto & p = PRESS[_kind][id == YES ? 0 : id == NO ? 1 : 2]; p[0] )
                _world->advice( p[0], p[1], held, to_, room );
        }
        else if ( _kind == HERO_ && id >= PORTRAIT && id < PORTRAIT + World::TRADES_ )
            snprintf( to_, room, "%s", _r->trade[id - PORTRAIT] );
        else if ( id >= CALLED && id < CALLED + 10 && _kind == HIRE ) {
            int n = 0;
            const uint16_t * const call = _world->summoned( n );
            if ( id - CALLED < n )
                _world->tellCreature( call[id - CALLED], held, to_, room );
        }
        else
            for ( int n = _told; n--; )
                if ( in( _r->told_[n].at, x, y ) )
                    return said( n, held, to_, room );
    }
    void Deal::said( const int n, const bool held, char * const to_, const uint32_t room ) const
    {
        const Room::Told & t = _r->told_[n];
        if ( t.window ) {
            _world->advice( t.window, t.item, held, to_, room );
            replaced( to_, room, "%material", _world->nameOf( static_cast<Material>( t.what ) ) );
        }
        else if ( t.gift )
            _world->tellGift( t.gift, held, to_, room );
        else if ( t.well )
            _world->tellMastery( t.what, t.well, held, to_, room );
        else
            _world->tellCreature( t.what, held, to_, room );
    }
    const char * Deal::silent() const
    {
        static char s[160] H3_COLD;
        if ( _told == TOLD )
            return "too many hints";
        for ( int n = 0; n < 2 * _told; ++n ) {
            char text[700];
            const Room::Told & t = _r->told_[n / 2];
            said( n / 2, n & 1, text, sizeof text );
            if ( text[0] )
                continue;
            snprintf( s, sizeof s, "no words of a hint: %s %s %x %d %d", t.window ? t.window : "", t.item ? t.item : "", static_cast<unsigned>( t.gift ), t.what, t.well );
            return s;
        }
        return nullptr;
    }
}
