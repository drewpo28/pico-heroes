/*
 * pico-heroes3 - what the towns' special buildings do, and the weeks and months of the creatures. A part of world.cpp.
 * The numbers follow VCMI's config/factions and NewTurnProcessor (GPL-2.0-or-later) and the game's own bldgspec.txt.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
namespace h3
{
    namespace
    {
        enum Kin : uint8_t /* the towns by their types */
        {
            A_CASTLE,
            A_RAMPART,
            A_TOWER,
            AN_INFERNO,
            A_NECROPOLIS,
            A_DUNGEON,
            A_STRONGHOLD,
            A_FORTRESS,
            A_CONFLUX
        };
        bool stands( const Town & t, const Kin kin, const int id )
        {
            return t.type == kin && t.has & bit( id );
        }

        /* ---- weeks and months ---- */
        enum Week : uint8_t
        {
            WEEK_PLAIN,
            WEEK_OF,  /* five more of these */
            MONTH_OF, /* twice as many */
            PLAGUE,   /* half of all */
            WEEK_IMPS /* somebody has the Deity of Fire: fifteen more */
        };
        constexpr int IMP = 42;
        /* whose a month may be, and their pictures on the map; the imps come only for the Deity of Fire */
        constexpr int MONTHLIES = 13;
        const struct
        {
            uint8_t who;
            char def[13];
        } MONTHLY[MONTHLIES] = { { 4, "avwgrif.def" },   { 14, "avwcent0.def" }, { 20, "avwpega0.def" }, { 28, "avwgrem0.def" }, { 44, "avwgog0.def" },   { 60, "avwwigh.def" }, { 70, "avwtrog0.def" },
                              { 72, "avwharp0.def" }, { 85, "avwgobx0.def" }, { 86, "avwwolf0.def" }, { 100, "avwlizr.def" }, { 104, "avwdfly.def" }, { IMP, "avwimp0.def" } };
        Week weekOf( const int day, int & who ) /* the same whenever it is asked: nothing is kept */
        {
            who = NOBODY;
            const uint32_t week = static_cast<uint32_t>( day / 7 );
            if ( !week )
                return WEEK_PLAIN;
            for ( int i = 0; i < towns; ++i )
                if ( stands( town[i], AN_INFERNO, GRAIL ) ) {
                    who = IMP;
                    return WEEK_IMPS;
                }
            const uint32_t n = mix( 70001, week ) % 100;
            who = TOWNS[mix( 70002, week ) % TOWN_TYPES].creature[mix( 70003, week ) % LEVELS][0];
            if ( week % 4 == 0 ) {
                if ( n < 40 )
                    who = MONTHLY[mix( 70003, week ) % ( MONTHLIES - 1 )].who;
                return n < 40 ? MONTH_OF : n < 50 ? PLAGUE : WEEK_PLAIN;
            }
            return n < 25 ? WEEK_OF : WEEK_PLAIN;
        }
        void grow( Town & t, const int l, const int day ) /* a week of it */
        {
            int who;
            const Week week = weekOf( day, who );
            const bool his = TOWNS[t.type].creature[l][0] == who;
            int n = worldGrowth( t, l ), have = t.pool[l];
            if ( !n )
                return;
            n += week == WEEK_OF && his ? 5 : week == WEEK_IMPS && his ? 15 : 0;
            have = week == PLAGUE ? have / 2 : ( have + n ) * ( week == MONTH_OF && his ? 2 : 1 );
            t.pool[l] = static_cast<uint16_t>( std::min( have, 9999 ) );
        }
        /* The month's creatures come to the map: a group for each 200 free tiles of land, none beside others */
        void newcomers( const int day )
        {
            int who;
            const Week week = weekOf( day, who );
            if ( !day || day % 28 || ( week != MONTH_OF && week != WEEK_IMPS ) )
                return;
            int kind = 0;
            while ( kind < m->kinds && !( m->kind[kind].id == MONSTER && m->kind[kind].sub == who && m->kind[kind].def[0] ) )
                ++kind;
            if ( kind == m->kinds ) {
                Kind k = {};
                for ( const auto & c : MONTHLY )
                    if ( c.who == who )
                        memcpy( k.def, c.def, sizeof k.def );
                k.id = MONSTER;
                k.sub = static_cast<uint8_t>( who );
                k.type = 2;
                k.block[0] = k.visit[0] = 1;
                kind = m->addKind( k );
            }
            const int size = m->size, area = size * size * m->levels;
            uint8_t * const taken = static_cast<uint8_t *>( bigAlloc( area ) );
            if ( kind < 0 || !taken ) {
                bigFree( taken );
                return;
            }
            for ( int i = 0; i < area; ++i )
                taken[i] = m->tile[i].terrain > 7;
            int left = 0; /* free ones, those still before us */
            const auto take = [&]( const int x, const int y, const int z, const int around ) {
                for ( int ny = std::max( y - around, 0 ); ny <= std::min( y + around, size - 1 ); ++ny )
                    for ( int nx = std::max( x - around, 0 ); nx <= std::min( x + around, size - 1 ); ++nx )
                        if ( uint8_t & is = taken[tileOf( nx, ny, z )]; !is ) {
                            is = 1;
                            --left;
                        }
            };
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                if ( t.z == NOWHERE )
                    continue;
                const Kind & k = m->kind[t.kind];
                for ( int r = 0; r < 6 && r <= t.y; ++r )
                    for ( int c = 0; c < 8 && c <= t.x; ++c )
                        if ( ( k.block[r] | k.visit[r] ) >> c & 1 && t.x - c < size && t.y - r < size )
                            take( t.x - c, t.y - r, t.z, monster( k.id ) );
            }
            for ( int i = 0; i < person.heroes; ++i )
                if ( const Hero & h = person.list[i]; h.z != NOWHERE )
                    take( h.x, h.y, h.z, 0 );
            alive();
            left = 0;
            for ( int i = 0; i < area; ++i )
                left += !taken[i];
            int need = left / 200;
            const uint32_t was = seed;
            seed = mix( 73000, static_cast<uint32_t>( day ) );
            for ( int i = 0, slot = ofMap + SPARE_THINGS; i < area && need; ++i ) {
                if ( taken[i] )
                    continue;
                const bool here = random( left ) < need;
                taken[i] = 1;
                --left;
                if ( !here )
                    continue;
                while ( slot < m->things && m->thing[slot].z != NOWHERE ) /* the place of some who are no more */
                    ++slot;
                if ( slot == ofMap + SPARE_THINGS + NEWCOMERS )
                    break;
                const int x = i % size, y = i / size % size, z = i / ( size * size );
                const int many = creature[who].few + random( std::max( 1, creature[who].lots - creature[who].few + 1 ) );
                m->thing[slot] = { static_cast<uint8_t>( x ), static_cast<uint8_t>( y ), static_cast<uint8_t>( z ), 255, static_cast<uint16_t>( kind ), static_cast<uint16_t>( slot * 7 ),
                                   static_cast<uint16_t>( std::max( 1, many ) ), NO_EXTRA, 2 };
                m->things = std::max( m->things, slot + 1 );
                sceneThing( slot );
                take( x, y, z, 1 );
                --need;
            }
            seed = was;
            bigFree( taken );
            makeGround(); /* they stand in the way and watch */
        }
        void proclaim( const int day ) /* the astrologers, to the person */
        {
            int who;
            const Week week = weekOf( day, who );
            const bool month = day % 28 == 0;
            says( -1, week == WEEK_OF ? 134 : week == MONTH_OF ? 131 : week == PLAGUE ? 132 : week == WEEK_IMPS ? 135 : month ? 130 : 133 );
            place.file = "arraytxt.txt";
            place.bare = true;
            const uint32_t n = mix( 70004, static_cast<uint32_t>( day / 7 ) );
            if ( week == WEEK_PLAIN )
                place.word = month ? 30 + static_cast<int>( n % 12 ) : 43 + static_cast<int>( n % 15 );
            else if ( week != PLAGUE )
                for ( int i = 0; i < 2; ++i )
                    snprintf( place.about[i], sizeof place.about[i], "%s", creature[who].name );
            if ( week == WEEK_IMPS ) {
                snprintf( place.about[2], sizeof place.about[2], "+15" );
                snprintf( place.about[3], sizeof place.about[3], "%s", creature[IMP + 1].name );
                snprintf( place.about[4], sizeof place.about[4], "+15" );
            }
        }

        /* ---- what the buildings give by themselves ---- */
        void summon( Town & t, const int day ) /* the portal: some of the creatures the player's dwellings outside have */
        {
            int n = 0, who;
            for ( const uint8_t k : homesOf )
                n += k != 0;
            t.callers = 0;
            if ( !n )
                return;
            n = static_cast<int>( mix( t.thing, 71000 + static_cast<uint32_t>( day / 7 ) ) % static_cast<uint32_t>( n ) );
            int pick = 0;
            while ( !homesOf[pick] || n-- )
                ++pick;
            t.caller = static_cast<uint16_t>( pick );
            t.callers = static_cast<uint16_t>( std::max( 1, creature[pick].growth / ( weekOf( day, who ) == PLAGUE ? 2 : 1 ) ) );
        }
        void yardsWeek( Town & t, const int day ) /* the owner is the one played for */
        {
            t.drained = 0;
            if ( stands( t, A_RAMPART, SPECIAL_1 ) ) {
                static const uint8_t rare[4] = { MERCURY, SULFUR, CRYSTAL, GEMS };
                const uint32_t n = mix( t.thing, 72000 + static_cast<uint32_t>( day / 7 ) );
                t.spring = rare[n % 4];
                t.springs = static_cast<uint8_t>( 1 + n / 4 % 4 );
                w->have[t.spring] += t.springs;
            }
            if ( stands( t, A_RAMPART, SPECIAL_3 ) )
                w->have[GOLD] += w->have[GOLD] / 10;
            if ( stands( t, A_DUNGEON, SPECIAL_3 ) )
                summon( t, day );
        }

        /* ---- the windows in a town: another hero may do for the chosen one meanwhile ---- */
        int hostTown = -1, chosen = -1;
        int merchants() /* the more markets, the better the prices */
        {
            return hostTown < 0 ? STALL_MARKETS : std::max( 1, worldMarkets() );
        }
        Force * hosted() /* whose stacks the transformer takes: a hero's, or the garrison */
        {
            const Town & t = town[hostTown];
            const int visitor = worldVisitor( t );
            return visitor >= 0 ? w->list[visitor].army : guardOf( town[hostTown] );
        }
    }

    int worldPerk( const Hero & h, const int gift )
    {
        int n = 0;
        for ( int i = 0; i < towns && m; ++i ) {
            const Town & t = town[i];
            if ( t.owner != h.owner || t.owner > 7 )
                continue;
            if ( gift == RAISING )
                n += ( stands( t, A_NECROPOLIS, SPECIAL_2 ) ? 10 : 0 ) + ( stands( t, A_NECROPOLIS, GRAIL ) ? 20 : 0 );
            else if ( ( gift == MORALE && stands( t, A_CASTLE, GRAIL ) ) || ( gift == GOOD_LUCK && stands( t, A_RAMPART, GRAIL ) ) )
                n = 2;
        }
        return n;
    }

    void worldAtHome( FightSide & s, const Battle & b )
    {
        if ( !b.home )
            return;
        const Town & t = town[b.home - 1];
        const auto two = [&t]( const Kin kin, const int id ) { return stands( t, kin, id ) ? 2 : 0; };
        s.cheer = static_cast<int8_t>( s.cheer + two( A_CASTLE, SPECIAL_3 ) );
        s.tunnel = stands( t, A_STRONGHOLD, SPECIAL_1 );
        if ( !s.hero )
            return;
        s.fortune = static_cast<int8_t>( s.fortune + two( A_RAMPART, SPECIAL_2 ) );
        s.mana += stands( t, A_TOWER, GRAIL ) ? 150 : 0;
        s.power += two( AN_INFERNO, SPECIAL_2 ) + 6 * two( A_DUNGEON, GRAIL );
        s.attack += two( A_FORTRESS, SPECIAL_3 ) + 5 * two( A_FORTRESS, GRAIL ) + 10 * two( A_STRONGHOLD, GRAIL );
        s.defense += two( A_FORTRESS, SPECIAL_2 ) + 5 * two( A_FORTRESS, GRAIL );
    }

    int worldTownGives( const int n, int lines[4] )
    {
        int count = 0;
        Town & t = town[n];
        if ( t.owner != w->player )
            return 0;
        for ( const int who : { worldVisitor( t ), worldKeeper( t ) } ) {
            if ( who < 0 )
                continue;
            Hero & h = w->list[who];
            const auto told = [&]( const int line ) {
                if ( count < 4 )
                    lines[count++] = line;
                ++changes;
            };
            if ( stands( t, A_CASTLE, SPECIAL_2 ) && !h.stables && !h.boat ) {
                h.stables = true;
                h.points += 400;
                h.most += 400;
                told( 581 );
            }
            if ( stands( t, A_DUNGEON, SPECIAL_2 ) && !t.drained && h.mana < 2 * worldManaMost( h ) ) {
                h.mana = 2 * worldManaMost( h );
                t.drained = 1;
                told( 580 );
            }
            static const struct
            {
                Kin kin;
                uint8_t id;
                int8_t skill; /* -1: experience */
                int16_t line;
            } TEACHES[] = { { A_STRONGHOLD, SPECIAL_4, 0, 585 }, { A_FORTRESS, SPECIAL_1, 1, 586 }, { AN_INFERNO, SPECIAL_4, 2, 583 }, { A_TOWER, SPECIAL_4, 3, 582 }, { A_DUNGEON, SPECIAL_4, -1, 584 } };
            for ( const auto & k : TEACHES ) {
                bool was = !stands( t, k.kin, k.id ) || beens >= BEEN;
                for ( int i = 0; i < beens && !was; ++i )
                    was = been[i].thing == t.thing && been[i].hero == h.id;
                if ( was )
                    continue;
                been[beens++] = { t.thing, h.id };
                if ( k.skill < 0 )
                    wiser( h, worldLearnt( h, 1000 ) );
                else
                    ++h.skill[k.skill];
                told( k.line );
            }
        }
        return count;
    }

    bool worldYard( const Town & t, const int id, YardIs & what )
    {
        static const struct
        {
            Kin kin;
            uint8_t id;
            YardIs what;
        } YARDS[] = { { A_TOWER, SPECIAL_1, { STALL_BLACK, true } },      { A_DUNGEON, SPECIAL_1, { STALL_BLACK, true } },     { A_CONFLUX, SPECIAL_1, { STALL_BLACK, true } },
                      { A_CONFLUX, SPECIAL_2, { STALL_UNIVERSITY, true } }, { A_STRONGHOLD, SPECIAL_2, { STALL_FREELANCE, true } }, { A_NECROPOLIS, SPECIAL_3, { STALL_BONES, false } },
                      { A_DUNGEON, SPECIAL_3, { STALL_DWELLING, false } } };
        for ( const auto & y : YARDS )
            if ( t.type == y.kin && id == y.id ) {
                what = y.what;
                return true;
            }
        return false;
    }
    bool worldYardOpen( const int n, const int id )
    {
        YardIs is;
        const Town & t = town[n];
        const int visitor = worldVisitor( t );
        const bool market = id == MARKETPLACE; /* its other side */
        if ( market )
            is = { STALL_GIVE, false };
        if ( t.owner != w->player || !( t.has & bit( id ) ) || ( !market && !worldYard( t, id, is ) ) || ( is.guest && visitor < 0 ) )
            return false;
        openStall( is.kind, t.thing );
        stall.town = n;
        stall.building = static_cast<uint8_t>( id );
        worldBuilding( t, id, stall.name, sizeof stall.name, nullptr, 0 );
        hostTown = n;
        chosen = w->now;
        w->now = visitor >= 0 ? visitor : MOST_HEROES;
        return true;
    }
    void worldYardClose()
    {
        if ( hostTown < 0 )
            return;
        w->now = chosen;
        hostTown = chosen = -1;
        field.good = false;
        teach();
        ++changes;
    }

    int worldGates( const int from, int * to, const int most )
    {
        int n = 0;
        for ( int i = 0; i < towns && n < most; ++i )
            if ( i != from && town[i].owner == w->player && stands( town[i], AN_INFERNO, SPECIAL_3 ) && worldVisitor( town[i] ) < 0 )
                to[n++] = i;
        return n;
    }
    bool worldGate( const int from, const int n )
    {
        const int who = from < 0 ? -1 : worldVisitor( town[from] );
        if ( who < 0 || n < 0 || n >= towns || town[n].owner != w->player || worldVisitor( town[n] ) >= 0 || !stands( town[n], AN_INFERNO, SPECIAL_3 ) || !stands( town[from], AN_INFERNO, SPECIAL_3 ) )
            return false;
        worldSelect( who );
        if ( w->now != who )
            return false;
        moves( town[n].x, town[n].y, town[n].z );
        me().dir = 4;
        entered = n;
        teach();
        return true;
    }

    /* ---- the skeleton transformer ---- */
    const Force * worldStacks()
    {
        return hostTown < 0 ? me().army : hosted();
    }
    int worldBones( const int who )
    {
        static const uint8_t large[] = { 26, 27, 82, 83, 110, 111, 132, 133, 134, 135 }; /* the dragons and the hydras */
        if ( who >= CREATURES || NATURES[who].does & UNDEAD )
            return who;
        return std::find( large, large + sizeof large, who ) != large + sizeof large ? 68 : 56;
    }
    bool worldBonesMake( const int cell )
    {
        if ( hostTown < 0 || cell < 0 || cell >= ARMY )
            return false;
        Force & f = hosted()[cell];
        const int to = worldBones( f.who );
        if ( f.who == NOBODY || to == f.who )
            return false;
        f.who = static_cast<uint16_t>( to );
        return moved( true );
    }

    /* ---- artifacts sold to the merchants ---- */
    bool worldRelicRate( const int art, const int r, int & gives, int & gets )
    {
        gives = gets = 0;
        if ( !worldRelic( art ) || r < 0 || r >= RESOURCES )
            return false;
        char s[16];
        artifacts.cell( artNumber( static_cast<uint16_t>( art ) ) + 2, 1, s, sizeof s );
        const int part = std::min( merchants() + 3, 12 ), have = atoi( s ) * part, wants = 20 * worth( r ); /* twentieths */
        gives = 1;
        gets = std::max( 1, ( have + wants - 1 ) / wants );
        return true;
    }
    bool worldRelicSell( const int at, const int r )
    {
        int gives, gets;
        const uint16_t art = someone() ? artAt( me(), at ) : uint16_t( 0 );
        if ( !art || art & ART_LOCK || !worldRelicRate( art, r, gives, gets ) || !artTake( me(), at ) )
            return false;
        w->have[r] += gets;
        return moved( true );
    }

    void worldPond( const Town & t, int & what, int & many )
    {
        what = t.spring;
        many = t.springs;
    }
}
