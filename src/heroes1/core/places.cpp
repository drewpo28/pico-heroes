/*
 * pico-heroes - see h1.h: the places of the map: chests, fires, artifacts, dwellings, mills, graves, shrines and what they do to a hero.
 *
 * What waits where, how often, and the words are those of the original as OpenHeroes1 (github.com/sonchau-dev/openheroes1) found and wrote
 * them down: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence, ../LICENSE.openheroes1. The code here is our own.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace h1
{
    const Relic RELIC[RELICS] = {
#define THE_RELICS
#include "relics.inc"
#undef THE_RELICS
    };
    const Charm SPELL[SPELLS] = {
#include "relics.inc"
    };
    const char * const World::TOWN_NAMES[TOWNS] = { "Blackridge", "Pinehurst",    "Woodhaven", "Hillstone",  "Whiteshield", "Bloodreign", "Dragontooth", "Greywind", "Blackwind",
                                                    "Portsmith",  "Middle Gate",  "Tundara",   "Vulcania",   "Sansobar",    "Atlantium",  "Baywatch",    "Wildabar", "Fountainhead",
                                                    "Vertigo",    "Winterkill",   "Nightshadow", "Sandcaster", "Lakeside",  "Olympus",    "Necropolis",  "Burlock",  "Xabran",
                                                    "Dragadune",  "Alamar",       "Kalindra",  "Blackfang",  "Basenji",     "Algary",     "Sorpigal",    "Dusk",     "Erliquin" };

    namespace
    {
        constexpr int PEASANT = 0, ARCHER = 1, GOBLIN = 6, DWARF = 13, DRAGON = 23, ROGUE = 24, NOMAD = 25, GHOST = 26, GENIE = 27;
        constexpr int FULL_HOUSE = 100, RANSOM = 2500, PRICE = 2000, MOST = 32000;
        constexpr char NO_ROOM[] = "You are unable to recruit at this time, your ranks are full.";

        struct Dwelling
        {
            uint8_t kind, what, least, most, weekLeast, weekMost;
        } constexpr DWELLING[] = { { A_LAMP, GENIE, 2, 5, 0, 0 },     { A_HUT, GOBLIN, 10, 30, 3, 6 },     { A_HOUSE, PEASANT, 20, 50, 5, 10 }, { A_CABIN, ARCHER, 1, 4, 2, 4 },
                                   { A_LOG_CABIN, DWARF, 1, 3, 2, 4 }, { A_SNOW_CABIN, PEASANT, 20, 50, 5, 10 }, { A_TENT, NOMAD, 10, 20, 1, 3 },     { A_WAGON, ROGUE, 30, 50, 3, 6 } };
        const Dwelling * dwelling( const int kind )
        {
            const auto * const d = std::find_if( std::begin( DWELLING ), std::end( DWELLING ), [kind]( const Dwelling & k ) { return k.kind == kind; } );
            return d == std::end( DWELLING ) ? nullptr : d;
        }

        /* what gives courage or luck until the next battle */
        struct Shrine
        {
            uint8_t kind, blessing, icon, icons;
            const char *text, *again;
        } constexpr BLESSING[] = {
            { A_BUOY, BY_BUOY, Tale::GOOD_MORALE, 1, "Buoy\n\nYour men spot a navigational buoy, confirming that you are on course and increasing their morale.",
              "Buoy\n\nYour men spot a navigational buoy, confirming that you are on course." },
            { A_RING, BY_RING, Tale::GOOD_LUCK, 1, "Faerie Ring\n\nUpon entering the mystical faerie ring, your army gains luck for its next battle.",
              "Faerie Ring\n\nYou enter the faerie ring, but nothing happens." },
            { A_FOUNTAIN, BY_FOUNTAIN, Tale::GOOD_LUCK, 1, "Fountain\n\nAs you drink the sweet water, you gain luck for your next battle.",
              "Fountain\n\nYou drink from the enchanted fountain, but nothing happens." },
            { AN_OASIS, BY_OASIS, Tale::GOOD_MORALE, 1,
              "Oasis\n\nA nomad merchant, traveling on foot, hails you and says his horse had spooked and left him stranded. For safe passage he takes your army to an oasis, raising your morale for one battle.",
              "Oasis\n\nYou spot an oasis, but the well is dry and you depart empty-handed." },
            { A_STATUE, BY_STATUE, Tale::GOOD_MORALE, 2,
              "Statue\n\nA large statue of an angel towers above you. Abruptly, the angel's eyes open and your troops celebrate a great increase in their morale.",
              "Statue\n\nA large statue of an angel towers above you. Your army encircles the statue, but there appears to be nothing special about it." } };

        /* one place of several cells: the cell it is known by */
        bool heart( const Cell & c )
        {
            return ( c.kind != A_WAGON || c.sprite1 == 56 ) && ( c.kind != A_WRECK || c.sprite1 == 14 );
        }
        bool remembers( const int kind )
        {
            static const uint8_t is[] = { A_SKELETON, A_DEMON, A_GAZEBO, A_GRAVEYARD, DRAGON_CITY, A_WATERMILL, AN_OBELISK, A_SHRINE, A_WRECK, A_WINDMILL, AN_ARTIFACT };
            return dwelling( kind ) || std::find( std::begin( is ), std::end( is ), kind ) != std::end( is );
        }
    }

    void Tale::say( const bool question, const char * const fmt, ... )
    {
        va_list va;
        va_start( va, fmt );
        vsnprintf( text, sizeof text, fmt, va );
        va_end( va );
        asks = question;
        either = held = false;
        icons = 0;
    }

    /* ---- what a hero has ---- */
    int Hero::gives( const int effect ) const
    {
        int sum = 0;
        for ( int i = 0; i < relics; ++i ) {
            const Relic & r = RELIC[bag[i] % RELICS];
            const bool twice = std::find( bag, bag + i, bag[i] ) != bag + i;
            if ( r.effect == effect && ( !twice || effect <= KNOWS || effect == PAYS ) ) /* two of the same boots are no faster */
                sum += r.value;
        }
        return sum;
    }
    int Hero::morale() const
    {
        return ( side == KNIGHT ) + gives( CHEERS ) + ( blessed & BY_STATUE ? 2 : 0 ) + ( blessed & BY_OASIS ? 1 : 0 ) + ( blessed & BY_BUOY ? 1 : 0 ) - ( blessed & OF_GRAVES ? 1 : 0 ) - ( blessed & OF_WRECKS ? 1 : 0 );
    }
    int Hero::luck() const
    {
        return std::clamp( gives( LUCKY ) + ( blessed & BY_FOUNTAIN ? 1 : 0 ) + ( blessed & BY_RING ? 1 : 0 ), -3, 3 );
    }
    bool Hero::takes( const int relic )
    {
        if ( relics >= space() )
            return false;
        bag[relics++] = static_cast<uint8_t>( relic );
        return true;
    }
    int Hero::mixed() const
    {
        uint32_t kinds = 0, sides = 0;
        for ( const Stack & s : army )
            if ( s.many > 0 ) {
                kinds |= 1u << s.kind;
                sides |= 1u << BREED[s.kind].from;
            }
        int n = 0;
        for ( ; sides; sides &= sides - 1 )
            ++n;
        return !( kinds & ( kinds - 1 ) ) ? 0 : n == 1 ? 1 : 2 - n;
    }
    int Hero::stacks() const
    {
        return static_cast<int>( std::count_if( army, army + STACKS, []( const Stack & s ) { return s.many > 0; } ) );
    }
    bool Hero::give( const int slot, Hero & to, const int at )
    {
        Stack &a = army[slot], &b = to.army[at];
        if ( a.many <= 0 || &a == &b )
            return false;
        if ( &to != this ) {
            const auto same = []( Hero & h, const int kind ) -> Stack * {
                Stack * const s = std::find_if( h.army, h.army + STACKS, [kind]( const Stack & k ) { return k.many > 0 && k.kind == kind; } );
                return s < h.army + STACKS ? s : nullptr;
            };
            Stack * const there = same( to, a.kind );
            if ( id != NOBODY && stacks() == 1 && ( b.many <= 0 || there ) )
                return false;
            if ( there ) {
                if ( there->many + a.many > MOST )
                    return false;
                there->many = static_cast<int16_t>( there->many + a.many );
                a.many = 0;
                return true;
            }
            if ( Stack * const here = b.many > 0 ? same( *this, b.kind ) : nullptr ) {
                if ( here->many + b.many > MOST )
                    return false;
                here->many = static_cast<int16_t>( here->many + b.many );
                b = a;
                a.many = 0;
                return true;
            }
        }
        else if ( b.many > 0 && b.kind == a.kind ) {
            if ( b.many + a.many > MOST )
                return false;
            b.many = static_cast<int16_t>( b.many + a.many );
            a.many = 0;
            return true;
        }
        std::swap( a, b );
        return true;
    }
    bool Hero::split( const int slot, Hero & to, const int at, const int many )
    {
        Stack & a = army[slot];
        if ( &to == this || many <= 0 || many >= a.many )
            return false;
        Stack * b = std::find_if( to.army, to.army + STACKS, [&a]( const Stack & k ) { return k.many > 0 && k.kind == a.kind; } );
        if ( b == to.army + STACKS ) {
            b = &to.army[at];
            if ( b->many > 0 )
                return false;
            *b = { a.kind, 0 };
        }
        if ( b->many + many > MOST )
            return false;
        b->many = static_cast<int16_t>( b->many + many );
        a.many = static_cast<int16_t>( a.many - many );
        return true;
    }
    bool Hero::hand( const int relic, Hero & to, const int at )
    {
        if ( relic < 0 || relic >= relics || at < 0 )
            return false;
        if ( at < to.relics )
            std::swap( bag[relic], to.bag[at] );
        else if ( &to == this )
            std::rotate( bag + relic, bag + relic + 1, bag + relics );
        else {
            if ( !to.takes( bag[relic] ) )
                return false;
            std::copy( bag + relic + 1, bag + relics, bag + relic );
            --relics;
        }
        forget();
        to.forget();
        return true;
    }

    /* ---- the book ---- */
    int Hero::timesOf( const int spell ) const
    {
        for ( int i = 0; i < spells; ++i )
            if ( page[i].spell == spell )
                return page[i].times;
        return 0;
    }
    void Hero::learn( const int spell )
    {
        const int times = std::clamp( skillOf( KNOWS ), 0, 255 );
        if ( !times || spell < 0 || spell >= SPELLS )
            return;
        int i = 0;
        while ( i < spells && page[i].spell != spell )
            ++i;
        spells = static_cast<uint8_t>( std::max<int>( spells, i + 1 ) );
        page[i] = { static_cast<uint8_t>( spell ), static_cast<uint8_t>( times ) };
    }
    void Hero::cast( const int spell )
    {
        for ( int i = 0; i < spells; ++i )
            if ( page[i].spell == spell && !--page[i].times ) {
                std::copy( page + i + 1, page + spells, page + i );
                --spells;
                return;
            }
    }
    void Hero::forget()
    {
        const int most = std::clamp( skillOf( KNOWS ), 0, 255 );
        int n = 0;
        for ( int i = 0; i < spells; ++i ) {
            page[n] = page[i];
            page[n].times = static_cast<uint8_t>( std::min<int>( page[n].times, most ) );
            n += page[n].times > 0;
        }
        spells = static_cast<uint8_t>( n );
    }
    bool Hero::casts( const bool fight ) const
    {
        return book && std::any_of( page, page + spells, [fight]( const auto & p ) { return SPELL[p.spell].fight == fight; } );
    }
    bool Hero::room( const int kind ) const
    {
        return std::any_of( army, army + STACKS, [kind]( const Stack & s ) { return s.many <= 0 || s.kind == kind; } );
    }
    void Hero::joins( const int kind, const int many )
    {
        Stack * to = nullptr;
        for ( Stack & s : army )
            if ( s.many > 0 && s.kind == kind )
                to = &s;
        for ( Stack & s : army )
            if ( !to && s.many <= 0 ) {
                to = &s;
                s = { static_cast<uint8_t>( kind ), 0 };
            }
        if ( to )
            to->many = static_cast<int16_t>( std::min( to->many + many, MOST ) );
    }

    /* ---- before the first day ---- */
    int World::freeRelic()
    {
        int left = 0;
        for ( int i = ULTIMATES; i < RELICS; ++i )
            left += !( _relics >> i & 1 );
        if ( !left )
            return NO_RELIC;
        int k = static_cast<int>( _map->chance( left ) ), i = ULTIMATES;
        for ( ;; ++i )
            if ( !( _relics >> i & 1 ) && !k-- )
                break;
        _relics |= uint64_t( 1 ) << i;
        return i;
    }

    bool World::settle()
    {
        _relics = 0;
        _sites = 0;
        int n = 0;
        for ( int i = 0; i < SIZE * SIZE; ++i ) {
            const Cell & c = _map->at( i / SIZE, i % SIZE );
            n += remembers( c.kind ) && heart( c );
            if ( c.kind == AN_ARTIFACT )
                _relics |= uint64_t( 1 ) << c.sprite1 % RELICS;
        }
        _site = static_cast<Site *>( bigAlloc( ( n + 1 ) * sizeof( Site ) ) );
        if ( !_site )
            return false;
        const auto roll = [this]( const int least, const int most ) { return least + static_cast<int>( _map->chance( most - least + 1 ) ); };
        for ( int i = 0; i < SIZE * SIZE; ++i ) {
            const int x = i / SIZE, y = i % SIZE;
            const Cell & c = _map->at( x, y );
            if ( !remembers( c.kind ) || !heart( c ) )
                continue;
            Site & s = _site[_sites++];
            s = {};
            s.x = static_cast<uint8_t>( x );
            s.y = static_cast<uint8_t>( y );
            s.kind = c.kind;
            s.what = NO_RELIC;
            s.week = -1;
            if ( const Dwelling * const d = dwelling( c.kind ) ) {
                s.what = d->what;
                s.many = static_cast<int16_t>( roll( d->least, d->most ) );
                continue;
            }
            const int fate = static_cast<int>( _map->chance( 10 ) );
            switch ( c.kind ) {
            case AN_ARTIFACT: /* it lies there; or rogues have hidden near it; or a leprechaun sells it */
                s.what = c.sprite1 % RELICS;
                s.many = fate < 6 ? 0 : fate < 8 ? 1 : 2;
                break;
            case A_SKELETON:
                s.many = !fate;
                s.what = static_cast<uint8_t>( s.many ? freeRelic() : NO_RELIC );
                break;
            case A_DEMON:
            case A_GRAVEYARD:
                s.many = static_cast<int16_t>( fate / 3 );
                s.what = static_cast<uint8_t>( s.many == 3 ? freeRelic() : NO_RELIC );
                break;
            case A_WRECK:
                s.what = static_cast<uint8_t>( freeRelic() );
                break;
            case A_WINDMILL:
                s.what = static_cast<uint8_t>( roll( MERCURY, GEMS ) );
                break;
            case A_SHRINE: {
                const int level = fate < 4 ? 1 : fate < 8 ? 2 : 3;
                int all = 0;
                for ( const Charm & k : SPELL )
                    all += k.level == level ? k.weight : 0;
                int at = static_cast<int>( _map->chance( all ) );
                for ( s.what = 0; SPELL[s.what].level != level || ( at -= SPELL[s.what].weight ) >= 0; )
                    ++s.what;
                break;
            }
            default:
                break;
            }
        }

        /* each town another name */
        uint8_t names[TOWNS];
        for ( int i = 0; i < TOWNS; ++i )
            names[i] = static_cast<uint8_t>( i );
        for ( int i = 0, left = TOWNS; i < _map->towns; ++i ) {
            const uint32_t k = _map->chance( left );
            _townName[i] = names[k];
            names[k] = names[--left];
        }
        return true;
    }

    void World::week()
    {
        for ( int i = 0; i < _sites; ++i ) {
            Site & s = _site[i];
            if ( const Dwelling * const d = dwelling( s.kind ); d && d->weekMost && s.many < FULL_HOUSE )
                s.many = static_cast<int16_t>( s.many + d->weekLeast + _map->chance( d->weekMost - d->weekLeast + 1 ) );
            if ( s.kind == A_WINDMILL )
                s.what = static_cast<uint8_t>( MERCURY + _map->chance( GEMS - MERCURY + 1 ) );
        }
    }

    World::Site * World::siteAt( const int x, const int y )
    {
        const int kind = _map->at( x, y ).kind;
        for ( int i = 0; i < _sites; ++i )
            if ( Site & s = _site[i]; s.kind == kind && s.y == y && ( s.x == x || ( ( kind == A_WAGON || kind == A_WRECK ) && std::abs( s.x - x ) == 1 ) ) )
                return &s;
        return nullptr;
    }

    /* ---- what comes one after another ---- */
    World::Event World::next()
    {
        if ( chosen < 0 )
            return STOPPED;
        if ( _jumped ) {
            _jumped = false;
            if ( heard( _hero[chosen].x, _hero[chosen].y ) )
                sound( "killfade.82m" );
            return MOVED;
        }
        if ( _told ) {
            _told = false;
            return TOLD;
        }
        if ( _dies ) {
            _dies = _arrives = false;
            remove( chosen );
            chosen = nextHero( -1 );
            return LOST;
        }
        if ( _grown ) {
            _grown = false;
            return GREW;
        }
        if ( _guarded ) {
            _guarded = false;
            _fighting = true;
            who = -1;
            const bool grave = _here->kind == A_GRAVEYARD;
            static const uint8_t GHOSTS[4] = { 10, 15, 25, 50 };
            what = _here->kind == AN_ARTIFACT ? ROGUE : _here->kind == DRAGON_CITY ? DRAGON : GHOST;
            much = what == DRAGON ? dragons() : grave ? GHOSTS[_here->many & 3] : 50;
            return MET_GUARD;
        }
        if ( _hires ) {
            _hires = false;
            what = _here->what;
            much = _here->many;
            return HIRE;
        }
        return arrive( _hero[chosen] );
    }

    void World::learn( Hero & h, const int32_t experience )
    {
        levels = 0;
        std::fill( more, more + 4, 0 );
        h.experience += experience;
        grow( h );
        _grown = levels > 0;
    }
    void World::vanish( const int x, const int y )
    {
        if ( heard( x, y ) )
            _map->at( x, y ).kind == A_MONSTER ? sound( "killfade.82m" ) : soundPick();
        _map->take( x, y );
        touchCell( x, y, 1 );
    }
    void World::rob( Hero & from, Hero & to )
    {
        int n = 0;
        while ( n < from.relics && to.takes( from.bag[n] ) )
            ++n;
        std::copy( from.bag + n, from.bag + from.relics, from.bag );
        from.relics = static_cast<uint8_t>( from.relics - n );
    }

    /* ---- a hero has come to a place ---- */
    World::Event World::place( Hero & h, const int x, const int y )
    {
        const int kind = _map->at( x, y ).kind;
        const auto told = [this] {
            _told = true;
            return next();
        };
        _question = NO_QUESTION;
        for ( const Shrine & b : BLESSING )
            if ( b.kind == kind ) {
                const bool again = h.blessed & b.blessing;
                tale.say( false, "%s", again ? b.again : b.text );
                for ( int i = 0; i < b.icons && !again; ++i )
                    tale.show( b.icon, 0 );
                h.blessed |= b.blessing;
                return told();
            }
        if ( kind == A_CHEST ) {
            much = 1000 + 500 * static_cast<int>( _map->chance( 3 ) );
            vanish( x, y );
            tale.say( true, "Chest\n\nAfter scouring the area, you fall upon a hidden treasure cache.  You may take the gold or distribute the gold to the peasants for experience.  Do you wish to keep the gold?" );
            tale.show( GOLD, much );
            tale.show( Tale::LEARNT, much - 500 );
            tale.either = true;
            _question = KEEP_GOLD;
            return told();
        }
        if ( kind == A_CAMPFIRE ) {
            const int size = static_cast<int>( _map->chance( 3 ) ), stuff = static_cast<int>( _map->chance( GOLD ) );
            vanish( x, y );
            _kingdom[h.owner].funds[GOLD] += 400 + 100 * size;
            _kingdom[h.owner].funds[stuff] += 4 + size;
            tale.say( false, "Campfire\n\nRansacking an enemy camp, you discover a hidden cache of treasures." );
            tale.show( GOLD, 400 + 100 * size );
            tale.show( stuff, 4 + size );
            return told();
        }
        if ( kind == A_SIGN ) {
            const int t = townNear( h );
            if ( t < 0 )
                return next();
            tale.say( false, "Signpost\n\nA signpost reads:\n\n%s is near.", TOWN_NAMES[_townName[t]] );
            return told();
        }
        if ( kind == AN_ORACLE ) {
            tale.say( false, "Shrine\n\nWithin the ornate shrine sits a blind seer. After explaining the intent of your journey, the seer activates his crystal ball, allowing you to see the strengths and weaknesses of your opponents." );
            advised = _kingdom[h.owner].human;
            return told();
        }
        if ( kind == A_WHIRLPOOL ) { /* it may take half of the weakest, and nothing is said of it */
            Stack * weakest = nullptr;
            int all = 0;
            for ( Stack & k : h.army )
                if ( k.many > 0 ) {
                    all += k.many;
                    if ( !weakest || static_cast<int64_t>( k.many ) * worthOf( k.kind ) < static_cast<int64_t>( weakest->many ) * worthOf( weakest->kind ) )
                        weakest = &k;
                }
            if ( all > 1 && !_map->chance( 3 ) )
                weakest->many = static_cast<int16_t>( weakest->many / 2 );
        }
        if ( kind == LITHS || kind == A_WHIRLPOOL ) { /* to another one that is not near and where nobody stands */
            int cells[SIZE], n = 0;
            for ( int i = 0; i < SIZE * SIZE && n < SIZE; ++i )
                if ( const int lx = i / SIZE, ly = i % SIZE; _map->at( lx, ly ).kind == kind && std::abs( lx - x ) + std::abs( ly - y ) > 3 && heroAt( lx, ly ) < 0 && shipAt( lx, ly ) < 0 )
                    cells[n++] = i;
            if ( !n )
                return next();
            const int to = cells[_map->chance( n )];
            touch( View::boxOf( _actor[chosen] ) );
            h.x = static_cast<uint8_t>( to / SIZE );
            h.y = static_cast<uint8_t>( to % SIZE );
            if ( heard( h.x, h.y ) )
                sound( "killfade.82m" );
            look( h.owner, h.x, h.y, h.side == WARLOCK ? 6 : 4 );
            return MOVED;
        }

        Site * const s = siteAt( x, y );
        if ( !s )
            return next();
        _here = s;
        const int now = ( day - 1 ) / 7;
        switch ( kind ) {
        case AN_ARTIFACT:
            if ( h.relics >= BAG )
                tale.say( false, "You cannot pick up this artifact, you already have a full load!" );
            else if ( s->many == 1 ) {
                tale.say( false, "Artifact\n\nYou come upon an ancient artifact.  As you reach for it, a pack of Rogues leap out of the brush to guard their stolen loot." );
                _guarded = true;
            }
            else if ( s->many == 2 ) {
                tale.say( true, "Artifact\n\nA leprechaun offers you the %s for the small price of 2000 gold.  Do you wish to buy this artifact?", RELIC[s->what].name );
                tale.show( Tale::RELIC, s->what );
                _question = BUY;
            }
            else {
                h.takes( s->what );
                tale.say( false, "%s", RELIC[s->what].story );
                tale.show( Tale::RELIC, s->what );
                vanish( x, y );
            }
            return told();
        case A_SKELETON: {
            static const char REMAINS[] = "Skeleton\n\nYou come upon the remains of an unfortunate adventurer.  Searching through the tattered clothing, you find ";
            const bool first = !s->spent && s->many;
            s->spent = true;
            if ( !first )
                tale.say( false, "%snothing.", REMAINS );
            else if ( s->what == NO_RELIC ) {
                _kingdom[h.owner].funds[GOLD] += 1000;
                tale.say( false, "%s1000 gold", REMAINS );
                tale.show( GOLD, 1000 );
            }
            else if ( h.takes( s->what ) ) {
                tale.say( false, "%s%s", REMAINS, RELIC[s->what].name );
                tale.show( Tale::RELIC, s->what );
            }
            else { /* the original shows gold here and gives none */
                tale.say( false, "Treasure." );
                tale.show( GOLD, 1000 );
            }
            return told();
        }
        case A_GAZEBO:
            if ( s->heroes >> h.id & 1 )
                tale.say( false, "Gazebo\n\nAn old knight appears on the steps of the gazebo. \"I am sorry, my liege, I have taught you all I can.\"" );
            else {
                s->heroes |= uint64_t( 1 ) << h.id;
                tale.say( false, "Gazebo\n\nAn old knight appears on the steps of the gazebo. \"My liege, I will teach you all that I know to aid you in your travels.\"" );
                tale.show( Tale::LEARNT, 1000 );
                learn( h, 1000 );
            }
            return told();
        case A_WATERMILL:
        case A_WINDMILL: {
            const bool gold = kind == A_WATERMILL, some = s->week < now;
            if ( some ) {
                const int stuff = gold ? static_cast<int>( GOLD ) : s->what, many = !gold ? 2 : now ? 1000 : 500; /* the first week is only half a one */
                _kingdom[h.owner].funds[stuff] += many;
                s->week = static_cast<int16_t>( now );
                tale.say( false, "%s\n\nThe keeper of the mill announces: \"Milord, I have been working very hard to provide you with %s, come back next week for more.\"", gold ? "Mill" : "Windmill",
                          gold ? "this gold" : "these resources" );
                tale.show( stuff, many );
            }
            else
                tale.say( false, "%s\n\nThe keeper of the mill announces: \"Milord, I am sorry, there %s currently available. Please try again next week.\"", gold ? "Mill" : "Windmill", gold ? "is no gold" : "are no resources" );
            return told();
        }
        case AN_OBELISK: {
            const uint8_t eye = static_cast<uint8_t>( 1 << h.owner );
            tale.say( false, "Obelisk\n\n%s",
                      s->eyes & eye ? "You have already been to this obelisk."
                                    : "You come upon an obelisk made from a type of stone you have never seen before.  Staring at it intensely, the smooth surface suddenly changes to an inscription.  The inscription is a "
                                      "piece of a lost ancient map.  Quickly you copy down the piece and the inscription vanishes as abruptly as it had appeared." );
            if ( !( s->eyes & eye ) ) {
                const int before = piecesOf( h.owner );
                s->eyes |= eye;
                if ( _kingdom[h.owner].human )
                    puzzled = before;
                else
                    guess( h.owner );
            }
            return told();
        }
        case A_SHRINE:
            tale.say( false, "Shrine\n\nNestled in a small hidden shrine is an ancient wooden altar.  Upon the altar, a golden plaque bears an inscription with the secret to the ancient magical spell '%s'.%s", SPELL[s->what].name,
                      h.book ? "" : "  Unfortunately, you have no Magic Book to record the spell with." );
            if ( h.book ) {
                h.learn( s->what );
                tale.show( Tale::SPELL, s->what );
            }
            return told();
        case A_DEMON:
            if ( s->spent )
                tale.say( false, "Moisture congeals on the walls and trickles slowly down to the ground.  Except for the evidence of a battle, the cave is empty." );
            else {
                tale.say( true, "Daemon Cave\n\nThe cave is dank and musty.  Two large red eyes glow eerily within the blackness.  Do you wish to enter?" );
                _question = ENTER;
            }
            return told();
        case A_GRAVEYARD:
            tale.say( true, "Graveyard\n\nYou tentatively approach the burial ground of ancient warriors.  Do you want to search the graves?" );
            _question = ENTER;
            return told();
        case A_WRECK:
            tale.say( true, "Shipwreck\n\nThe rotting hulk of a great pirate ship creaks eerily as it is pushed against the rocks.  Do you wish to search the shipwreck?" );
            _question = ENTER;
            return told();
        case DRAGON_CITY:
            for ( int i = 0; i < _map->mines; ++i )
                if ( _map->mine[i].kind == THE_DRAGONS && _mineOwner[i] == static_cast<int8_t>( h.owner ) )
                    return next();
            tale.say( true, "Dragon City\n\nYou have reached Dragon City, famous for its wealth and danger. Do you wish to attack?" );
            _question = ENTER;
            return told();
        default:
            break;
        }

        /* the dwellings: some come for nothing, others want to be paid */
        switch ( kind ) {
        case A_LAMP:
            tale.say( true, "Genie Lamp\n\nYou stumble upon a dented and tarnished lamp lodged deep in the earth. Do you wish to rub the lamp?" );
            _question = HIRE_THEM;
            break;
        case A_TENT:
            tale.say( s->many > 0, "Tents\n\nA group of tattered tents, billowing in the sandy wind, beckons you.  %s",
                      s->many > 0 ? "Do you wish to have any nomads join you during your travels?" : "The tents are unoccupied.  Perhaps more nomads will be here later." );
            _question = HIRE_THEM;
            break;
        case A_WAGON:
            tale.say( s->many > 0, "Wagon\n\n%s",
                      s->many > 0 ? "Distant sounds of music and laughter draw you to a colorful wagon housing rogues. Do you wish to have any rogues join your army?"
                                  : "A colorful rogues' wagon stands empty here.  Perhaps more rogues will be here later." );
            _question = HIRE_THEM;
            break;
        default: {
            const char * const title = kind == A_HUT ? "Hut" : s->what == PEASANT ? "Thatched Hut" : "Cottage";
            static const char OF_DWARVES[] = "dwarves'";
            if ( s->many > 0 )
                tale.say( true, "%s\n\nA group of %s with a desire for greater glory wish to join you. Do you accept?", title, BREED[s->what].names );
            else
                tale.say( false, "%s\n\nAs you approach the %s dwelling, you notice that there is no one here.", title, s->what == DWARF ? OF_DWARVES : BREED[s->what].name );
            _question = JOIN_ME;
        }
        }
        if ( !tale.asks )
            _question = NO_QUESTION;
        else if ( _question == HIRE_THEM && !h.room( s->what ) ) {
            tale.say( false, NO_ROOM );
            _question = NO_QUESTION;
        }
        return told();
    }

    void World::answer( const bool yes )
    {
        const Question q = _question;
        _question = NO_QUESTION;
        if ( q == NO_QUESTION || chosen < 0 )
            return;
        Hero & h = _hero[chosen];
        int32_t & gold = _kingdom[h.owner].funds[GOLD];
        const auto say = [this]( const char * const text ) {
            tale.say( false, "%s", text );
            _told = true;
        };
        switch ( q ) {
        case KEEP_GOLD:
            if ( yes )
                gold += tale.value[0];
            else
                learn( h, tale.value[1] );
            break;
        case ENTER:
            if ( yes )
                enter( h, *_here );
            break;
        case PAY_RANSOM:
            if ( yes && gold >= RANSOM )
                gold -= RANSOM;
            else {
                _dies = true;
                if ( yes )
                    say( "Seeing that you do not have 2500 gold, the daemon slashes you with its claws, and the last thing you see is a red haze." );
            }
            break;
        case BUY:
            if ( yes && gold < PRICE )
                say( "You try to pay the leprechaun, but realize that you don't have 2000 gold.  The leprechaun stamps his foot and ignores you." );
            else {
                if ( yes ) {
                    gold -= PRICE;
                    h.takes( _here->what );
                    say( RELIC[_here->what].story );
                    tale.show( Tale::RELIC, _here->what );
                }
                else
                    say( "Insulted by your refusal of his generous offer, the leprechaun stamps his foot ferociously and vanishes." );
                if ( yes )
                    vanish( _here->x, _here->y );
                else {
                    if ( heard( _here->x, _here->y ) )
                        sound( "killfade.82m" );
                    _map->take( _here->x, _here->y );
                    touchCell( _here->x, _here->y, 1 );
                }
            }
            break;
        case JOIN_ME:
            if ( yes && !h.room( _here->what ) )
                say( NO_ROOM );
            else if ( yes ) {
                h.joins( _here->what, _here->many );
                _here->many = 0;
            }
            break;
        case HIRE_THEM:
            _hires = yes;
            break;
        default:
            break;
        }
    }

    void World::enter( Hero & h, Site & s )
    {
        if ( s.kind == A_DEMON ) {
            if ( !s.many ) { /* this cave stays a trap for whoever comes */
                tale.say( true, "You are captured by a large daemon.  He offers to let you free for 2500 gold, otherwise he will devour you.  Do you pay?" );
                _question = PAY_RANSOM;
                _told = true;
                return;
            }
            const bool relic = s.many == 3 && s.what != NO_RELIC && h.takes( s.what ), gold = !relic && s.many > 1;
            s.spent = true;
            tale.say( false, "A large daemon emerges from the shadows and you attack. After an exhausting battle, you emerge victorious and receive 1000 experience points%s.",
                      relic ? " and an artifact" : gold ? " and 2500 gold" : "" );
            if ( relic )
                tale.show( Tale::RELIC, s.what );
            if ( gold ) {
                _kingdom[h.owner].funds[GOLD] += RANSOM;
                tale.show( GOLD, RANSOM );
            }
            tale.show( Tale::LEARNT, 1000 );
            learn( h, 1000 );
            _told = true;
        }
        else if ( s.spent ) { /* who has any blessing or curse on him gets no other */
            if ( !h.blessed )
                h.blessed = s.kind == A_WRECK ? OF_WRECKS : OF_GRAVES;
            tale.say( false, "Upon defeating the ghosts you spend several hours %s and find nothing.  Such a despicable act reduces your army's morale.", s.kind == A_WRECK ? "sifting through the debris" : "searching the graves" );
            tale.show( Tale::BAD_MORALE, 0 );
            _told = true;
        }
        else
            _guarded = true;
    }

    void World::loot( Hero & h, Site & s )
    {
        if ( s.kind == DRAGON_CITY ) {
            for ( int i = 0; i < _map->mines; ++i )
                if ( _map->mine[i].kind == THE_DRAGONS )
                    _mineOwner[i] = static_cast<int8_t>( h.owner );
            flags();
            touchCell( s.x, s.y, 4 );
            tale.say( false, "Dragon City\n\nYou have conquered the mighty dragons. In homage to you, they offer 1000 gold a day to your cause, and will defend the city for you in case of attack." );
        }
        else if ( s.kind == AN_ARTIFACT ) {
            h.takes( s.what );
            tale.say( false, "Upon defeating the Rogues, you search their corpses and discover the %s.", RELIC[s.what].name );
            tale.show( Tale::RELIC, s.what );
            vanish( s.x, s.y );
        }
        else {
            static const int16_t GOLD_OF[4] = { 1000, 2000, 5000, 2000 };
            const int gold = s.kind == A_WRECK ? 2000 : GOLD_OF[s.many & 3];
            _kingdom[h.owner].funds[GOLD] += gold;
            s.spent = true;
            tale.say( false, "Upon defeating the ghosts you %s and find something!", s.kind == A_WRECK ? "sift through the debris" : "search the graves" );
            tale.show( GOLD, gold );
            if ( s.what != NO_RELIC && h.takes( s.what ) )
                tale.show( Tale::RELIC, s.what );
        }
        _told = true;
    }

    /* ---- those who want to be paid ---- */
    void World::costOf( const int kind, int32_t to[STUFFS] ) const
    {
        std::fill( to, to + STUFFS, 0 );
        to[GOLD] = kind == GENIE ? 650 : kind == NOMAD ? 200 : 50;
        to[GEMS] = kind == GENIE;
    }
    int World::mostToHire() const
    {
        if ( chosen < 0 || !_here )
            return 0;
        int32_t cost[STUFFS];
        costOf( _here->what, cost );
        int most = _here->many;
        for ( int i = 0; i < STUFFS; ++i )
            if ( cost[i] )
                most = std::min<int>( most, _kingdom[_hero[chosen].owner].funds[i] / cost[i] );
        return _hero[chosen].room( _here->what ) ? most : 0;
    }
    void World::hire( int many )
    {
        many = std::min( many, mostToHire() );
        if ( many <= 0 )
            return;
        Hero & h = _hero[chosen];
        int32_t cost[STUFFS];
        costOf( _here->what, cost );
        for ( int i = 0; i < STUFFS; ++i )
            _kingdom[h.owner].funds[i] -= cost[i] * many;
        h.joins( _here->what, many );
        _here->many = static_cast<int16_t>( _here->many - many );
        if ( _here->kind == A_LAMP && !_here->many )
            vanish( _here->x, _here->y );
    }

    /* ---- the town a signpost means: the nearest one on foot, over what is known, whatever stands in between ---- */
    int World::townNear( const Hero & h ) const
    {
        constexpr int CELLS = SIZE * SIZE;
        uint16_t * const cost = static_cast<uint16_t *>( bigAlloc( CELLS * sizeof( uint16_t ) ) );
        uint16_t * const line = static_cast<uint16_t *>( bigAlloc( CELLS * sizeof( uint16_t ) ) );
        uint8_t * const waits = static_cast<uint8_t *>( bigAlloc( CELLS ) );
        int best = -1;
        if ( cost && line && waits ) {
            std::fill( cost, cost + CELLS, 0xFFFF );
            memset( waits, 0, CELLS );
            const int start = h.x * SIZE + h.y;
            const uint8_t eye = static_cast<uint8_t>( 1 << h.owner );
            cost[start] = 0;
            line[0] = static_cast<uint16_t>( start );
            for ( int from = 0, n = 1; n; from = ( from + 1 ) % CELLS, --n ) {
                const int cell = line[from], x = cell / SIZE, y = cell % SIZE;
                waits[cell] = 0;
                for ( int d = 0; d < 8; ++d ) {
                    if ( !open( x, y, d ) )
                        continue;
                    const int to = cell + DX[d] * SIZE + DY[d], g = _map->ground( to / SIZE, to % SIZE ), step = g == SNOW || g == SWAMP ? 6 : g == DESERT ? 8 : 4, sum = cost[cell] + step + ( d & 1 ? step / 2 : 0 );
                    if ( ( !lifted && !( _seen[to] & eye ) ) || sum >= cost[to] )
                        continue;
                    cost[to] = static_cast<uint16_t>( sum );
                    if ( !waits[to] ) {
                        waits[to] = 1;
                        line[( from + n++ ) % CELLS] = static_cast<uint16_t>( to );
                    }
                }
            }
            int least = 0xFFFF;
            for ( int i = 0; i < _map->towns; ++i )
                if ( const Town & t = _map->town[i]; cost[t.x * SIZE + t.y] < least && heroAt( t.x, t.y ) < 0 ) {
                    least = cost[t.x * SIZE + t.y];
                    best = i;
                }
        }
        bigFree( cost );
        bigFree( line );
        bigFree( waits );
        return best;
    }

    /* ---- the right button ---- */
    void World::nameAt( const int x, const int y, char to[48] ) const
    {
        /* by the kind, the same for what is only looked at */
        static const char * const NAMES[61] = { "", "Alchemist Lab", "Signpost", "Buoy", "Skeleton", "Daemon Cave", "Treasure Chest", "Faerie Ring", "Campfire", "Fountain", "Gazebo", "Ancient Lamp", "Graveyard", "Straw Hut",
                                                "House", "Cabin", "Log Cabin", "Log Cabin", "Inn 1", "Inn 2", "Inn 3", "Inn 4", "Dragon City", "Lighthouse", "Waterwheel", "Mine", "Army Camp", "Obelisk", "Oasis", "Resource", "Rosebush",
                                                "", "Sawmill", "Shrine", "Shrine", "Shipwreck", "Statue", "Tree Stump", "Swan Pond", "Desert Tent", "Town", "Stone Liths", "Wagon Camp", "Well", "Whirlpool", "Windmill", "Oak Tree",
                                                "Megalith", "Artifact", "Nothing here", "", "", "Mountains", "Mountains", "Mountains", "Mountains", "Trees", "Trees", "Trees", "Trees", "Trees" };
        static const char * const GROUNDS[] = { "Ocean", "Grass", "Snow", "Swamp", "Lava", "Desert", "Dirt" };
        static const char * const STUFF[STUFFS] = { "Wood", "Mercury", "Ore", "Sulfur", "Crystal", "Gems", "Gold" };
        constexpr int SHAFT = 25; /* a mine is named by what it gives */
        const auto put = [to]( const char * const a, const char * const b = "" ) { snprintf( to, 48, "%s%s", a, b ); };
        if ( !Map::in( x, y ) )
            return put( "Border" );
        if ( !lifted && !( _seen[x * SIZE + y] >> me & 1 ) )
            return put( "Uncharted territory" );
        if ( const int i = heroAt( x, y ); i >= 0 )
            return put( HERO_NAMES[_hero[i].id] );
        if ( shipAt( x, y ) >= 0 )
            return put( "Ship" );
        const Cell & c = _map->at( x, y );
        if ( c.kind == A_MONSTER ) {
            const int n = c.amount & ~JOINS;
            return put( n < 5 ? "A few " : n < 10 ? "Several " : n < 20 ? "A pack of " : n < 50 ? "Lots of " : n < 100 ? "A Horde of " : "Zounds... ", BREED[c.sprite1 % CREATURES].names );
        }
        if ( c.kind == A_RESOURCE )
            return put( STUFF[std::clamp( c.sprite1 - PILE, 0, STUFFS - 1 )] );
        for ( int i = 0; i < _map->towns; ++i )
            if ( const Town & t = _map->town[i]; x >= t.x - 2 && x <= t.x + 1 && y >= t.y - 2 && y <= t.y && ( y == t.y || c.kind % 128 == 40 || c.group1 % 16 == TOWNS_ ) )
                return put( nameOf( t ) );
        const int kind = c.kind & 127;
        if ( kind == SHAFT || c.kind == A_CAVE ) {
            const Mine * near = nullptr;
            int least = 1 << 30;
            for ( int i = 0; i < _map->mines; ++i )
                if ( const Mine & m = _map->mine[i]; m.kind < STUFFS && ( m.x - x ) * ( m.x - x ) + ( m.y - y ) * ( m.y - y ) < least ) {
                    near = &m;
                    least = ( m.x - x ) * ( m.x - x ) + ( m.y - y ) * ( m.y - y );
                }
            if ( near && least < 10 )
                return near->kind == WOOD ? put( "Sawmill" ) : near->kind == MERCURY ? put( "Alchemist Lab" ) : put( STUFF[near->kind], " Mine" );
        }
        if ( kind < 61 && NAMES[kind][0] )
            return put( NAMES[kind] );
        put( GROUNDS[_map->ground( x, y )] );
    }
}
