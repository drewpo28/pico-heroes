/*
 * pico-heroes - see h1.h: saved games. What has changed since the map's file was read goes to the file as it lies in memory: there are no
 * pointers in it, and the board and the PC lay it out alike. A head goes before it, with a sum of all the rest.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h1.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h1
{
    namespace
    {
        constexpr uint32_t MAGIC = 0x56533148, VERSION = 4; /* H1SV */

        void bytes( Ark & a, void * const p, const size_t n )
        {
            a.fits = a.fits && static_cast<size_t>( a.end - a.at ) >= n;
            if ( !a.fits )
                return;
            if ( a.writes )
                memcpy( a.at, p, n );
            else
                memcpy( p, a.at, n );
            a.at += n;
        }
        template <class T>
        void one( Ark & a, T & t )
        {
            static_assert( std::is_trivially_copyable_v<T> );
            bytes( a, &t, sizeof t );
        }
        uint32_t sumOf( const uint8_t * p, uint32_t n )
        {
            uint32_t s = 2166136261u;
            while ( n-- )
                s = ( s ^ *p++ ) * 16777619u;
            return s;
        }
    }

    bool gamePass( Ark & a, Map & m, World & w, Rival & r )
    {
        static_assert( sizeof( Hero ) == 116 && sizeof( Burg ) == 144 && sizeof( Kingdom ) == 40 && sizeof( World::Site ) == 24 && sizeof( Setup ) == 14, "a saved game would be another: VERSION" );
        /* the map */
        bytes( a, m._cell, SIZE * SIZE * sizeof( Cell ) );
        one( a, m.town );
        one( a, m.mine );
        one( a, m.towns );
        one( a, m.mines );
        one( a, m._seed );
        /* the world */
        one( a, w.setup );
        one( a, w.order );
        one( a, w.players );
        one( a, w.day );
        one( a, w.me );
        one( a, w.chosen );
        one( a, w._heroes );
        one( a, w._hero );
        one( a, w._ship );
        one( a, w._kingdom );
        one( a, w._townOwner );
        one( a, w._mineOwner );
        one( a, w._offer );
        one( a, w._whole );
        one( a, w._relics );
        one( a, w._townName );
        bytes( a, w._seen, SIZE * SIZE );
        bytes( a, w._burg, TOWNS * sizeof( Burg ) );
        bytes( a, w._free, HEROES * sizeof( Hero ) );
        const int sites = w._sites;
        one( a, w._sites );
        if ( const int has = w._sites; w._sites = sites, has != sites ) /* the same map has as many of them */
            return false;
        bytes( a, w._site, sites * sizeof( World::Site ) );
        one( a, w._buried );
        one( a, w._ultimate );
        one( a, w._lies );
        one( a, w._finder );
        /* what the computers have in mind */
        one( a, w._guess );
        one( a, w._trust );
        one( a, r._goal );
        one( a, r._wish );
        one( a, r._wishDay );
        if ( a.writes || !a.fits )
            return a.fits;

        w.setup.mission = std::min<uint8_t>( w.setup.mission, MISSIONS );
        w.setup.lord %= 4;
        if ( w.setup.mission )
            snprintf( m.name, sizeof m.name, "%s", missionOf( w.setup.mission ).title );
        const auto below = []( const int v, const int n ) { return v >= 0 && v < n; };
        bool ok = w.day > 0 && below( w.me, PLAYERS ) && below( w.players, PLAYERS + 1 ) && below( w._heroes, MOST_HEROES + 1 ) && w.chosen >= -1 && w.chosen < w._heroes && below( m.towns, TOWNS + 1 ) && below( m.mines, MINES + 1 ) && below( w._buried + 1, SIZE * SIZE + 1 ) && below( w._ultimate, RELICS );
        for ( const int g : w._guess )
            ok = ok && below( g + 1, SIZE * SIZE + 1 );
        for ( int i = 0; ok && i < w._heroes; ++i ) {
            const Hero & h = w._hero[i];
            ok = h.id < HEROES && h.owner < PLAYERS && h.side < ANY_SIDE && Map::in( h.x, h.y ) && h.relics <= BAG && h.spells <= SPELLS && h.boat <= SHIPS && h.dir < 8;
        }
        w._steps = w._at = w._progress = 0;
        w._walking = w._halt = w._arrives = false;
        w._siege = -1;
        w._here = nullptr;
        w._question = World::NO_QUESTION;
        w._jumped = w._told = w._grown = w._hires = w._dies = w._guarded = w._fighting = false;
        w.who = w.unearthed = w.puzzled = -1;
        w.advised = false;
        if ( ok )
            w.flags();
        w.touch( { 0, 0, WHOLE, WHOLE } );
        return ok;
    }

    uint32_t gameSave( uint8_t * const to, const uint32_t room, const char * const mapFile, const uint32_t when, Map & m, World & w, Rival & r )
    {
        if ( w.walking() || room < sizeof( SaveHead ) ) {
            lastError = "the game cannot be saved just now";
            return 0;
        }
        Ark a = { to + sizeof( SaveHead ), to + room, true, true };
        if ( !gamePass( a, m, w, r ) ) {
            lastError = "no memory for the saved game";
            return 0;
        }
        SaveHead h = {};
        h.magic = MAGIC;
        h.version = VERSION;
        h.size = static_cast<uint32_t>( a.at - to );
        h.sum = sumOf( to + sizeof h, h.size - sizeof h );
        snprintf( h.map, sizeof h.map, "%s", mapFile );
        snprintf( h.title, sizeof h.title, "%s", m.name );
        h.day = w.day;
        h.when = when;
        h.human = static_cast<uint8_t>( w.me );
        h.humans = w.setup.humans;
        h.mission = w.setup.mission;
        memcpy( to, &h, sizeof h );
        return h.size;
    }
    bool saveRight( const SaveHead & h )
    {
        return h.magic == MAGIC && h.version == VERSION && h.size > sizeof h && h.size <= SAVE_ROOM && !h.map[sizeof h.map - 1] && !h.title[sizeof h.title - 1];
    }
    bool gameLoad( const uint8_t * const from, const uint32_t n, Map & m, World & w, Rival & r )
    {
        SaveHead h;
        lastError = "this is not a saved game";
        if ( n < sizeof h )
            return false;
        memcpy( &h, from, sizeof h );
        if ( !saveRight( h ) || h.size != n || sumOf( from + sizeof h, n - sizeof h ) != h.sum )
            return false;
        Ark a = { const_cast<uint8_t *>( from ) + sizeof h, const_cast<uint8_t *>( from ) + n, false, true };
        return gamePass( a, m, w, r ) && a.at == a.end;
    }
}
