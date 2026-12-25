/*
 * pico-heroes3 - a campaign's scenario: the heroes who come from an earlier one, what they may keep, and the bonus that was
 * chosen; a part of world.cpp. As VCMI has it. SPDX-License-Identifier: GPL-2.0-or-later
 */
namespace h3
{
    namespace
    {
        /* the strongest first */
        int might( const Hero & h )
        {
            return h.level + h.value( 0 ) + 2 * h.value( 1 ) + h.value( 2 );
        }
        bool stronger( const Hero & a, const Hero & b )
        {
            const int x = might( a ), y = might( b );
            return x != y ? x > y : a.level != b.level ? a.level > b.level : a.experience != b.experience ? a.experience > b.experience : a.id > b.id;
        }
        const Hero & front( const Veteran & v )
        {
            return *reinterpret_cast<const Hero *>( v.hero );
        }
        bool bitOf( const uint8_t * const bits, const int n )
        {
            return bits[n / 8] >> n % 8 & 1;
        }

        /* after findTargets(): the places for them become heroes' things, or go away */
        void marchPlaces()
        {
            coming = 0;
            const int kind = spareKind();
            struct
            {
                uint16_t thing;
                uint8_t rank;
            } strong[32];
            int ranks = 0;
            const auto comes = [&]( const int thing, const int who ) {
                Thing & t = m->thing[thing];
                int x, y;
                if ( coming == COMING || kind < 0 || !entrance( t, x, y ) )
                    return;
                t.x = static_cast<uint8_t>( x );
                t.y = static_cast<uint8_t>( y );
                t.kind = static_cast<uint16_t>( kind );
                come[coming++] = { static_cast<uint16_t>( thing ), static_cast<uint8_t>( who ) };
            };
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                if ( m->kind[t.kind].id != PLACE_FOR_HERO )
                    continue;
                const int id = t.amount & 255;
                if ( id == 255 && marching && t.owner == crusade.march.player && ranks < 32 )
                    strong[ranks++] = { static_cast<uint16_t>( i ), static_cast<uint8_t>( t.amount >> 8 ) };
                for ( int v = 0; v < veterans && marching && id != 255; ++v )
                    if ( veteran[v].awaited && front( veteran[v] ).id == id )
                        comes( i, v );
            }
            std::stable_sort( strong, strong + ranks, []( const auto & a, const auto & b ) { return a.rank > b.rank; } );
            int next = 0;
            for ( int v = 0; v < veterans && next < ranks; ++v ) /* they are in their order already */
                if ( !veteran[v].awaited && veteran[v].stage == crusade.march.from )
                    comes( strong[next++].thing, v );
            for ( int i = 0; i < m->things; ++i )
                if ( m->kind[m->thing[i].kind].id == PLACE_FOR_HERO )
                    m->thing[i].z = NOWHERE;
        }

        bool stays( const int art )
        {
            return crusade.march.keeps & KEEPS_ARTS || ( art < 144 && bitOf( crusade.march.arts, art ) );
        }
        /* he is on the way: what he may have still, and nothing of what the last scenario did to him */
        void marchHero( Hero & h, const Veteran & v )
        {
            const March & is = crusade.march;
            const uint8_t x = h.x, y = h.y, z = h.z, dir = h.dir, boat = h.boat, owner = h.owner;
            memset( &h, 0, sizeof h );
            memcpy( &h, v.hero, WAY );
            memcpy( &h.steps, v.hero + WAY, sizeof( Hero ) - BEHIND );
            h.x = x;
            h.y = y;
            h.z = z;
            h.dir = dir;
            h.owner = owner;
            h.town = NOWHERE;
            h.steps = h.at = 0;
            h.done = 0;
            h.walking = h.sleeps = false;
            rested( h );
            h.stables = h.drank = false;
            h.fly = h.wade = h.doors = h.disguise = h.visions = 0;
            if ( !( is.keeps & KEEPS_EXPERIENCE ) ) {
                h.experience = 40 + random( 50 );
                h.level = 1;
                h.noWisdom = h.noSchool = 0;
            }
            for ( int i = 0; i < 4 && !( is.keeps & KEEPS_PRIMARY ); ++i ) {
                char s[8];
                ranks.cell( 2 + h.type, 2 + i, s, sizeof s );
                h.skill[i] = static_cast<uint8_t>( atoi( s ) );
            }
            if ( !( is.keeps & KEEPS_ABILITIES ) ) {
                memset( h.able, 0, sizeof h.able );
                memcpy( h.able, h.facts().able, sizeof h.facts().able );
            }
            if ( !( is.keeps & KEEPS_SPELLS ) ) {
                h.book = false;
                memset( h.spells, 0, sizeof h.spells );
            }
            for ( int i = 0; i < WORN; ++i )
                if ( const int art = artNumber( artAt( h, i ) ); art && !stays( art ) )
                    artTake( h, i );
            for ( int i = h.packed; i--; )
                if ( !stays( artNumber( h.pack[i] ) ) )
                    artTake( h, PACK_PLACE + i );
            for ( const auto & k : { std::pair<int, int>{ BALLISTA, 4 }, { CART, 5 }, { TENT, 6 } } )
                if ( !stays( k.second ) )
                    h.machines &= static_cast<uint8_t>( ~machineBit( k.first ) );
            for ( Force & f : h.army )
                if ( f.who == NOBODY || !f.many || f.who >= 152 || !bitOf( is.creatures, f.who ) )
                    f = { NOBODY, 0 };
            if ( !guarded( h.army ) )
                usualArmy( h, true );
            h.boat = boat ? static_cast<uint8_t>( 1 + boatOf( h.type / 2 ) ) : 0;
            h.mana = worldManaMost( h );
            h.most = h.points = dayPoints( h );
        }
        const Veteran * comesAt( const int thing )
        {
            for ( int i = 0; i < coming && marching; ++i )
                if ( come[i].thing == thing )
                    return veteran + come[i].who;
            return nullptr;
        }
        /* the map has him too, but he is with those who come, or will be: somebody else stands there */
        bool replaced( const int id )
        {
            for ( int i = 0; i < coming && marching; ++i )
                if ( front( veteran[come[i].who] ).id == id )
                    return true;
            for ( int i = 0; i < veterans && marching; ++i )
                if ( veteran[i].awaited && front( veteran[i] ).id == id && bitOf( crusade.march.awaited, id ) )
                    return true;
            return false;
        }
        bool expected( const int id ) /* he is not for a tavern: a scenario is waiting for him */
        {
            return marching && ( bitOf( crusade.march.awaited, id ) || replaced( id ) );
        }

        void marchGift()
        {
            const Boon & g = crusade.march.gift;
            Hero * h = nullptr;
            for ( int i = 0; i < w->heroes; ++i )
                if ( Hero & o = w->list[i]; g.hero == o.id || ( g.hero == GIFT_STRONGEST && ( !h || stronger( o, *h ) ) ) )
                    h = &o;
            switch ( g.is ) {
            case GIFT_SPELL:
                if ( h && g.what < SPELLS ) {
                    h->book = true;
                    h->spells[g.what / 8] |= static_cast<uint8_t>( 1 << g.what % 8 );
                }
                break;
            case GIFT_CREATURE:
                if ( h && g.who < CREATURES )
                    join( h->army, g.who, g.many );
                break;
            case GIFT_ART:
            case GIFT_SCROLL:
                if ( h )
                    artGive( *h, static_cast<uint16_t>( g.is == GIFT_ART ? g.who : ART_SCROLL + g.what ) );
                break;
            case GIFT_PRIMARY:
                for ( int i = 0; i < 4 && h; ++i )
                    h->skill[i] = static_cast<uint8_t>( std::min( h->skill[i] + g.primary[i], 99 ) );
                break;
            case GIFT_ABILITY:
                if ( h && g.what < ABILITIES && g.level )
                    learn( *h, { g.what, std::min<uint8_t>( g.level, 3 ) } );
                break;
            case GIFT_GOODS:
                for ( int r = 0; r < RESOURCES; ++r )
                    if ( r == g.what || ( g.what == GOODS_COMMON && ( r == WOOD || r == ORE ) ) || ( g.what == GOODS_RARE && r != WOOD && r != ORE && r != GOLD ) )
                        w->have[r] = std::max<int>( 0, w->have[r] + g.many );
                break;
            case GIFT_BUILDING: {
                const Seat & s = m->seat[w->player];
                Town * t = nullptr;
                for ( int i = 0; i < towns; ++i )
                    if ( town[i].owner == w->player && ( !t || ( s.mainTown && town[i].x == s.at[0] && town[i].y == s.at[1] && town[i].z == s.at[2] ) ) )
                        t = town + i;
                if ( !t || g.what >= 48 )
                    break;
                uint8_t bits[6] = {};
                bits[g.what / 8] = static_cast<uint8_t>( 1 << g.what % 8 );
                const uint64_t was = t->has;
                t->has |= readBuilt( bits, TOWNS[t->type] );
                complete( *t );
                for ( int l = 0; l < LEVELS; ++l )
                    if ( t->has & ~was & bit( DWELLING + l ) )
                        t->pool[l] = static_cast<uint16_t>( worldGrowth( *t, l ) );
                break;
            }
            default:
                break;
            }
            for ( int i = 0; i < w->heroes; ++i ) {
                Hero & o = w->list[i];
                if ( o.id == YOG && crusade.march.odd & YOG_ARMED )
                    artGive( o, THE_ALLIANCE );
                o.mana = worldManaMost( o );
                o.most = o.points = dayPoints( o );
            }
        }
        /* what those had who found no place goes to the first of the others */
        void marchLeft()
        {
            if ( !w->heroes )
                return;
            static Hero h H3_COLD;
            for ( int v = 0; v < veterans; ++v ) {
                bool there = veteran[v].awaited || veteran[v].stage != crusade.march.from;
                for ( int i = 0; i < coming; ++i )
                    there |= come[i].who == v;
                if ( there )
                    continue;
                unpackHero( h, veteran[v].hero );
                for ( int i = PACK_PLACE + h.packed; i--; )
                    if ( const uint16_t art = i < WORN || i >= PACK_PLACE ? artAt( h, i ) : 0; artNumber( art ) && !( crusade.march.keeps & KEEPS_ARTS ) && stays( artNumber( art ) ) )
                        artGive( w->list[0], art );
            }
        }
        bool crusadeRight( const Crusade & c )
        {
            bool ok = c.file[0] && !c.file[sizeof c.file - 1] && !c.player[sizeof c.player - 1] && c.now < STAGES && c.wins <= STAGES && c.difficulty < 5 && c.march.player < 8;
            for ( int i = 0; i < STAGES; ++i )
                ok = ok && c.won[i] < STAGES && c.gift[i] <= GIFTS;
            return ok;
        }
    }

    void worldMarch( const bool on )
    {
        marching = on;
    }
    bool worldMarches()
    {
        return plays && marching;
    }
    Crusade & worldCrusade()
    {
        return crusade;
    }
    void worldCrusadeClear()
    {
        memset( &crusade, 0, sizeof crusade );
        veterans = 0;
    }
    bool worldNoMagic( const Hero & h )
    {
        return marching && crusade.march.odd & YOG_ALONE && h.id == YOG;
    }

    void worldVeterans( const int stage, const uint8_t awaited[20] )
    {
        int n = 0;
        for ( int i = 0; i < veterans; ++i ) /* it was won before, and played again: those are not true any more */
            if ( veteran[i].awaited || veteran[i].stage != stage )
                veteran[n++] = veteran[i];
        veterans = n;
        uint8_t order[MOST_HEROES];
        for ( int i = 0; i < person.heroes; ++i )
            order[i] = static_cast<uint8_t>( i );
        std::sort( order, order + person.heroes, []( const int a, const int b ) { return stronger( person.list[a], person.list[b] ); } );
        int usual = 0;
        for ( int i = 0; i < person.heroes; ++i ) {
            const Hero & h = person.list[order[i]];
            const bool named = h.id < 156 && bitOf( awaited, h.id );
            int at = veterans;
            for ( int k = 0; k < veterans && named; ++k )
                if ( veteran[k].awaited && front( veteran[k] ).id == h.id )
                    at = k;
            if ( at == VETERANS || ( !named && usual++ >= WANDERING ) )
                continue;
            veterans += at == veterans;
            Veteran & v = veteran[at];
            memset( &v, 0, sizeof v );
            v.player = person.player;
            v.stage = static_cast<uint8_t>( stage );
            v.awaited = named;
            packHero( v.hero, h );
        }
    }
    int worldVeteransOf( const int stage )
    {
        int n = 0;
        for ( int i = 0; i < veterans; ++i )
            n += stage == NO_STAGE ? veteran[i].awaited : !veteran[i].awaited && veteran[i].stage == stage;
        return n;
    }

    bool saveCrusade( const uint8_t * const p, const uint32_t n )
    {
        Chunk c, v;
        const uint8_t * const from = pieceOf( p, n, tag( "CAMP" ), c ), * const who = pieceOf( p, n, tag( "VETS" ), v );
        static Crusade to H3_COLD;
        memset( &to, 0, sizeof to );
        if ( !from || c.count != 1 || c.each > sizeof to || ( who && ( v.each > sizeof( Veteran ) || v.count > VETERANS ) ) )
            return false;
        memcpy( &to, from, c.each );
        if ( !crusadeRight( to ) )
            return false;
        crusade = to;
        memset( veteran, 0, sizeof veteran );
        veterans = who ? static_cast<int>( v.count ) : 0;
        for ( int i = 0; i < veterans; ++i ) {
            memcpy( veteran + i, who + i * v.each, v.each );
            if ( const Hero & h = front( veteran[i] ); h.id > 155 || h.type > 17 || h.packed > PACK || !h.level || h.name[sizeof h.name - 1] || h.rank[sizeof h.rank - 1] )
                return worldCrusadeClear(), false;
        }
        return true;
    }
    bool crusadeWrite( const SavePut put )
    {
        SaveHead head;
        memset( &head, 0, sizeof head );
        head.magic = SAVE_MAGIC;
        head.version = SAVE_VERSION;
        uint32_t sum = crc32( 0, nullptr, 0 );
        const auto add = [&]( const void * const from, const uint32_t n ) {
            sum = crc32( sum, static_cast<const Bytef *>( from ), n );
            return put( from, n );
        };
        const Chunk c = { tag( "CAMP" ), sizeof crusade, 1 }, v = { tag( "VETS" ), sizeof( Veteran ), static_cast<uint32_t>( veterans ) }, end = { DONE, sizeof sum, 1 };
        return add( &head, sizeof head ) && add( &c, sizeof c ) && add( &crusade, sizeof crusade ) && add( &v, sizeof v ) && add( veteran, sizeof( Veteran ) * v.count )
               && add( &end, sizeof end ) && put( &sum, sizeof sum );
    }
    bool crusadeRead( const uint8_t * const p, const uint32_t n )
    {
        SaveHead head;
        uint32_t sum;
        if ( n < sizeof head + sizeof( Chunk ) + 4 )
            return false;
        memcpy( &head, p, sizeof head );
        memcpy( &sum, p + n - 4, 4 );
        return saveRight( head ) && crc32( crc32( 0, nullptr, 0 ), p, n - 4 ) == sum && saveCrusade( p, n );
    }
}
