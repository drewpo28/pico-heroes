/*
 * pico-heroes3 - what the windows about the kingdom ask for: what the player owns, the quests he was told of, the obelisks,
 * how the players stand to each other. A part of world.cpp. The rules follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
namespace h3
{
    namespace
    {
        void seerNamed( const int i, char * const to, const uint32_t size )
        {
            seers.cell( 50 + static_cast<int>( mix( i, 4 ) % 48 ), 0, to, size );
        }
        void nameOfThing( const Thing & t, char * const to, const uint32_t size )
        {
            snprintf( to, size, "%s", nameOf( t ) );
        }
        /* his heroes, wherever they are kept now */
        template <class F>
        void eachHeroOf( const int p, F f )
        {
            static Hero h H3_COLD;
            if ( p == person.player )
                for ( int i = 0; i < person.heroes; ++i )
                    f( person.list[i] );
            else if ( w == &other && p == w->player )
                for ( int i = 0; i < w->heroes; ++i )
                    f( w->list[i] );
            else
                for ( const Kept & k : kept )
                    if ( k.player == p ) {
                        unpack( h, k );
                        f( h );
                    }
        }
        bool inGame( const int p )
        {
            return p == person.player || playing( p );
        }
        bool sameSide( const int a, const int b )
        {
            return a == b || ( m->team[a & 7] != 255 && m->team[a & 7] == m->team[b & 7] );
        }
        const int * goodsOf( const int p )
        {
            return p == person.player ? person.have : w == &other && p == w->player ? w->have : seat[p].have;
        }
        int obelisksOf( const int p ) /* his and his allies' */
        {
            int n = 0;
            for ( int k = 0; k < beens; ++k ) {
                if ( m->kind[m->thing[been[k].thing].kind].id != OBELISK )
                    continue;
                bool first = true;
                for ( int j = 0; j < k && first; ++j )
                    first = been[j].thing != been[k].thing;
                const auto theirs = [&]( const Been & o ) {
                    const int who = o.hero == 255 ? person.player : o.hero - 240;
                    return who >= 0 && who < 8 && sameSide( who, p );
                };
                bool any = false;
                for ( int j = k; j < beens && first && !any; ++j )
                    any = been[j].thing == been[k].thing && theirs( been[j] );
                n += any;
            }
            return n;
        }
    }

    namespace
    {
        void incomeOf( const int p, int sum[RESOURCES] ) /* a day */
        {
            static const uint8_t bring[RESOURCES] = { 2, 1, 2, 1, 1, 1, 10 };
            memset( sum, 0, RESOURCES * sizeof( int ) );
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                const Kind & k = m->kind[t.kind];
                if ( t.owner != p || t.z == NOWHERE || ( k.id != MINE && k.id != ABANDONED ) )
                    continue;
                const int what = abandoned( k ) ? std::max( t.amount - 1, 0 ) % RESOURCES : k.sub;
                sum[what] += what == GOLD ? 1000 : bring[what];
            }
            for ( int i = 0; i < towns; ++i ) {
                const Town & t = town[i];
                if ( t.owner != p )
                    continue;
                sum[GOLD] += worldTownIncome( t );
                if ( t.has & bit( SILO ) ) {
                    const int what = TOWNS[t.type].primary;
                    ++sum[what ? what : static_cast<int>( WOOD )];
                    sum[ORE] += !what;
                }
            }
            eachHeroOf( p, [&]( const Hero & h ) {
                if ( const int level = h.can( ESTATES ) )
                    sum[GOLD] += h.more( ESTATES, 125 << ( level - 1 ) );
                if ( const HeroFacts & f = h.facts(); f.craft == CRAFT_WEALTH )
                    sum[f.of[0]] += f.of[0] == GOLD ? 350 : 1;
                for ( int r = 0; r < RESOURCES; ++r )
                    sum[r] += h.gives( INCOME, r );
            } );
        }
    }

    void worldIncome( int sum[RESOURCES] )
    {
        incomeOf( w->player, sum );
    }

    void worldObelisks( int & seen, int & all )
    {
        all = 0;
        for ( int k = 0; k < m->things; ++k )
            all += m->kind[m->thing[k].kind].id == OBELISK;
        seen = obelisksOf( person.player );
    }

    bool worldGrailAt( int & x, int & y, int & z )
    {
        x = grail[0];
        y = grail[1];
        z = grail[2];
        return grail[3] != 0;
    }

    /* ---- the quests he was told of ---- */
    int worldQuests( uint16_t * const to, const int most )
    {
        int n = 0;
        for ( int k = 0; k < beens && n < most; ++k ) {
            const int i = been[k].thing;
            const Thing & t = m->thing[i];
            const uint8_t id = m->kind[t.kind].id;
            if ( been[k].hero != everyone() || ( id != SEER && id != QUEST_GUARD ) || t.z == NOWHERE || t.amount & DONE_WITH )
                continue;
            const Deed * const d = deedOf( i );
            if ( d && d->errand != NO_ERRAND && ( d->last < 0 || d->last > person.day ) )
                to[n++] = static_cast<uint16_t>( i );
        }
        return n;
    }

    void worldQuest( const int i, Quest & to )
    {
        const Thing & t = m->thing[i];
        const Deed & d = *deedOf( i );
        const bool guard = m->kind[t.kind].id == QUEST_GUARD;
        to.x = t.x;
        to.y = t.y;
        to.z = t.z;
        int x, y;
        if ( entrance( t, x, y ) ) {
            to.x = static_cast<uint8_t>( x );
            to.y = static_cast<uint8_t>( y );
        }
        to.days = d.last >= 0 ? d.last - person.day : 0;
        /* the words for what he wants are made where a place says them */
        static Said kept H3_COLD;
        kept = place;
        memset( place.about, 0, sizeof place.about );
        place.ask.options = 0;
        errandSaid( d );
        char form[120] = "", who[40] = "";
        seers.cell( 6 + 5 * ( d.errand - 1 ), 1 + static_cast<int>( mix( i, 3 ) % 3 ) + 3 * guard, form, sizeof form );
        if ( !form[0] ) /* the game has no words for this one */
            snprintf( form, sizeof form, guard ? "Fly the %%s flag to open gate" : "Come under the %%s flag to %%s" );
        if ( guard )
            nameOfThing( t, who, sizeof who );
        else
            seerNamed( i, who, sizeof who );
        const char * const hole[2] = { place.about[0], who };
        uint32_t n = 0;
        int k = 0;
        to.text[0] = 0;
        for ( const char * s = form; *s && n + 1 < sizeof to.text; ) {
            if ( s[0] != '%' || ( s[1] != 's' && s[1] != 'd' ) ) {
                to.text[n++] = *s++;
                to.text[n] = 0;
                continue;
            }
            n += static_cast<uint32_t>( snprintf( to.text + n, sizeof to.text - n, "%s", k < 2 ? hole[k] : "" ) );
            n = std::min<uint32_t>( n, sizeof to.text - 1 );
            ++k;
            s += 2;
        }
        place = kept;
        to.limit[0] = 0;
        if ( to.days ) {
            char left[80];
            seers.cell( 47, 1, left, sizeof left );
            if ( char * const at = strstr( left, "%d" ) )
                snprintf( to.limit, sizeof to.limit, "%.*s%d%s", static_cast<int>( at - left ), left, to.days, at + 2 );
        }
    }

    /* ---- what he owns on the map ---- */
    int worldHoldings( int mines[RESOURCES], Holding * const to, const int most )
    {
        int n = 0;
        memset( mines, 0, RESOURCES * sizeof( int ) );
        for ( int i = 0; i < m->things; ++i ) {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            if ( t.owner != person.player || t.z == NOWHERE )
                continue;
            int picture = -1; /* of flagport.def */
            switch ( k.id ) {
            case MINE:
            case ABANDONED:
                ++mines[abandoned( k ) ? std::max( t.amount - 1, 0 ) % RESOURCES : k.sub % RESOURCES];
                if ( abandoned( k ) )
                    picture = 85;
                break;
            case DWELLING_1:
                picture = k.sub;
                break;
            case DWELLING_4:
                picture = k.sub == 1 ? 81 : k.sub ? -1 : 86;
                break;
            case LIGHTHOUSE:
                picture = 82;
                break;
            case GARRISON:
            case GARRISON_2:
                picture = 83 + ( k.sub & 1 );
                break;
            case DOCK:
                picture = 87;
                break;
            default:
                break;
            }
            if ( picture < 0 )
                continue;
            int at = 0;
            while ( at < n && to[at].picture < picture )
                ++at;
            if ( at < n && to[at].picture == picture ) {
                ++to[at].count;
                continue;
            }
            if ( n == most )
                continue;
            for ( int j = n++; j > at; --j )
                to[j] = to[j - 1];
            to[at] = { static_cast<uint8_t>( picture ), 1, static_cast<uint16_t>( i ) };
        }
        return n;
    }
    void worldHoldingName( const Holding & of, char * const to, const uint32_t size )
    {
        nameOfThing( m->thing[of.thing], to, size );
    }

    /* ---- how the players stand to each other ---- */
    int worldTaverns()
    {
        int n = 0;
        for ( int i = 0; i < towns; ++i )
            n += town[i].owner == person.player && town[i].has & bit( TAVERN );
        return n;
    }

    void worldRanks( Ranks & to )
    {
        memset( &to, 0, sizeof to );
        for ( int p = 0; p < 8; ++p ) {
            if ( !inGame( p ) )
                continue;
            to.who[to.players] = static_cast<uint8_t>( p );
            int64_t v[RANK_KINDS] = {};
            const int * const have = goodsOf( p );
            v[RANK_GOLD] = have[GOLD];
            v[RANK_COMMON] = have[WOOD] + have[ORE];
            v[RANK_RARE] = have[MERCURY] + have[SULFUR] + have[CRYSTAL] + have[GEMS];
            v[RANK_OBELISKS] = obelisksOf( p );
            int sum[RESOURCES];
            incomeOf( p, sum );
            v[RANK_INCOME] = sum[GOLD];
            Best & best = to.best[to.players];
            best.hero = best.who = -1;
            int64_t most = -1;
            int dear = -1;
            const auto army = [&]( const Force * const f, const bool led ) {
                int64_t all = 0;
                for ( int i = 0; i < ARMY; ++i )
                    if ( f[i].who < CREATURES ) {
                        all += static_cast<int64_t>( creature[f[i].who].value ) * f[i].many;
                        if ( led && creature[f[i].who].value > dear ) {
                            dear = creature[f[i].who].value;
                            best.who = f[i].who;
                        }
                    }
                return all;
            };
            eachHeroOf( p, [&]( const Hero & h ) {
                ++v[RANK_HEROES];
                v[RANK_ARMY] += army( h.army, true );
                for ( int k = 0; k < WORN; ++k )
                    v[RANK_ARTS] += artNumber( h.worn[k] ) != 0;
                v[RANK_ARTS] += h.packed;
                if ( h.experience > most ) {
                    most = h.experience;
                    best.hero = h.id;
                    for ( int k = 0; k < 4; ++k )
                        best.skill[k] = static_cast<uint8_t>( h.value( k ) );
                    snprintf( best.name, sizeof best.name, "%s", h.name );
                }
            } );
            for ( int i = 0; i < towns; ++i )
                if ( town[i].owner == p ) {
                    ++v[RANK_TOWNS];
                    v[RANK_ARMY] += army( town[i].guard, false );
                }
            best.manner = p == person.player ? 4 : m->manner[p] & 3;
            for ( int k = 0; k < RANK_KINDS; ++k )
                to.value[k][to.players] = v[k];
            ++to.players;
        }
        for ( int k = 0; k < RANK_KINDS; ++k )
            for ( int i = 0; i < to.players; ++i ) { /* the same number, the same place; no place is left out */
                int place = 0;
                for ( int j = 0; j < to.players; ++j ) {
                    bool more = to.value[k][j] > to.value[k][i];
                    for ( int o = 0; o < j && more; ++o )
                        more = to.value[k][o] != to.value[k][j];
                    place += more;
                }
                to.place[k][i] = static_cast<uint8_t>( place );
            }
    }
}
