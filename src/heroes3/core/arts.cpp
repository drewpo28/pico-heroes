/* pico-heroes - see arts.h. SPDX-License-Identifier: GPL-2.0-or-later */
#include "arts.h"

#include "words.h"
#include "world.h"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace h3
{
    namespace
    {
#include "arts.inc"
        struct Place
        {
            uint32_t at;
            char grade;
        };
        Place facts[ARTS] H3_COLD;
    }

    const ArtSet * artSet( const int number )
    {
        for ( const ArtSet & s : SETS )
            if ( s.whole == number )
                return &s;
        return nullptr;
    }

    int artGives( const int number, const Gift what, const int of )
    {
        int n = 0;
        if ( number > 0 && number < ARTS )
            for ( int i = GIFT_FIRST[number]; i < GIFT_FIRST[number + 1]; ++i )
                if ( GIFTS[i].what == what && ( of < 0 || GIFTS[i].of == of ) )
                    n += GIFTS[i].much;
        return n;
    }

    bool artOnWater( const int number )
    {
        return std::find( std::begin( ON_WATER ), std::end( ON_WATER ), number ) != std::end( ON_WATER );
    }

    uint32_t artPlaces( const int number )
    {
        return number > 0 && number < ARTS ? facts[number].at : 0;
    }
    char artClass( const int number )
    {
        return number > 0 && number < ARTS ? facts[number].grade : 'S';
    }

    /* the cells after the name and the price: a mark for each place, from the book's to the head's; then the class */
    void artRead( const uint8_t * p, const uint32_t n )
    {
        static const uint8_t PLACE[WORN] = { 17, 16, 15, 14, 13, 18, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 };
        memset( facts, 0, sizeof facts );
        int line = -2, cell = 0;
        Quotes q( p, n );
        for ( uint32_t i = 0; p && i < n && line < ARTS; ++i ) {
            const uint8_t c = p[i];
            if ( q.in( static_cast<char>( c ) ) || c == '"' )
                continue;
            if ( c == '\n' )
                ++line, cell = 0;
            else if ( c == '\t' )
                ++cell;
            else if ( line >= 0 && marked( static_cast<char>( c ) ) && cell >= 2 && cell < 2 + WORN )
                facts[line].at |= 1u << PLACE[cell - 2];
            else if ( line >= 0 && cell == 2 + WORN && c > ' ' )
                facts[line].grade = c == 0xD2 ? 'T' : static_cast<char>( c ); /* the Cyrillic letter that looks the same */
        }
        facts[0].at = 0;
    }

    /* ---- on a hero ---- */

    int Hero::gives( const int what, const int of ) const
    {
        int n = 0;
        for ( const uint16_t a : worn )
            if ( const int number = artNumber( a ) )
                n += artGives( number, static_cast<Gift>( what ), of );
        return n + ( what == MORALE || what == GOOD_LUCK || what == RAISING ? worldPerk( *this, what ) : 0 );
    }

    int Hero::value( const int i ) const
    {
        return std::max( i > 1 ? 1 : 0, skill[i] + gives( SKILL, i ) );
    }

    int Hero::more( const int what, const int much ) const
    {
        return facts().craft == CRAFT_SKILL && facts().of[0] == what ? much * ( 100 + 5 * level ) / 100 : much;
    }

    uint16_t artAt( const Hero & h, const int place )
    {
        if ( place >= PACK_PLACE )
            return place - PACK_PLACE < h.packed ? h.pack[place - PACK_PLACE] : 0;
        return place >= 0 && place < WORN && !( h.worn[place] & ART_LOCK ) ? h.worn[place] : 0;
    }

    /* the places of a combined one's other parts, bits; 0: there are not enough */
    static uint32_t takes( const Hero & h, const ArtSet & s, const int place )
    {
        uint32_t busy = 1u << place, others = 0;
        for ( int i = 0; i < WORN; ++i )
            busy |= h.worn[i] ? 1u << i : 0;
        int own = -1; /* the part whose place it is */
        for ( int i = 0; i < s.parts && own < 0; ++i )
            if ( artPlaces( s.part[i] ) >> place & 1 )
                own = i;
        for ( int i = 0; i < s.parts; ++i ) {
            const uint32_t may = i == own ? 0 : artPlaces( s.part[i] ) & ~busy;
            if ( i == own )
                continue;
            if ( !may )
                return 0;
            busy |= may & -may;
            others |= may & -may;
        }
        return others;
    }

    bool artFits( const Hero & h, const uint16_t art, const int place )
    {
        const int number = artNumber( art );
        if ( !number || place < 0 || place >= WORN || h.worn[place] || !( artPlaces( number ) >> place & 1 ) )
            return false;
        const ArtSet * const s = artSet( number );
        return !s || takes( h, *s, place );
    }

    bool artWear( Hero & h, const uint16_t art, const int place )
    {
        if ( !artFits( h, art, place ) )
            return false;
        if ( const ArtSet * const s = artSet( artNumber( art ) ) )
            for ( uint32_t others = takes( h, *s, place ); others; others &= others - 1 )
                h.worn[__builtin_ctz( others )] = static_cast<uint16_t>( ART_LOCK | place );
        h.worn[place] = art;
        return true;
    }

    uint16_t artTake( Hero & h, const int place )
    {
        const uint16_t art = artAt( h, place );
        if ( !art )
            return 0;
        if ( place >= PACK_PLACE ) {
            const int k = place - PACK_PLACE;
            memmove( h.pack + k, h.pack + k + 1, ( h.packed - k - 1 ) * sizeof h.pack[0] );
            h.pack[--h.packed] = 0;
            return art;
        }
        for ( uint16_t & w : h.worn )
            if ( w == ( ART_LOCK | place ) )
                w = 0;
        h.worn[place] = 0;
        return art;
    }

    static bool stow( Hero & h, const uint16_t art, int at )
    {
        if ( h.packed >= PACK )
            return false;
        at = std::max( 0, std::min<int>( at, h.packed ) );
        memmove( h.pack + at + 1, h.pack + at, ( h.packed - at ) * sizeof h.pack[0] );
        h.pack[at] = art;
        ++h.packed;
        return true;
    }

    bool artGive( Hero & h, const uint16_t art )
    {
        if ( !artNumber( art ) )
            return false;
        for ( int i = 0; i < WORN; ++i )
            if ( artWear( h, art, i ) )
                return true;
        return stow( h, art, h.packed );
    }

    bool artMove( Hero & a, const int from, Hero & b, const int to )
    {
        const uint16_t art = artAt( a, from );
        if ( !art || ( &a == &b && from == to ) || ( to < PACK_PLACE && b.worn[std::max( to, 0 ) % WORN] & ART_LOCK && !( &a == &b && b.worn[to] == ( ART_LOCK | from ) ) ) )
            return false;
        static Hero was[2] H3_COLD;
        was[0] = a;
        was[1] = b;
        artTake( a, from );
        bool ok;
        if ( to >= PACK_PLACE )
            ok = stow( b, art, to - PACK_PLACE );
        else {
            const uint16_t other = artTake( b, to );
            ok = artWear( b, art, to );
            if ( ok && other )
                ok = ( from < PACK_PLACE && artWear( a, other, from ) ) || ( from >= PACK_PLACE && stow( a, other, from - PACK_PLACE ) ) || stow( b, other, b.packed );
        }
        if ( !ok ) {
            a = was[0];
            b = was[1];
        }
        return ok;
    }

    /* where on him the parts are, bits; 0: not all of them */
    static uint32_t partsOf( const Hero & h, const ArtSet & s )
    {
        uint32_t all = 0;
        for ( int i = 0; i < s.parts; ++i ) {
            int at = 0;
            while ( at < WORN && ( h.worn[at] != s.part[i] || all >> at & 1 ) )
                ++at;
            if ( at == WORN )
                return 0;
            all |= 1u << at;
        }
        return all;
    }

    int artWhole( const Hero & h, const int place )
    {
        if ( place >= 0 && place < WORN && artAt( h, place ) )
            for ( const ArtSet & s : SETS )
                if ( partsOf( h, s ) >> place & 1 )
                    return s.whole;
        return 0;
    }

    bool artJoin( Hero & h, const int whole )
    {
        const ArtSet * const s = artSet( whole );
        uint32_t parts = s ? partsOf( h, *s ) : 0;
        if ( !parts )
            return false;
        static Hero was H3_COLD;
        was = h;
        const uint32_t places = parts;
        for ( ; parts; parts &= parts - 1 )
            artTake( h, __builtin_ctz( parts ) );
        for ( int pass = 0; pass < 2; ++pass ) /* where they were, if it may be */
            for ( int i = 0; i < WORN; ++i )
                if ( ( pass || places >> i & 1 ) && artWear( h, static_cast<uint16_t>( whole ), i ) ) {
                    h.book |= whole == 135; /* Titan's Thunder comes with one */
                    return true;
                }
        h = was;
        return false;
    }

    bool artSplit( Hero & h, const int place )
    {
        const ArtSet * const s = artSet( artNumber( artAt( h, place ) ) );
        if ( !s || h.packed + s->parts - 1 > PACK )
            return false;
        artTake( h, place );
        for ( int i = 0; i < s->parts; ++i ) {
            if ( place >= PACK_PLACE )
                stow( h, s->part[i], place - PACK_PLACE + i );
            else
                artGive( h, s->part[i] );
        }
        return true;
    }
}
