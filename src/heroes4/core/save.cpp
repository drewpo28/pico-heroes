/*
 * pico-heroes - see save.h.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "save.h"
#include "campaign.h"
#include "magic.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        constexpr uint32_t SIGN = 0x56533448, VERSION = 14, BEFORE = 10; /* 13 had no names of the persons, 12 one person, 11 no Journey, 10 no World::fame either */ /* H4SV */
        const char * const OTHER_VERSION = "This game was saved by another version.";
        uint32_t summed( uint32_t s, const uint8_t * p, uint32_t n )
        {
            while ( n-- )
                s = ( s ^ *p++ ) * 16777619u;
            return s;
        }
        constexpr uint32_t SUM_FROM = 2166136261u;
    }

    bool fileName( const char * s, const bool russian, char * const to, const size_t room )
    {
        size_t n = 0;
        for ( ; *s; ++s ) {
            const uint32_t c = static_cast<uint8_t>( *s );
            const uint32_t v = c < 0x80 ? ( c < 32 || strchr( "\\/:*?\"<>|", static_cast<int>( c ) ) ? '_' : c )
                               : !russian ? ( c < 0xA0 ? '_' : c )
                                          : ( c >= 0xC0 ? c - 0xC0 + 0x410 : c == 0xA8 ? 0x401 : c == 0xB8 ? 0x451 : '_' );
            if ( n + 3 > room )
                return to[0] = 0, false;
            if ( v >= 0x80 )
                to[n++] = static_cast<char>( 0xC0 | v >> 6 );
            to[n++] = static_cast<char>( v >= 0x80 ? 0x80 | ( v & 63 ) : v );
        }
        to[n] = 0;
        return n;
    }
    bool nameOfFile( const char * const s, const size_t many, const bool russian, char * const to, const size_t room )
    {
        size_t n = 0;
        to[0] = 0;
        for ( size_t i = 0; i < many; ++i ) {
            uint32_t v = static_cast<uint8_t>( s[i] );
            if ( v >= 0x80 ) {
                if ( ( v & 0xE0 ) != 0xC0 || i + 1 == many )
                    return to[0] = 0, false;
                v = ( v & 31 ) << 6 | ( static_cast<uint8_t>( s[++i] ) & 63 );
                v = !russian ? ( v >= 0xA0 && v < 0x100 ? v : 0 ) : v >= 0x410 && v < 0x450 ? v - 0x410 + 0xC0 : v == 0x401 ? 0xA8 : v == 0x451 ? 0xB8 : 0;
            }
            if ( !v || n + 1 >= room )
                return to[0] = 0, false;
            to[n++] = static_cast<char>( v );
        }
        to[n] = 0;
        return n;
    }

    void Ark::flush()
    {
        if ( held && ok ) {
            sum = summed( sum, room, held );
            ok = to( at, room, held );
            if ( !ok )
                lastError = "The card does not take the saved game.";
            at += held;
        }
        held = 0;
    }
    void Ark::bytes( void * const p, uint32_t n )
    {
        uint8_t * q = static_cast<uint8_t *>( p );
        while ( n && ok ) {
            if ( writes ) {
                const uint32_t k = std::min( n, ROOM - held );
                memcpy( room + held, q, k );
                held += k;
                q += k, n -= k;
                if ( held == ROOM )
                    flush();
                continue;
            }
            if ( taken == held ) {
                held = std::min( ROOM, end - at );
                taken = 0;
                ok = held && h3::fileRead( from, at, room, held );
                at += held;
                h3::alive();
                if ( !ok )
                    return;
            }
            const uint32_t k = std::min( n, held - taken );
            memcpy( q, room + taken, k );
            taken += k;
            q += k, n -= k;
        }
    }
    bool Ark::list( const uint32_t tag_, const uint32_t each, uint32_t & n )
    {
        uint32_t h[3] = { tag_, each, n };
        one( h );
        if ( ok && ( h[0] != tag_ || h[1] != each ) ) {
            lastError = OTHER_VERSION;
            ok = false;
        }
        n = h[2];
        return ok;
    }

    bool Fog::pass( Ark & a )
    {
        const uint32_t n = _map->cells() * _map->levels;
        uint32_t other = _other ? ( n >> 2 ) + 1 : 0;
        return a.all( tag( "SEEN" ), _cell, n ) && a.all( tag( "KNOW" ), _other, other ) && ( !_mans || a.all( tag( "MANS" ), _mans, n ) );
    }

    /* the world, and what it has changed of the map */
    bool World::pass( Ark & a )
    {
        static_assert( sizeof( Thing ) == 12 && sizeof( Place ) == 20 && sizeof( Band ) == 40 && sizeof( Hero ) == 96 && sizeof( Army ) == 44 && sizeof( Town ) == 160 && sizeof( Deeds ) == 52 && sizeof( State ) == 10 && sizeof( Diploma ) == 8 && sizeof( March ) == 28 && sizeof( Caravan ) == 40, "a saved game would be another: VERSION" );
        Map & m = *_map;
        uint32_t same[4] = { m.seed, m.things, m.places, m.cells() * m.levels };
        a.one( same );
        if ( a.ok && ( same[0] != m.seed || same[1] != m.things || same[2] != m.places || same[3] != m.cells() * m.levels ) ) {
            lastError = "The map of this game is another one now.";
            return a.ok = false;
        }
        if ( !a.all( tag( "THNG" ), m.thing, m.things ) || !a.all( tag( "PLCE" ), m.place, m.places ) || !a.grown( tag( "BAND" ), m.band, m.bands, 60000 ) || !a.grown( tag( "HERO" ), m.hero, m.heroes, HERO - 1u ) )
            return false;
        uint32_t models = m.models;
        if ( !a.list( tag( "MODL" ), sizeof *m.model, models ) || models > Map::MODELS )
            return a.ok = false;
        a.bytes( m.model, models * sizeof *m.model );
        m.models = models;

        a.one( funds );
        a.one( me );
        a.one( day );
        a.one( chosen );
        a.one( eye );
        if ( a.version >= 14 )
            a.one( setup );
        else { /* the names are the last of it, the persons before them */
            memset( setup.name, 0, sizeof setup.name );
            setup.persons = 0;
            a.bytes( &setup, offsetof( Setup, name ) - ( a.version < 13 ) );
        }
        a.one( ending );
        a.one( _chance );
        a.one( _keys );
        a.one( _outs );
        if ( a.version >= 13 )
            a.one( _fallen ), a.one( _was );
        else
            a.bytes( _fallen, 1 );
        a.one( _sails );
        a.one( _held );
        a.one( _sole );
        a.one( _usual );
        if ( !a.writes && m.heroes > _heroRoom ) {
            bigFree( _deeds );
            _deeds = static_cast<Deeds *>( bigAlloc( ( _heroRoom = m.heroes + 16 ) * sizeof( Deeds ) ) );
            if ( !_deeds ) {
                lastError = "no memory for the saved game";
                return a.ok = false;
            }
            memset( static_cast<void *>( _deeds ), 0, _heroRoom * sizeof( Deeds ) );
        }
        uint32_t armies = _armies;
        if ( !a.all( tag( "DEED" ), _deeds, m.heroes ) || !a.all( tag( "STAT" ), _state, m.places ) || !a.all( tag( "TOWN" ), _town, _towns ) || !a.all( tag( "HIRE" ), _hired, HEROES ) || !a.all( tag( "MRCH" ), _march, _room )
             || !a.list( tag( "ARMY" ), sizeof( Army ), armies ) || armies > static_cast<uint32_t>( _room ) )
            return a.ok = false;
        for ( uint32_t i = 0; i < armies && a.ok; ++i ) {
            Army b = _army[i];
            b.figure = -1; /* they are found again by dress() */
            a.one( b );
            if ( !a.writes )
                _army[i] = b;
        }
        _armies = static_cast<int>( armies );
        if ( !a.all( tag( "RELC" ), _relic, _relics ) || !a.grown( tag( "VIST" ), _visit, _visits, 1u << 20 ) || !a.grown( tag( "GIFT" ), _gift, _gifts, 1u << 20 ) || !a.grown( tag( "DIPL" ), _diploma, _diplomas, 1u << 20 ) )
            return false;
        if ( !passStage( a ) || !passSites( a ) )
            return a.ok = false;
        if ( !yard() || !a.grown( tag( "CARA" ), _convoys->list, _convoys->many, 1u << 12 ) ) /* who is made ready to go is none of them: then the game is not saved */
            return a.ok = false;
        for ( uint32_t i = 0; i < _convoys->many && a.ok; ++i )
            a.ok = _convoys->list[i].town < _towns && _convoys->list[i].from < m.things && _convoys->list[i].owner < PLAYERS;
        if ( !a.grown( tag( "CELL" ), _convoys->cell, _convoys->cells, 1u << 12 ) )
            return a.ok = false;
        for ( uint32_t i = 0; i < _convoys->cells && a.ok; ++i )
            a.ok = _convoys->cell[i].town < _towns && _convoys->cell[i].hero < m.heroes && _convoys->cell[i].owner < PLAYERS;
        uint32_t been = _been ? m.places + 1 : 0; /* what the computer's players remember */
        if ( !a.list( tag( "BEEN" ), 1, been ) || ( been && been != m.places + 1 ) )
            return a.ok = false;
        if ( been && !_been && !remembers() ) {
            lastError = "no memory for the saved game";
            return a.ok = false;
        }
        a.bytes( _been, been );
        if ( !a.writes && ( !a.ok || !_fog.open( m, setup.persons != 0 ) ) )
            return a.ok = false;
        if ( !_fog.pass( a ) )
            return a.ok;
        if ( a.version >= 11 ) {
            a.one( fame );
            a.one( cheated );
        }
        bool travels_ = _journey && _journey->is();
        if ( a.version >= 12 )
            a.one( travels_ );
        else
            travels_ = false;
        if ( !a.writes && _journey )
            _journey->clear();
        if ( travels_ && ( !_journey || !_journey->pass( a ) ) )
            return a.ok = false;
        if ( a.writes )
            return a.ok;
        const auto below = []( const int v, const int n ) { return v >= 0 && v < n; };
        a.ok = day > 0 && below( me, PLAYERS ) && below( eye, PLAYERS + 1 ) && chosen >= -1 && chosen < _armies;
        for ( int i = 0; a.ok && i < _armies; ++i ) {
            const Army & b = _army[i];
            a.ok = !b.there || ( b.at.level < m.levels && m.index( b.at.row, b.at.column ) >= 0 );
        }
        _kept = a.ok;
        return a.ok;
    }

    uint32_t gameSave( const Ark::Put to, const char * const mapFile, const uint32_t when, Map & m, World & w )
    {
        if ( w.walking() || w.turning() || w.acting() || w.against() != World::PEACE ) {
            lastError = "The game cannot be saved just now.";
            return 0;
        }
        SaveHead h = {};
        Ark a = { true, true, sizeof h, 0, 0, SUM_FROM, 0, nullptr, to, static_cast<uint8_t *>( bigAlloc( Ark::ROOM ) ), VERSION };
        if ( !a.room ) {
            lastError = "no memory for the saved game";
            return 0;
        }
        lastError = "The card does not take the saved game.";
        bool ok = to( 0, &h, sizeof h ) && w.pass( a );
        a.flush();
        bigFree( a.room );
        h.magic = SIGN;
        h.version = VERSION;
        h.size = a.at;
        h.sum = a.sum;
        h.when = when;
        h.day = w.day;
        snprintf( h.map, sizeof h.map, "%s", mapFile );
        snprintf( h.title, sizeof h.title, "%s", m.name );
        ok = ok && a.ok && to( 0, &h, sizeof h );
        return ok ? h.size : 0;
    }

    bool saveHead( const char * const file, SaveHead & h )
    {
        File * const f = h3::fileOpen( file, false );
        const uint32_t n = f ? h3::fileSize( f ) : 0;
        const bool ok = n > sizeof h && h3::fileRead( f, 0, &h, sizeof h ) && h.magic == SIGN && h.version >= BEFORE && h.version <= VERSION && h.size == n && !h.map[sizeof h.map - 1] && !h.title[sizeof h.title - 1];
        if ( f )
            h3::fileClose( f );
        return ok;
    }
    bool saveWhole( const char * const file )
    {
        SaveHead h;
        lastError = "This is not a saved game, or it is damaged.";
        if ( !saveHead( file, h ) )
            return false;
        uint8_t * const room = static_cast<uint8_t *>( bigAlloc( Ark::ROOM ) );
        File * const f = room ? h3::fileOpen( file, false ) : nullptr;
        uint32_t sum = SUM_FROM;
        bool ok = f != nullptr;
        for ( uint32_t at = sizeof h; ok && at < h.size; ) {
            const uint32_t k = std::min( Ark::ROOM, h.size - at );
            ok = h3::fileRead( f, at, room, k );
            sum = summed( sum, room, ok ? k : 0 );
            at += k;
            h3::alive();
        }
        if ( f )
            h3::fileClose( f );
        bigFree( room );
        return ok && sum == h.sum;
    }
    bool gameLoad( const char * const file, Map & m, World & w )
    {
        SaveHead h;
        lastError = "This is not a saved game, or it is damaged.";
        if ( !saveHead( file, h ) )
            return false;
        File * const f = h3::fileOpen( file, false );
        Ark a = { false, f != nullptr, sizeof h, 0, 0, 0, h.size, f, nullptr, static_cast<uint8_t *>( bigAlloc( Ark::ROOM ) ), h.version };
        const bool ok = f && a.room && w.pass( a ) && a.at == a.end && a.taken == a.held;
        if ( f )
            h3::fileClose( f );
        bigFree( a.room );
        (void)m;
        return ok;
    }
}
