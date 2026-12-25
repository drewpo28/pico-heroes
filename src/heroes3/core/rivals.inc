/*
 * pico-heroes3 - the computer players on the map: a part of world.cpp. In his turn one sits where the person does (sitDown()),
 * so all the rules are the same for him; here is only what he wants. Done in small shares, the picture goes on.
 * The idea is that of VCMI's Nullkiller (GPL-2.0-or-later), much smaller: each hero goes to what is worth the most for its way.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
namespace h3
{
    namespace
    {
        constexpr uint64_t SHARE_US = 6000; /* of a frame */
        constexpr double SURE = 1.3; /* he attacks who is so much stronger */
        constexpr int ERRANDS = 24;  /* of a hero a day */
        enum Stage : uint8_t
        {
            HIS_TOWNS,
            HIS_HERO, /* the next one */
            HIS_FIELD, /* what can he reach */
            HIS_WALK
        };
        struct
        {
            Stage stage;
            int town, hero, errands;
            uint8_t x, y, z; /* where the hero began the errand */
            bool farther; /* there was nothing for him in the days next to come */
            uint8_t wings; /* a spell to go through the air or over the water: 1 what would he reach with it, 2 that was asked */
            bool ported;   /* he left where nothing was left for him */
            struct
            {
                uint8_t x, y, z;
            } tried[ERRANDS]; /* today */
        } ai;
        Fight quick H3_COLD; /* a battle nobody looks at */
        bool quicks;
        Haste haste;
        struct Beast
        {
            uint8_t x, y;
            uint16_t thing;
        };
        constexpr int BEASTS = 1200;
        Beast beast[BEASTS] H3_COLD; /* wild creatures of the hero's level that he knows of */
        int beasts;
        uint8_t wantsBoat, noSea; /* players: one of his has nothing to do on this shore and no boat; the sea was no use this week */
        uint8_t noPort;           /* nor was it to go to another town */
        uint16_t casts[TOWN_PORTAL + 1] H3_COLD;

        /* ---- how strong ---- */
        double powerOf( const Hero & h )
        {
            return armyStrength( h.army ) * leads( h );
        }
        int chief() /* his strongest hero */
        {
            int best = -1;
            double most = -1;
            for ( int i = 0; i < w->heroes; ++i )
                if ( const double p = powerOf( w->list[i] ); p > most ) {
                    most = p;
                    best = i;
                }
            return best;
        }
        /* who is disguised seems to have only the best of his creatures */
        double seems( const Hero & h )
        {
            if ( !h.disguise )
                return powerOf( h );
            int many = 0, value = 0;
            for ( const Force & f : h.army )
                if ( f.who < CREATURES ) {
                    many += f.many;
                    value = std::max( value, creature[f.who].value );
                }
            return double( many ) * value * leads( h );
        }
        double walls( const Town & t )
        {
            return t.has & bit( CASTLE ) ? 1.6 : t.has & bit( CITADEL ) ? 1.4 : t.has & bit( FORT ) ? 1.2 : 1;
        }
        double townPower( const int n )
        {
            const int k = keeperOf( n );
            if ( const Kept * const he = keptKeeper( n ) ) {
                unpack( rival, *he );
                return seems( rival ) * walls( town[n] );
            }
            return ( k >= 0 ? seems( person.list[k] ) : armyStrength( town[n].guard ) ) * walls( town[n] );
        }
        double heroPower( const int i )
        {
            const Hero & h = rivalHero( i );
            double p = seems( h );
            for ( int n = 0; n < towns; ++n )
                if ( town[n].x == h.x && town[n].y == h.y && town[n].z == h.z )
                    p = ( p + armyStrength( town[n].guard ) ) * walls( town[n] );
            return p;
        }
        double guardPower( const int i )
        {
            Force who[ARMY];
            return guardsOf( i, who ) ? armyStrength( who ) : 0;
        }
        /* those who watch a tile attack all at once, as far as he knows */
        double watchPower( const int x, const int y, const int but )
        {
            double sum = 0;
            for ( int k = 0; k < beasts; ++k )
                if ( std::abs( beast[k].x - x ) < 2 && std::abs( beast[k].y - y ) < 2 && beast[k].thing != but )
                    if ( const Thing & t = m->thing[beast[k].thing]; t.z != NOWHERE )
                        sum += double( creature[m->kind[t.kind].sub % CREATURES].value ) * herd( t );
            return sum;
        }

        /* ---- what is it worth to him, as if in gold; 0: nothing ---- */
        bool wasHere( const int i, const uint8_t who )
        {
            for ( int k = 0; k < beens; ++k )
                if ( been[k].thing == i && been[k].hero == who )
                    return true;
            return false;
        }
        /* how much stronger his army is with those of the town: what has no room takes the place of the weakest */
        double gain( const Force ( &army )[ARMY], const Force ( &town )[ARMY] )
        {
            const auto worth = []( const Force & a ) { return a.who < CREATURES ? double( creature[a.who].value ) * a.many : 0; };
            double have[ARMY], sum = 0;
            for ( int i = 0; i < ARMY; ++i )
                have[i] = worth( army[i] );
            for ( const Force & f : town ) {
                const double v = worth( f );
                bool with = v <= 0;
                for ( int i = 0; i < ARMY && !with; ++i )
                    if ( army[i].who == f.who ) {
                        have[i] += v;
                        sum += v;
                        with = true;
                    }
                if ( with )
                    continue;
                double & least = *std::min_element( have, have + ARMY );
                if ( v > least ) {
                    sum += v - least;
                    least = v;
                }
            }
            return sum;
        }
        double worthOf( const int i, const double power, const bool first )
        {
            const Thing & t = m->thing[i];
            const Kind & k = m->kind[t.kind];
            const Hero & h = me();
            const auto beats = [&]( const double them ) { return power > SURE * them; };
            if ( monster( k.id ) ) {
                const double them = double( creature[k.sub % CREATURES].value ) * herd( t );
                return beats( them ) ? 500 + them / 3 : 0; /* there is more behind him, as a rule */
            }
            if ( hero( k.id ) ) {
                if ( friendly( t.owner ) )
                    return 0;
                const double them = heroPower( i );
                if ( !beats( them ) )
                    return 0;
                double gate = 0; /* he stands before a town: it is open after him */
                const Hero & he = rivalHero( i );
                for ( int n = 0; n < towns; ++n )
                    if ( town[n].x == he.x && town[n].y == he.y && town[n].z == he.z )
                        gate = 30000;
                return 4000 + them / 4 + gate;
            }
            const auto fresh = [&] { return !( t.amount & EMPTY ); };
            const auto once = [&]( const double v ) { return wasHere( i, h.id ) ? 0 : v; };
            switch ( k.id ) {
            case RESOURCE:
                return watched( i ) && !beats( guardPower( i ) ) ? 0 : k.sub == GOLD ? 900 : k.sub == WOOD || k.sub == ORE ? 700 : 800;
            case ARTIFACT:
            case SCROLL: {
                if ( h.packed >= PACK - 1 || ( watched( i ) && !beats( guardPower( i ) ) ) )
                    return 0;
                const char c = k.id == SCROLL ? 'T' : artClass( k.sub );
                return c == 'R' ? 15000 : c == 'J' ? 8000 : c == 'N' ? 4000 : 2000;
            }
            case CAMPFIRE:
                return 1300;
            case CHEST:
                return 1800;
            case MINE:
            case ABANDONED: {
                if ( friendly( t.owner ) || !beats( guardPower( i ) ) )
                    return 0;
                const int what = abandoned( k ) ? std::max( t.amount - 1, 0 ) % RESOURCES : k.sub;
                return what == GOLD ? 9000 : what == WOOD || what == ORE ? 4000 : 3500;
            }
            case TOWN: {
                const int n = townOf( i );
                if ( n < 0 )
                    return 0;
                if ( town[n].owner == w->player ) { /* those who wait for a hero there */
                    const double more = first ? gain( h.army, town[n].guard ) : 0;
                    return more > 0.2 * power ? std::min( more, 12000.0 ) : 0;
                }
                return friendly( town[n].owner ) || !beats( townPower( n ) ) ? 0 : town[n].owner < 8 ? 30000 : 20000;
            }
            case DWELLING_1:
            case DWELLING_4: {
                const int who = dweller( i, 0 );
                if ( who == NOBODY )
                    return 0;
                if ( t.owner == w->player ) /* a creature must be paid, but for those of the first level */
                    return first && k.id == DWELLING_1 && t.amount && ( rankOf( who ) == 1 || w->have[GOLD] >= 2 * creature[who].cost[GOLD] ) && roomFor( me().army, who ) ? 0.5 * creature[who].value * t.amount : 0;
                return friendly( t.owner ) || !beats( guardPower( i ) ) ? 0 : 1500 + 0.5 * creature[who].value * waiting( t, 0 );
            }
            case CREATURE_BANK:
            case UTOPIA:
            case CRYPT:
            case PYRAMID:
                return fresh() && power > 2 * guardPower( i ) ? ( k.id == UTOPIA ? 25000 : 5000 ) : 0;
            case SHIPWRECK:
            case DERELICT:
                return h.boat && fresh() && power > 2 * guardPower( i ) ? 5000 : 0;
            case FLOTSAM:
                return 900;
            case SEA_CHEST:
                return 1800;
            case SURVIVOR:
                return 3000;
            case WINDMILL:
            case WATER_WHEEL:
            case MYSTICAL_GARDEN:
            case LEAN_TO:
            case CORPSE:
            case WAGON:
                return fresh() ? 800 : 0;
            case LEARNING_STONE:
                return once( 1500 );
            case ARENA:
                return once( 3000 );
            case CAMP:
            case TOWER_OF_DEFENSE:
            case STAR_AXIS:
            case GARDEN:
                return once( 2000 );
            case SCHOOL_OF_WAR:
            case SCHOOL_OF_MAGIC:
                return first && w->have[GOLD] >= 3000 ? once( 1200 ) : 0;
            case LIBRARY:
                return h.level + 2 * h.can( DIPLOMACY ) >= 10 ? once( 5000 ) : 0;
            case WITCH:
                return t.amount && !h.can( t.amount - 1 ) && ables( h ) < ABLE ? 1500 : 0;
            case WISE_MAN:
                return 1500;
            case TREE:
                return t.amount % 3 == 0 || ( t.amount % 3 == 1 ? w->have[GOLD] >= 5000 : w->have[GEMS] >= 15 ) ? once( first ? 3000 : 1000 ) : 0;
            case SHRINE_1:
            case SHRINE_1 + 1:
            case SHRINE_3: {
                const int id = t.amount - 1;
                return h.book && id >= 0 && id < SPELLS && !in( h.spells, id ) && spell[id].level <= 2 + h.can( WISDOM ) ? 700 : 0;
            }
            case PANDORA:
                return beats( guardPower( i ) ) ? 4000 : 0;
            case PRISON:
                return wanderers() < WANDERING && !crammed() ? 5000 : 0;
            case KEYMASTER:
                return key( k ) ? 0 : 2500;
            case BORDER_GUARD:
                return key( k ) ? 2000 : 0;
            case GATE:
            case MONOLITH:
            case MONOLITH_IN:
                return 200;
            default:
                return 0;
            }
        }

        /* ---- where to ---- */
        bool wasTried( const int x, const int y, const int z = me().z )
        {
            for ( int i = 0; i < ai.errands; ++i )
                if ( ai.tried[i].x == x && ai.tried[i].y == y && ai.tried[i].z == z )
                    return true;
            return false;
        }
        /* reach is counted this far; false: not all of it yet */
        bool fieldFar( const uint32_t limit, const uint64_t until )
        {
            while ( heapCount && heap[0] >> 32 <= limit ) {
                const int at = static_cast<int>( heap[0] & 0xFFFFFFFF );
                int most = 40;
                if ( heap[0] >> 32 != reach[at] )
                    pop();
                else
                    fieldRun( -1, most );
                if ( nowUs() >= until )
                    return false;
            }
            return true;
        }

        /* ---- the spells for the map ---- */
        bool mayCast( const int id )
        {
            const Hero & h = me();
            return worldKnows( h, id ) && h.mana >= spell[id].cost[worldMastery( h, id )] && ( spell[id].level < 2 || ( lands[tileOf( h.x, h.y, h.z )] & 127 ) != FIELD_CURSED );
        }
        /* far away with a spell: for something great, or when there is mana to come back */
        double atLeast( const int id )
        {
            return me().mana >= 2 * spell[id].cost[worldMastery( me(), id )] ? 700 : 2500;
        }
        void didCast( const int id )
        {
            ++casts[id];
#ifdef H3_TRACE
            printf( "    CAST p%d %s: %s at day %d, now %d,%d,%d mana %d points %d\n", w->player, me().name, spell[id].name, w->day, me().x, me().y, me().z, me().mana, me().points );
#endif
        }
        /* an enemy who is stronger than a town of his may come to it in a day or two, and he could beat him */
        bool threatened( const int n, const double power )
        {
            const Town & t = town[n];
            double own = armyStrength( t.guard );
            if ( const int k = worldKeeper( t ); k >= 0 )
                own += powerOf( w->list[k] );
            own *= walls( t );
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & o = m->thing[i];
                int x, y;
                if ( o.z != t.z || !hero( m->kind[o.kind].id ) || friendly( o.owner ) || !entrance( o, x, y ) || std::max( std::abs( x - t.x ), std::abs( y - t.y ) ) > 14 || dark( tileOf( x, y, t.z ) ) )
                    continue;
                if ( const double them = heroPower( i ); them > own && power > SURE * them )
                    return true;
            }
            return false;
        }
        /* what there is to do around a town */
        double around( const int n, const double power, const bool first )
        {
            double sum = 0;
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                int x, y;
                if ( t.z == town[n].z && entrance( t, x, y ) && x < m->size && y < m->size && std::max( std::abs( x - town[n].x ), std::abs( y - town[n].y ) ) <= 25 && !dark( tileOf( x, y, t.z ) )
                     && ( t.z != me().z || reach[y * m->size + x] == FAR ) )
                    sum += worthOf( i, power, first );
            }
            return sum;
        }
        /* Home through a portal: to those who wait for the strongest one, to a town in danger; idle: to where there is more
         * to do. It has to be better than the best that he found */
        bool homeward( const double power, const bool first, const bool idle, const double best )
        {
            const Hero & h = me();
            if ( h.boat || h.points < tires( TOWN_PORTAL ) || !mayCast( TOWN_PORTAL ) || ( idle && noPort >> w->player & 1 ) )
                return false;
            int all[64], to = -1;
            const int n = worldPortals( all, worldMastery( h, TOWN_PORTAL ) > 1 ? 64 : 1 );
            double most = best;
            for ( int i = 0; i < n; ++i ) {
                const Town & t = town[all[i]];
                if ( t.owner != w->player || heroAt( t.x, t.y, t.z, -1 ) >= 0 || figureAt( t.x, t.y, t.z ) >= 0 || wasTried( t.x, t.y, t.z ) )
                    continue;
                double value = 0;
                if ( idle ) {
                    value = around( all[i], power, first );
                    value = value < 2500 ? 0 : value;
                }
                else {
                    const double more = first ? gain( h.army, t.guard ) : 0;
                    value = ( more > 0.35 * power ? std::min( more, 12000.0 ) : 0 ) + ( threatened( all[i], power ) ? 30000 : 0 );
                }
                if ( const double v = 0.7 * value / ( 200 + tires( TOWN_PORTAL ) ); v > most ) { /* mana is worth something */
                    most = v;
                    to = all[i];
                }
            }
            if ( to < 0 )
                return false;
            ai.tried[ai.errands++] = { town[to].x, town[to].y, town[to].z };
            ai.ported |= idle;
            ai.farther = false;
            worldPortal( to );
            didCast( TOWN_PORTAL );
            return true;
        }
        /* ---- over the sea ---- */
        /* The shores: tiles between which one walks without a fight have the same number. Only for the moment: when there is no
         * memory for it he stays where he is */
        struct Shores
        {
            struct Aim
            {
                uint8_t x, y;
                uint16_t shore[3];
                double value;
            };
            static constexpr int AIMS = 32;
            uint16_t * shore;
            Aim aim[AIMS]; /* what is worth going to, the best ones */
            int aims = 0;

            explicit Shores( const int level ) : shore( static_cast<uint16_t *>( bigAlloc( m->size * m->size * 4 ) ) )
            {
                const int size = m->size, area = size * size;
                if ( !shore )
                    return;
                memset( shore, 0, area * 2 );
                uint16_t * const line = shore + area;
                uint16_t number = 0;
                const auto free = [&]( const int at ) { return !( ground[level + at] & ( DARK | WET | BLOCKED | VISIT | GUARDED ) ) && !shore[at]; };
                for ( int first = 0; first < area; ++first ) {
                    if ( !free( first ) )
                        continue;
                    int count = 0;
                    shore[first] = ++number;
                    line[count++] = static_cast<uint16_t>( first );
                    for ( int n = 1; count; ++n ) {
                        if ( !( n & 1023 ) )
                            alive();
                        const int at = line[--count], x = at % size, y = at / size;
                        for ( int d = 0; d < 8; ++d )
                            if ( const int nx = x + DX[d], ny = y + DY[d], to = ny * size + nx; nx >= 0 && ny >= 0 && nx < size && ny < size && free( to ) ) {
                                shore[to] = number;
                                line[count++] = static_cast<uint16_t>( to );
                            }
                    }
                }
            }
            ~Shores()
            {
                bigFree( shore );
            }
            Shores( const Shores & ) = delete;
            Shores & operator=( const Shores & ) = delete;

            void add( const int level, const int x, const int y, const double value )
            {
                Aim a = { static_cast<uint8_t>( x ), static_cast<uint8_t>( y ), {}, value };
                const uint16_t g = ground[level + y * m->size + x];
                int n = 0;
                for ( int d = -1; d < 8 && n < 3; ++d ) { /* from where one comes to it */
                    const int nx = x + ( d < 0 ? 0 : DX[d] ), ny = y + ( d < 0 ? 0 : DY[d] );
                    if ( nx < 0 || ny < 0 || nx >= m->size || ny >= m->size || ( g & NO_TOP && ny < y ) )
                        continue;
                    const uint16_t s = shore[ny * m->size + nx];
                    if ( s && s != a.shore[0] && s != a.shore[1] )
                        a.shore[n++] = s;
                }
                if ( !n )
                    return;
                if ( aims < AIMS )
                    aim[aims++] = a;
                else if ( Aim & least = *std::min_element( aim, aim + AIMS, []( const Aim & o, const Aim & p ) { return o.value < p.value; } ); least.value < value )
                    least = a;
            }
        };
        /* all on this level that he knows of and cannot walk to */
        void overseas( Shores & to, const double power, const bool first )
        {
            const int level = me().z * m->size * m->size;
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                int x, y;
                if ( t.z != me().z || !entrance( t, x, y ) || x >= m->size || y >= m->size )
                    continue;
                const int at = y * m->size + x;
                if ( reach[at] != FAR || ground[level + at] & ( DARK | WET ) )
                    continue;
                const double value = worthOf( i, power, first );
                if ( value < 700 || ( ground[level + at] & GUARDED && power <= SURE * watchPower( x, y, monster( m->kind[t.kind].id ) ? i : -1 ) ) )
                    continue;
                to.add( level, x, y, value );
            }
            alive();
        }
        enum Way : uint8_t
        {
            NO_WAY,
            A_WAY,
            ONCE_MORE /* a boat was built: there is more to choose from */
        };
        bool nearTo( const int x, const int y ) /* he can walk to a tile beside it */
        {
            for ( int d = 0; d < 8; ++d )
                if ( const int nx = x + DX[d], ny = y + DY[d]; nx >= 0 && ny >= 0 && nx < m->size && ny < m->size && reach[ny * m->size + nx] != FAR )
                    return true;
            return false;
        }
        /* nothing is left for him on this shore: to a boat, if there is something behind the sea */
        Way toSea( const uint32_t limit, const double power, const bool first, int & toX, int & toY )
        {
            const Hero & h = me();
            const uint8_t bit = static_cast<uint8_t>( 1 << w->player );
            if ( noSea & bit )
                return NO_WAY;
            const int area = m->size * m->size, level = h.z * area;
            int unknown = 0, water = 0;
            for ( int i = 0; i < area; ++i ) {
                unknown += ground[level + i] & DARK ? 1 : 0;
                water += ( ground[level + i] & ( DARK | WET ) ) == WET;
            }
            if ( water < 20 )
                return NO_WAY;
            bool wants = unknown > area / 5;
            if ( !wants ) {
                Shores there( level );
                if ( !there.shore )
                    return NO_WAY;
                overseas( there, power, first );
                double sum = 0;
                uint16_t * const coast = there.shore + area; /* a bit for each number: water beside it */
                memset( coast, 0, area * 2 );
                for ( int i = 0; i < area; ++i )
                    if ( const uint16_t s = there.shore[i] )
                        for ( int d = 0; d < 8; d += 2 )
                            if ( const int x = i % m->size + DX[d], y = i / m->size + DY[d]; x >= 0 && y >= 0 && x < m->size && y < m->size && ground[level + y * m->size + x] & WET )
                                coast[s / 16] |= static_cast<uint16_t>( 1 << s % 16 );
                for ( int i = 0; i < there.aims; ++i )
                    for ( const uint16_t s : there.aim[i].shore )
                        if ( s && coast[s / 16] >> s % 16 & 1 ) {
                            sum += there.aim[i].value;
                            break;
                        }
                wants = sum >= 2500;
            }
            if ( !wants )
                return NO_WAY;
            uint32_t least = limit;
            toX = -1;
            const auto nearer = [&]( const int x, const int y ) {
                if ( const uint32_t there = reach[y * m->size + x]; there < least && !wasTried( x, y ) ) {
                    least = there;
                    toX = x;
                    toY = y;
                }
            };
            bool waiting = false; /* one that he can walk to, but not today any more */
            for ( int i = 0; i < boats; ++i )
                if ( boat[i].z == h.z ) {
                    nearer( boat[i].x, boat[i].y );
                    waiting |= reach[boat[i].y * m->size + boat[i].x] <= limit;
                }
            if ( toX >= 0 )
                return A_WAY;
            if ( !waiting && mayCast( SUMMON_BOAT ) && ( boats || worldMastery( h, SUMMON_BOAT ) > 1 ) ) { /* one comes to him, at the water */
                const auto shore = [&]( const int x, const int y ) {
                    for ( int d = 0; d < 8; ++d )
                        if ( const int nx = x + DX[d], ny = y + DY[d]; nx >= 0 && ny >= 0 && nx < m->size && ny < m->size && ( ground[level + ny * m->size + nx] & ( DARK | WET | BLOCKED | VISIT ) ) == WET )
                            return true;
                    return false;
                };
                if ( shore( h.x, h.y ) && worldCast( SUMMON_BOAT ) == CAST_DONE ) {
                    didCast( SUMMON_BOAT );
                    return ONCE_MORE;
                }
                for ( int i = 0; i < area; ++i )
                    if ( reach[i] < least && !( ground[level + i] & ( DARK | WET | BLOCKED | VISIT | GUARDED ) ) && shore( i % m->size, i / m->size ) )
                        nearer( i % m->size, i / m->size );
                if ( toX >= 0 )
                    return A_WAY;
            }
            int x, y;
            for ( int n = 0; n < towns; ++n )
                if ( town[n].owner == w->player && town[n].z == h.z && town[n].has & ( 1ull << SHIPYARD ) && worldDockState( n, -1 ) == DOCK_CAN && dockPlace( n, -1, x, y ) == DOCK_CAN && nearTo( x, y ) && worldDockBuild( n, -1 ) )
                    return ONCE_MORE;
            for ( int i = 0; i < m->things; ++i )
                if ( const Thing & t = m->thing[i]; t.z == h.z && m->kind[t.kind].id == DOCK && worldDockState( -1, i ) == DOCK_CAN && entrance( t, x, y ) )
                    nearer( x, y );
            if ( toX >= 0 )
                return A_WAY;
            wantsBoat |= bit;
            return NO_WAY;
        }
        /* where he goes ashore: near to what is worth it; with nothing better, anywhere */
        void ashore( const uint32_t limit, const double power, const bool first, double & best, int & toX, int & toY )
        {
            const int area = m->size * m->size, level = me().z * area;
            const uint32_t start = static_cast<uint32_t>( me().most - me().points );
            Shores there( level );
            if ( there.shore )
                overseas( there, power, first );
            const bool any = ai.farther && best <= 0;
            for ( int i = 0; i < area; ++i ) {
                if ( reach[i] == FAR || reach[i] > limit || ground[level + i] & ( WET | VISIT | BLOCKED | GUARDED ) || !goal( level + i ) )
                    continue;
                const int x = i % m->size, y = i / m->size;
                if ( wasTried( x, y ) )
                    continue;
                double v = any ? 1e-3 / ( 200 + reach[i] ) : 0;
                for ( int k = 0; k < there.aims; ++k )
                    if ( const Shores::Aim & a = there.aim[k]; there.shore[i] == a.shore[0] || there.shore[i] == a.shore[1] || there.shore[i] == a.shore[2] )
                        v = std::max( v, a.value / ( 200 + reach[i] - start + 100 * std::max( std::abs( a.x - x ), std::abs( a.y - y ) ) ) );
                if ( v > best ) {
                    best = v;
                    toX = x;
                    toY = y;
                }
            }
            if ( any && best < 1e-3 ) /* there was nothing to look for */
                noSea |= static_cast<uint8_t>( 1 << w->player );
        }

        /* no way on foot, but it is near */
        bool throughDoor( const double power, const bool first )
        {
            const Hero & h = me();
            if ( h.boat || h.points < 2 * tires( DIMENSION_DOOR ) || !mayCast( DIMENSION_DOOR ) || h.doors >= std::max( 2, worldMastery( h, DIMENSION_DOOR ) + 1 ) )
                return false;
            const int level = h.z * m->size * m->size;
            Shores there( level );
            if ( !there.shore )
                return false;
            overseas( there, power, first );
            const double least = atLeast( DIMENSION_DOOR );
            double best = 0;
            int toX = -1, toY = 0;
            for ( int y = std::max( h.y - REACH_Y, 0 ); y <= std::min( h.y + REACH_Y, m->size - 1 ); ++y )
                for ( int x = std::max( h.x - REACH_X, 0 ); x <= std::min( h.x + REACH_X, m->size - 1 ); ++x ) {
                    const int at = y * m->size + x;
                    const uint16_t shore = there.shore[at];
                    if ( !shore || reach[at] != FAR || !stays( x, y, h.z ) || wasTried( x, y ) )
                        continue;
                    for ( int k = 0; k < there.aims; ++k )
                        if ( const Shores::Aim & a = there.aim[k]; a.value >= least && ( shore == a.shore[0] || shore == a.shore[1] || shore == a.shore[2] ) )
                            if ( const double v = a.value / ( 200 + 100 * std::max( std::abs( a.x - x ), std::abs( a.y - y ) ) ); v > best ) {
                                best = v;
                                toX = x;
                                toY = y;
                            }
                }
            if ( toX < 0 )
                return false;
            ai.tried[ai.errands++] = { static_cast<uint8_t>( toX ), static_cast<uint8_t>( toY ), h.z };
            ai.farther = false;
            worldCastAt( DIMENSION_DOOR, toX, toY );
            didCast( DIMENSION_DOOR );
            return true;
        }

        /* the way is chosen, or there is nothing for him */
        Way chooseWay( const uint32_t limit )
        {
            const Hero & h = me();
            const double power = powerOf( h );
            const bool first = chief() == w->now;
            const int area = m->size * m->size, level = h.z * area;
            const uint32_t start = static_cast<uint32_t>( h.most - h.points );
            double best = 0;
            int bestX = -1, bestY = 0;
            const auto offers = [&]( const int x, const int y, const double value, const int but ) {
                const int at = y * m->size + x;
                if ( value <= 0 || reach[at] == FAR || reach[at] > limit || !goal( level + at ) || wasTried( x, y ) )
                    return;
                const double v = value / ( 200 + reach[at] - start );
                if ( v <= best || ( ground[level + at] & GUARDED && power <= SURE * watchPower( x, y, but ) ) )
                    return;
                best = v;
                bestX = x;
                bestY = y;
            };
            beasts = 0;
            for ( int i = 0; i < m->things && beasts < BEASTS; ++i ) {
                const Thing & t = m->thing[i];
                int x, y;
                if ( t.z == h.z && monster( m->kind[t.kind].id ) && entrance( t, x, y ) && x < m->size && y < m->size && !dark( level + y * m->size + x ) )
                    beast[beasts++] = { static_cast<uint8_t>( x ), static_cast<uint8_t>( y ), static_cast<uint16_t>( i ) };
            }
            for ( int i = 0; i < m->things; ++i ) {
                const Thing & t = m->thing[i];
                int x, y;
                if ( t.z != h.z || !entrance( t, x, y ) || x >= m->size || y >= m->size )
                    continue;
                const uint32_t there = reach[y * m->size + x];
                if ( there == FAR || there > limit || ( x == h.x && y == h.y ) )
                    continue;
                if ( const int who = figureAt( x, y, t.z ); who >= 0 && who != i )
                    continue; /* he is to be beaten first */
                offers( x, y, worthOf( i, power, first ), monster( m->kind[t.kind].id ) ? i : -1 );
            }
            alive();
            /* what he does not know yet is worth something, too */
            static const int8_t ring[16][2] = { { 0, -5 }, { 2, -5 }, { 4, -3 }, { 5, -2 }, { 5, 0 }, { 5, 2 }, { 4, 3 }, { 2, 5 }, { 0, 5 }, { -2, 5 }, { -4, 3 }, { -5, 2 }, { -5, 0 }, { -5, -2 }, { -4, -3 }, { -2, -5 } }; /* the edge of what he sees from there */
            for ( int y = 0; y < m->size; ++y )
                for ( int x = y % 2; x < m->size; x += 2 ) {
                    const int at = y * m->size + x;
                    if ( reach[at] == FAR || reach[at] > limit || ground[level + at] & ( VISIT | GUARDED | BLOCKED ) )
                        continue;
                    int news = 0;
                    for ( const auto & r : ring )
                        if ( const int nx = x + r[0], ny = y + r[1]; nx >= 0 && ny >= 0 && nx < m->size && ny < m->size )
                            news += dark( level + ny * m->size + nx );
                    if ( x != h.x || y != h.y )
                        offers( x, y, 20.0 * news * news, -1 );
                }
            alive();
            if ( ai.wings == 1 ) {
                if ( best * ( 200 + ( bestX < 0 ? 0 : reach[bestY * m->size + bestX] - start ) ) < atLeast( h.fly ? FLY : WATER_WALK ) )
                    return NO_WAY;
            }
            else if ( homeward( power, first, false, best ) )
                return ONCE_MORE;
            else if ( h.boat )
                ashore( limit, power, first, best, bestX, bestY );
            else if ( bestX < 0 && ai.farther ) {
                if ( throughDoor( power, first ) )
                    return ONCE_MORE;
                if ( toSea( limit, power, first, bestX, bestY ) == ONCE_MORE ) {
                    ++ai.errands;
                    return ONCE_MORE;
                }
            }
#ifdef H3_TRACE
            if ( bestX < 0 && ai.farther ) {
                printf( "    p%d h%d %s at %d,%d,%d power %.0f stays;", w->player, w->now, h.name, h.x, h.y, h.z, power );
                for ( int k = 0; k < beasts; ++k )
                    if ( reach[beast[k].y * m->size + beast[k].x] <= limit )
                        printf( " %d,%d: %.0f", beast[k].x, beast[k].y, double( creature[m->kind[m->thing[beast[k].thing].kind].sub % CREATURES].value ) * herd( m->thing[beast[k].thing] ) );
                printf( "\n" );
            }
#endif
            if ( bestX < 0 )
                return NO_WAY;
#ifdef H3_TRACE
            printf( "    p%d h%d %s at %d,%d,%d points %d power %.0f -> %d,%d worth %.0f reach %u ground %x\n", w->player, w->now, h.name, h.x, h.y, h.z, h.points, power, bestX, bestY, best * ( 200 + reach[bestY * m->size + bestX] - start ), reach[bestY * m->size + bestX] - start, ground[level + bestY * m->size + bestX] );
#endif
            ai.tried[ai.errands++] = { static_cast<uint8_t>( bestX ), static_cast<uint8_t>( bestY ), h.z };
#ifdef H3_TRACE
            if ( h.boat ? !( ground[level + bestY * m->size + bestX] & WET ) : ground[level + bestY * m->size + bestX] & MOORED )
                printf( "    SEA p%d %s %s at day %d, %d,%d -> %d,%d\n", w->player, h.name, h.boat ? "ashore" : "aboard", w->day, h.x, h.y, bestX, bestY );
#endif
            findPath( bestX, bestY );
            return A_WAY;
        }

        /* ---- the towns ---- */
        /* the first thing to build on the way to this one that he can pay for; NOTHING */
        int buildable( const Town & t, const int id, const int deep = 0 )
        {
            switch ( worldBuildState( t, id ) ) {
            case CAN:
                return id;
            case NEEDS:
                for ( int k = 0; k < BUILDINGS && deep < 6; ++k )
                    if ( worldMissing( t, id ) >> k & 1 )
                        if ( const int n = buildable( t, k, deep + 1 ); n != NOTHING )
                            return n;
                return NOTHING;
            default:
                return NOTHING;
            }
        }
        void buildIn( const int n )
        {
            if ( wantsBoat >> w->player & 1 ) {
                if ( town[n].has & bit( SHIPYARD ) && worldDockBuild( n, -1 ) )
                    wantsBoat &= static_cast<uint8_t>( ~( 1 << w->player ) );
                else if ( const int what = buildable( town[n], SHIPYARD ); what != NOTHING ) {
                    sceneThing( town[n].thing );
                    worldBuild( n, what );
                    return;
                }
            }
            static const uint8_t wish[] = { TOWN_HALL, DWELLING, DWELLING + 1, TAVERN, DWELLING + 2, MAGE_GUILD, CITY_HALL, DWELLING + 3, CITADEL, MAGE_GUILD + 1, DWELLING + 4, CAPITOL, DWELLING + 5, CASTLE,
                                            MAGE_GUILD + 2, DWELLING + 6, HORDE_1, HORDE_2,
                                            DWELLING_UP + 6, DWELLING_UP + 5, DWELLING_UP + 4, DWELLING_UP + 3, DWELLING_UP + 2, DWELLING_UP + 1, DWELLING_UP, SILO, MAGE_GUILD + 3, MARKETPLACE, BLACKSMITH, MAGE_GUILD + 4, SPECIAL_4, SPECIAL_1, SPECIAL_2, SPECIAL_3 };
            for ( const int id : wish )
                if ( const int what = buildable( town[n], id ); what != NOTHING ) {
                    sceneThing( town[n].thing ); /* a fort is seen */
                    worldBuild( n, what );
                    return;
                }
        }
        void hireIn( const int n )
        {
            const Town & t = town[n];
            const int keep = wantsBoat >> w->player & 1 ? BOAT_GOLD : 0;
            for ( int l = LEVELS; l--; ) {
                const int who = TOWNS[t.type].creature[l][t.has >> ( DWELLING_UP + l ) & 1];
                int many = t.pool[l];
                for ( int r = 0; r < RESOURCES; ++r )
                    if ( creature[who].cost[r] )
                        many = std::min( many, std::max( w->have[r] - ( r == GOLD ? keep : 0 ), 0 ) / creature[who].cost[r] );
                worldRecruit( n, l, who, many );
            }
            for ( const Force & f : town[n].guard ) /* the others learn */
                worldImproveHere( f, -1, n );
            for ( int i = 0; i < w->heroes; ++i )
                if ( worldTownOf( i ) == n )
                    for ( const Force & f : w->list[i].army )
                        worldImproveHere( f, i, n );
        }
        void heroIn( const int n )
        {
            int own = 0;
            for ( int i = 0; i < towns; ++i )
                own += town[i].owner == w->player;
            const int most = std::min( 2 + own, m->size > 72 ? 5 : 4 );
            const Town & t = town[n];
            if ( w->heroes >= most || w->have[GOLD] < ( w->heroes > 1 ? HERO_COST + 2000 : HERO_COST ) || !( t.has & bit( TAVERN ) ) || crammed() || heroAt( t.x, t.y, t.z, -1 ) >= 0 )
                return;
            for ( Kept & k : kept ) /* one of his who fled waits there */
                if ( k.player == 8 + w->player ) {
                    unpack( w->offer[0], k );
                    w->offered[0] = true;
                    k.player = 255;
                    break;
                }
            if ( !w->offered[0] )
                offer( 0, true, true );
            worldHire( n, 0 );
        }
        /* the hero has what the town has: into his army, or for those of his that are worth less */
        void gather( const int n )
        {
            Hero & h = me();
            if ( chief() != w->now )
                return;
            for ( Force & f : town[n].guard ) {
                if ( f.who >= CREATURES || !f.many )
                    continue;
                if ( Force * const to = roomFor( h.army, f.who ) ) {
                    *to = { f.who, static_cast<uint16_t>( std::min( ( to->who == NOBODY ? 0 : to->many ) + f.many, 65535 ) ) };
                    f = { NOBODY, 0 };
                    continue;
                }
                Force * least = h.army;
                const auto worth = []( const Force & a ) { return double( creature[a.who].value ) * a.many; };
                for ( Force & a : h.army )
                    if ( worth( a ) < worth( *least ) )
                        least = &a;
                if ( worth( f ) > worth( *least ) )
                    std::swap( f, *least );
            }
            field.good = false;
        }
        /* a rich one buys an artifact for the strongest hero */
        void trinket( const int n )
        {
            YardIs is;
            if ( chief() != w->now || !worldYard( town[n], SPECIAL_1, is ) || is.kind != STALL_BLACK || !worldYardOpen( n, SPECIAL_1 ) )
                return;
            stalls = false;
            for ( int i = WARES; i--; )
                if ( const int art = worldWare( town[n].thing, i ); art && worldWarePrice( art, GOLD ) + 6000 < w->have[GOLD] ) {
                    worldWareBuy( town[n].thing, i, GOLD );
                    break;
                }
            worldYardClose();
        }
        /* two of them meet: the stronger one leads the army, the other keeps a creature */
        void share( Hero & a, Hero & b )
        {
            Hero &to = powerOf( a ) >= powerOf( b ) ? a : b, &from = &to == &a ? b : a;
            for ( int i = 0; i < ARMY; ++i ) {
                Force & f = from.army[i];
                Force * const place = f.who < CREATURES ? roomFor( to.army, f.who ) : nullptr;
                if ( !place )
                    continue;
                int stacks = 0;
                for ( const Force & o : from.army )
                    stacks += o.who < CREATURES;
                const int many = f.many - ( stacks < 2 );
                if ( !many )
                    continue;
                *place = { f.who, static_cast<uint16_t>( std::min( ( place->who == NOBODY ? 0 : place->many ) + many, 65535 ) ) };
                f.many = static_cast<uint16_t>( f.many - many );
                if ( !f.many )
                    f = { NOBODY, 0 };
            }
            field.good = false;
        }

        /* ---- what the places ask ---- */
        int answer()
        {
            const int i = place.thing, last = std::max( place.ask.options - 1, 1 );
            const bool first = chief() == w->now;
            switch ( place.kind ) {
            case SELLS:
                return w->have[GOLD] >= 2 * feeOf( i ) ? 0 : last;
            case FLEES: /* what they had with them is lost, if they go */
                return powerOf( me() ) > SURE * creature[m->kind[m->thing[i].kind].sub % CREATURES].value * herd( m->thing[i] ) ? 0 : last;
            case CHEST:
                return first && w->have[GOLD] >= 2500;
            case ARTIFACT:
            case CREATURE_BANK:
            case DWELLING_4:
            case PANDORA:
                return powerOf( me() ) > SURE * guardPower( i ) ? 0 : last;
            case FACTORY:
                return first && w->have[GOLD] > 8000 ? 0 : last;
            case CARTOGRAPHER:
            case TOMB:
                return last;
            default:
                return 0;
            }
        }
        int liked( const Able & a )
        {
            static const uint8_t like[ABILITIES] = { 5, 7, 9, 3, 2, 1, 6, 5, 2, 4, 2, 1, 8, 5, 3, 4, 3, 6, 1, 4, 3, 2, 10, 10, 3, 4, 4, 2 };
            return like[a.what % ABILITIES] + 3 * ( a.level > 1 );
        }
        /* something waits for him, and is done; false: nothing does */
        bool settle()
        {
            if ( const Rise * const n = nextRise() ) {
                worldRose( n->choices > 1 && liked( n->choice[1] ) > liked( n->choice[0] ) );
                return true;
            }
            if ( met >= 0 ) {
                share( me(), w->list[met] );
                met = -1;
                return true;
            }
            if ( stalls ) {
                stalls = false;
                if ( stall.kind == STALL_DOCK && worldDockBuild( -1, stall.thing ) )
                    wantsBoat &= static_cast<uint8_t>( ~( 1 << w->player ) );
                for ( int s = 0; s < 4 && stall.kind == STALL_DWELLING; ++s ) {
                    int many = 0;
                    const int who = worldDwelling( stall.thing, s, many );
                    for ( int r = 0; r < RESOURCES && who < CREATURES; ++r )
                        if ( creature[who].cost[r] )
                            many = std::min( many, w->have[r] / creature[who].cost[r] );
                    if ( who < CREATURES && many > 0 )
                        worldDwellingHire( stall.thing, s, many );
                }
                spare.thing = NO_EXTRA;
                return true;
            }
            if ( entered >= 0 ) {
                const int n = entered;
                entered = -1;
                if ( town[n].owner == w->player ) {
                    buildIn( n );
                    hireIn( n );
                    gather( n );
                    int lines[4];
                    worldTownGives( n, lines );
                    trinket( n );
                    if ( w->have[GOLD] >= 1500 )
                        worldBuyBook( w->now );
                }
                return true;
            }
            if ( queued || place.tells || place.kind ) {
                queued = 0;
                place.tells = deaf = false;
                if ( place.kind && someone() )
                    worldAnswer( answer() );
                else
                    place.kind = 0;
                return true;
            }
            return false;
        }

        /* ---- a battle that nobody sees ---- */
        void quickOn( const uint64_t until )
        {
            if ( !quicks ) {
                FightSide s[2] = { fightSide( me() ), battle.hero ? fightSide( *battle.hero ) : FightSide{} };
                worldAtHome( s[1], battle );
                for ( int i = 0; i < 2; ++i ) {
                    memcpy( s[i].army, battle.army[i], sizeof s[i].army );
                }
                quick.begin( s[0], s[1], battle.ground, battle.field, battle.seed, battle.siege, battle.around );
                quicks = true;
                haste = {};
            }
            if ( !fightOut( quick, haste, until ) )
                return;
            quicks = fights = false;
            Force left[2][ARMY];
            noArmy( left[0] );
            noArmy( left[1] );
            const bool won = quick.winner == 0;
            quick.remains( !won, left[!won] );
            const int gained = bounty( battle.army[won], left[won] );
            if ( battle.hero ) {
                uint8_t learnt[SPELLS];
                const int n = eagleEye( quick, !won, won ? me() : *battle.hero, learnt );
                spent( quick.side[0].mana, quick.side[1].mana, won, learnt, n );
            }
            else
                me().mana = quick.side[0].mana;
            const Outcome lost = quick.fled ? BATTLE_FLED : BATTLE_LOST;
            fought( won ? BATTLE_WON : lost, left[0], left[1], won ? worldLearnt( me(), gained ) : 0, won ? 0 : gained, won ? lost : BATTLE_WON );
            if ( !fights )
                boardBack();
        }

        /* ---- the turn ---- */
        bool shown( const Hero & h ) /* to the person */
        {
            const auto sees = [&h]( const int x, const int y ) {
                return x >= 0 && y >= 0 && x < m->size && y < m->size && worldSeen( x, y, h.z );
            };
            return prefs.enemy < 3 && ( sees( h.x, h.y ) || ( h.at < h.steps && sees( h.path[h.at].x, h.path[h.at].y ) ) );
        }
        void nextOne() /* a player; after the last one a new day */
        {
            bool dawns = false;
            int n = 0;
            do {
                turn = ( turn + 1 ) % 8;
                dawns |= turn == dayFirst;
            } while ( !( turn == person.player && !( outs >> turn & 1 ) ) && !playing( turn ) && ++n < 8 );
            if ( human( turn ) ) {
                const bool another = turn != person.player;
                if ( another )
                    takeBoard( turn );
                boardOf = NO_PLAYER;
                offMap();
                turning = false;
                for ( int i = 0; i < 8; ++i ) /* what one's friends know */
                    if ( playing( i ) && friendly( i ) )
                        for ( int z = 0; z < m->levels; ++z ) {
                            sightBegin( z );
                            for ( int y = 0; y < m->size; ++y )
                                for ( int x = 0; x < m->size; ++x )
                                    if ( const int at = tileOf( x, y, z ); sights[i][at / 8] >> at % 8 & 1 )
                                        see( x, y );
                            sightEnd();
                        }
                if ( dawns )
                    newDay();
                makeGround(); /* his heroes are no things any more: the ways are looked for in the morning */
                handed = another || several();
                if ( !handed )
                    worldMorning();
                sameWay();
                ++changes;
                return;
            }
            if ( dawns ) /* the first of the persons is out of the game */
                newDay();
            sitDown( turn );
            lookAround(); /* a cover of darkness may have hidden it */
            ai = {};
            char s[12];
            colourName( turn, s, sizeof s );
            snprintf( person.message, sizeof person.message, "%s player's turn", s );
            person.messageMs = 60000;
        }
        void othersBegin()
        {
            hush();
            scenePath(); /* his way is kept for tomorrow, but not seen while the others play */
            pastBegin();
            turning = true;
            turn = person.player;
            if ( !w->day )
                memset( casts, 0, sizeof casts );
            if ( w->day % 7 == 0 )
                noSea = wantsBoat = noPort = 0;
            for ( int i = 0; i < person.heroes; ++i )
                stand( standsAs[0][i], person.list[i], person.player );
            nextOne();
        }
        void othersStep( const uint32_t ms )
        {
            const uint64_t until = nowUs() + SHARE_US;
            bool walked = false; /* one step of time a frame is enough */
            do {
                if ( waits || ( fights && battle.mine ) )
                    return;
                if ( fights ) {
                    quickOn( until );
                    continue;
                }
                if ( me().walking ) {
                    const bool seen = shown( me() );
                    if ( seen && walked )
                        return;
                    walk( seen ? ms : 1000, prefs.enemyMs() );
                    walked |= seen;
                    continue;
                }
                if ( settle() )
                    continue;
                switch ( ai.stage ) {
                case HIS_TOWNS:
                    if ( ai.town >= towns ) {
                        ai.stage = HIS_HERO;
                        ai.hero = -1;
                        break;
                    }
                    if ( town[ai.town].owner == w->player ) {
                        heroIn( ai.town );
                        buildIn( ai.town );
                        heroIn( ai.town );
                        hireIn( ai.town );
                        const int kept = w->now, who = worldVisitor( town[ai.town] );
                        if ( who >= 0 ) {
                            w->now = who;
                            gather( ai.town );
                            if ( w->have[GOLD] >= 1500 )
                                worldBuyBook( who );
                            w->now = kept;
                        }
                    }
                    ++ai.town;
                    break;
                case HIS_HERO: {
                    ++ai.hero;
                    if ( ai.hero >= w->heroes ) {
                        standUp();
                        nextOne();
                        break;
                    }
                    if ( w->list[ai.hero].z == NOWHERE )
                        break;
                    w->now = ai.hero;
                    makeGround();
                    ai.errands = 0;
                    ai.farther = ai.ported = false;
                    ai.wings = 0;
                    ai.stage = HIS_FIELD;
                    break;
                }
                case HIS_FIELD: {
                    if ( w->now != ai.hero || ai.hero >= w->heroes || ai.errands == ERRANDS || me().points < 50 ) { /* he is no more, or tired */
                        ai.hero -= w->now != ai.hero && ai.hero < w->heroes;
                        ai.stage = HIS_HERO;
                        break;
                    }
                    const uint32_t limit = static_cast<uint32_t>( ( ai.wings == 1 ? 1 : ai.farther ? 10 : 3 ) * me().most );
                    fieldBegin();
                    if ( !fieldFar( limit, until ) )
                        return;
                    ai.x = me().x;
                    ai.y = me().y;
                    ai.z = me().z;
                    const Way way = chooseWay( limit );
                    if ( way == ONCE_MORE )
                        break;
                    if ( ai.wings == 1 ) { /* with the spell there is a way, or there is none, either */
                        const int id = me().fly ? FLY : WATER_WALK;
                        me().fly = me().wade = 0;
                        field.good = false;
                        ai.wings = 2;
                        if ( way == A_WAY && worldCast( id ) == CAST_DONE ) {
                            didCast( id );
                            worldGo();
                            ai.stage = HIS_WALK;
                        }
                        break;
                    }
                    if ( way == NO_WAY ) {
                        if ( !ai.farther ) {
                            ai.farther = true;
                            break;
                        }
                        if ( !ai.wings && !me().boat && !me().fly && !me().wade && 2 * me().points >= me().most ) {
                            const bool flies = mayCast( FLY );
                            if ( flies || mayCast( WATER_WALK ) ) {
                                const int well = worldMastery( me(), flies ? FLY : WATER_WALK );
                                ( flies ? me().fly : me().wade ) = well == 3 ? 1 : well == 2 ? 2 : 3;
                                field.good = false;
                                ai.wings = 1;
                                break;
                            }
                        }
                        const double power = powerOf( me() );
                        if ( ai.ported ) /* it is no better here */
                            noPort |= static_cast<uint8_t>( 1 << w->player );
                        else if ( homeward( power, chief() == w->now, true, 0 ) )
                            break;
                        ai.stage = HIS_HERO;
                        break;
                    }
                    worldGo();
                    ai.stage = HIS_WALK;
                    break;
                }
                case HIS_WALK: /* he came there, or not */
                    ai.stage = HIS_FIELD;
                    if ( w->now == ai.hero && ai.hero < w->heroes && me().points < 150 && me().x == ai.x && me().y == ai.y && me().z == ai.z )
                        me().points = 0;
                    break;
                }
                alive();
            } while ( turning && nowUs() < until );
        }
    }

    int worldStrangers( Stranger * const to )
    {
        int n = 0;
        const auto add = [&]( const Hero & h, const int owner, const uint8_t sails, const bool walks, const uint16_t done ) {
            if ( n < STRANGERS && h.z != NOWHERE )
                to[n++] = { h.x, h.y, h.z, h.dir, h.type, static_cast<uint8_t>( owner ), sails, walks, done, h.id };
        };
        for ( const Kept & k : kept )
            if ( k.player < 8 && front( k ).z != NOWHERE && worldSeen( front( k ).x, front( k ).y, front( k ).z ) )
                add( front( k ), k.player, k.hero[WAY + offsetof( Hero, boat ) - BEHIND], false, 0 ); /* the boat is behind the way */
        for ( int i = 0; turning && w == &other && i < other.heroes; ++i )
            if ( const Hero & h = other.list[i]; h.z != NOWHERE && worldSeen( h.x, h.y, h.z ) )
                add( h, other.player, h.boat, h.walking, h.done );
        return worldReplaying() ? pastStrangers( to, n ) : n;
    }

    int worldTheirCasts( const int id )
    {
        return id < 0 || id > TOWN_PORTAL ? 0 : casts[id];
    }

    const Hero * worldMover()
    {
        if ( worldReplaying() )
            return pastMover();
        return turning && w == &other && me().walking && shown( me() ) ? &me() : nullptr;
    }
}
