/*
 * pico-heroes - see h4.h: what a map says of itself before the game: its name, its size, who plays and with whom.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "table.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        constexpr uint32_t READ = 12 * 1024, OUT = 24 * 1024; /* the longest of the game's own takes 5 KB */
    }

    bool MapHead::read( Bytes & b, MapWords * const words )
    {
        const uint8_t whole = maps;
        *this = {};
        maps = whole;
        version = static_cast<uint8_t>( b.u16() );
        if ( !b.ok || version < 20 || version > 29 ) {
            lastError = "the map is of a version that is not known";
            return false;
        }
        addition = static_cast<uint8_t>( version >= 28 ? b.u16() : 0 );
        size = static_cast<uint16_t>( b.u16() );
        levels = static_cast<uint8_t>( b.u8() );
        seed = b.u32();
        const uint32_t listed = b.u8();
        players = static_cast<uint8_t>( listed );
        for ( uint32_t i = 0; i < listed && b.ok; ++i ) {
            const uint32_t who = b.u8(), man = b.u8();
            b.take( 2 );
            const uint32_t kind = b.u8();
            if ( who < PLAYERS ) {
                kinds[who] = static_cast<uint8_t>( kind & 63 );
                playing = static_cast<uint8_t>( playing | 1 << who );
                human = static_cast<uint8_t>( human | ( man ? 1 : 0 ) << who );
            }
        }
        copy( name, sizeof name, word( b ) );
        level = static_cast<uint8_t>( std::min<uint32_t>( b.u8(), 4 ) );
        const Word about = word( b );
        b.u16();
        for ( int p = 0; p < PLAYERS; ++p )
            team[p] = static_cast<uint8_t>( PLAYERS + p ); /* on its own */
        const uint32_t n = b.u8();
        for ( uint32_t i = 0; i < n && b.ok; ++i ) {
            const uint32_t with = b.u8();
            for ( int p = 0; p < PLAYERS; ++p )
                if ( with >> p & 1 )
                    team[p] = static_cast<uint8_t>( i );
            teams = static_cast<uint8_t>( teams + ( ( with & human ) != 0 ) );
        }
        const Word loses = b.u8() ? word( b ) : Word{ "", 0 }, wins = b.u8() ? word( b ) : Word{ "", 0 };
        if ( words ) {
            copy( words->about, sizeof words->about, about );
            copy( words->loses, sizeof words->loses, loses );
            copy( words->wins, sizeof words->wins, wins );
        }
        usual = version < 25 || b.u8();
        const auto scene = [&]() {
            if ( b.u8() ) {
                b.u16();
                for ( int i = 0; i < 3; ++i )
                    word( b );
            }
        };
        if ( version >= 24 )
            scene(), scene();
        if ( version >= 27 )
            word( b );
        many = version >= 29 && b.u8();
        if ( !b.ok || size < 8 || size > 512 || levels < 1 || levels > 2 || !listed || listed > PLAYERS ) {
            lastError = "the map's head is damaged";
            return false;
        }
        return true;
    }

    /* in front of the packed map; its bytes, 0: not a map */
    uint32_t mapPacked( Bytes & b, int & maps )
    {
        const uint8_t * const sign = b.take( 10 );
        if ( !sign || memcmp( sign, "H4CAMPAIGN", 10 ) )
            return 0;
        b.u32();
        maps = 1;
        if ( !b.u8() )
            return b.ok ? static_cast<uint32_t>( b.end - b.p ) : 0;
        /* several of them */
        const uint32_t v = b.u16();
        word( b );
        if ( v >= 1 )
            word( b );
        if ( v >= 2 ) {
            if ( b.u8() )
                for ( uint32_t n = b.u16(); n-- && b.ok; )
                    word( b );
            b.u8();
        }
        if ( v >= 3 ) {
            const uint32_t pv = b.u16();
            if ( b.u8() ) { /* who one is: six colours with portraits */
                word( b );
                b.u8();
                for ( int i = 0; i < 6; ++i )
                    if ( b.u8() ) {
                        b.u32();
                        if ( pv >= 1 && b.u8() )
                            word( b ), word( b );
                    }
            }
        }
        maps = static_cast<int>( b.u16() );
        const uint32_t bytes = b.u32();
        b.take( 4 * ( maps - 1 ) );
        return b.ok ? bytes : 0;
    }

    /* only the beginning of the file is read */
    bool MapHead::open( const char * const file, MapWords * const words )
    {
        File * const f = h3::fileOpen( file, false );
        if ( !f ) {
            lastError = "no such map";
            return false;
        }
        const uint32_t n = std::min( h3::fileSize( f ), READ );
        uint8_t * const in = static_cast<uint8_t *>( bigAlloc( READ + OUT ) );
        bool ok = in && fileRead( f, 0, in, n );
        h3::fileClose( f );
        lastError = in ? "not a map of the game" : "no memory for the map's file";
        Bytes b( in, ok ? n : 0 );
        int count = 0;
        const uint32_t bytes = ok ? mapPacked( b, count ) : 0, here = std::min( bytes, static_cast<uint32_t>( b.end - b.p ) );
        ok = here > 18 && b.p[0] == 0x1F && b.p[1] == 0x8B;
        if ( ok ) {
            Bytes out( in + READ, h3::inflateSome( b.p, here, in + READ, OUT ) );
            ok = read( out, words );
            maps = static_cast<uint8_t>( std::min( count, 255 ) );
        }
        bigFree( in );
        return ok;
    }
}
