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
            memset( static_cast<void *>( words->scene ), 0, sizeof words->scene );
        }
        usual = version < 25 || b.u8();
        for ( int i = 0; i < 2 && version >= 24; ++i )
            if ( b.u8() ) {
                b.u16();
                const Word text = word( b ), picture = word( b ), voice = word( b );
                if ( words ) {
                    Scene & s = words->scene[i];
                    copy( s.text, sizeof s.text, text );
                    copy( s.picture, sizeof s.picture, picture );
                    copy( s.voice, sizeof s.voice, voice );
                }
            }
        const Word carries = version >= 27 ? word( b ) : Word{ "", 0 };
        if ( words )
            copy( words->carries, sizeof words->carries, carries );
        many = version >= 29 && b.u8();
        if ( !b.ok || size < 8 || size > 512 || levels < 1 || levels > 2 || !listed || listed > PLAYERS ) {
            lastError = "the map's head is damaged";
            return false;
        }
        return true;
    }

    /* only the beginning of the file is read */
    bool MapHead::open( const char * const file, MapWords * const words )
    {
        Packed from;
        if ( !from.open( file ) )
            return false;
        const uint32_t here = std::min( from.bytes, READ );
        uint8_t * const in = static_cast<uint8_t *>( bigAlloc( READ + OUT ) );
        bool ok = in && here > 18 && fileRead( from.file, from.at, in, here );
        lastError = in ? "not a map of the game" : "no memory for the map's file";
        ok = ok && in[0] == 0x1F && in[1] == 0x8B;
        if ( ok ) {
            Bytes out( in + READ, h3::inflateSome( in, here, in + READ, OUT ) );
            ok = read( out, words );
            maps = static_cast<uint8_t>( std::min( from.maps, 255 ) );
        }
        bigFree( in );
        return ok;
    }
}
