/*
 * pico-heroes - the codes typed on the map, in a town or in a battle: a part of world.cpp. The words are the original's and
 * VCMI's, what they do is written here anew. A game with one of them has no place among the high scores.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
namespace h3
{
    static_assert( offsetof( Hero, tricks ) + 1 == sizeof( Hero ), "the saved games know a hero by his size" );

    namespace
    {
        enum Code : uint8_t
        {
            C_RICHES, C_MAP, C_NO_MAP, C_BUILD, C_SPELLS, C_MOVE, C_LEVEL, C_EXPERIENCE, C_ANGELS, C_KNIGHTS, C_CRYSTAL, C_AZURE, C_FAERIE,
            C_MACHINES, C_LUCK, C_MORALE, C_OBELISKS, C_GRAIL, C_WIN, C_LOSE, C_BATTLE, C_TELEPORT, C_ARMY
        };
        constexpr struct
        {
            const char * word;
            Code what;
        } CODES[] = {
            { "nwctheconstruct", C_RICHES }, { "nwcwatto", C_RICHES }, { "nwcshrubbery", C_RICHES }, { "vcmiresources", C_RICHES }, { "vcmiformenos", C_RICHES },
            { "nwcwhatisthematrix", C_MAP }, { "nwcrevealourselves", C_MAP }, { "nwcgeneraldirection", C_MAP }, { "vcmimap", C_MAP }, { "vcmieagles", C_MAP },
            { "nwcignoranceisbliss", C_NO_MAP }, { "vcmihidemap", C_NO_MAP }, { "vcmiungoliant", C_NO_MAP },
            { "nwczion", C_BUILD }, { "nwccoruscant", C_BUILD }, { "nwconlyamodel", C_BUILD }, { "vcmibuild", C_BUILD }, { "vcmiarmenelos", C_BUILD },
            { "nwcthereisnospoon", C_SPELLS }, { "nwcmidichlorians", C_SPELLS }, { "nwctim", C_SPELLS }, { "vcmispells", C_SPELLS }, { "vcmiistari", C_SPELLS },
            { "nwcnebuchadnezzar", C_MOVE }, { "nwcpodracer", C_MOVE }, { "nwccoconuts", C_MOVE }, { "vcmimove", C_MOVE }, { "vcminahar", C_MOVE },
            { "nwcneo", C_LEVEL }, { "nwcquigon", C_LEVEL }, { "nwcigotbetter", C_LEVEL }, { "vcmilevel", C_LEVEL }, { "vcmiglorfindel", C_LEVEL },
            { "vcmiexp", C_EXPERIENCE }, { "vcmiolorin", C_EXPERIENCE },
            { "nwctrinity", C_ANGELS }, { "nwcpadme", C_ANGELS }, { "nwcavertingoureyes", C_ANGELS }, { "vcmiainur", C_ANGELS }, { "vcmiarchangel", C_ANGELS },
            { "nwcagents", C_KNIGHTS }, { "nwcdarthmaul", C_KNIGHTS }, { "nwcfleshwound", C_KNIGHTS }, { "vcmiangband", C_KNIGHTS }, { "vcmiblackknight", C_KNIGHTS },
            { "vcmiglaurung", C_CRYSTAL }, { "vcmicrystal", C_CRYSTAL }, { "vcmiazure", C_AZURE }, { "vcmifaerie", C_FAERIE },
            { "nwclotsofguns", C_MACHINES }, { "nwcr2d2", C_MACHINES }, { "nwcantioch", C_MACHINES }, { "vcmimachines", C_MACHINES }, { "vcminoldor", C_MACHINES },
            { "nwcfollowthewhiterabbit", C_LUCK }, { "nwccastleanthrax", C_LUCK }, { "vcmiluck", C_LUCK },
            { "nwcmorpheus", C_MORALE }, { "nwcmuchrejoicing", C_MORALE }, { "vcmimorale", C_MORALE },
            { "nwcoracle", C_OBELISKS }, { "nwcprophecy", C_OBELISKS }, { "nwcalreadygotone", C_OBELISKS }, { "vcmiobelisk", C_OBELISKS },
            { "nwcarchitect", C_GRAIL }, { "vcmigrail", C_GRAIL },
            { "nwcredpill", C_WIN }, { "nwctrojanrabbit", C_WIN }, { "vcmiwin", C_WIN }, { "vcmisilmaril", C_WIN },
            { "nwcbluepill", C_LOSE }, { "nwcsirrobin", C_LOSE }, { "vcmilose", C_LOSE }, { "vcmimelkor", C_LOSE },
            { "vcmideathpunch", C_BATTLE }, { "vcmiteleport", C_TELEPORT }, { "vcmiarmy", C_ARMY }
        };

        /* by its number, or by the letters of its name whatever else is in it */
        int creatureNamed( const char * const s )
        {
            if ( *s >= '0' && *s <= '9' ) {
                const int who = atoi( s );
                return who < CREATURES && creature[who].name[0] ? who : -1;
            }
            const auto same = [s]( const char * name ) {
                const char * p = s;
                for ( ; *name; ++name ) {
                    const char c = static_cast<char>( *name >= 'A' && *name <= 'Z' ? *name + 32 : *name );
                    if ( c < 'a' || c > 'z' )
                        continue;
                    if ( *p++ != c )
                        return false;
                }
                return p != s && !*p;
            };
            for ( int who = 0; who < CREATURES; ++who )
                if ( same( creature[who].name ) || same( creature[who].plural ) )
                    return who;
            return -1;
        }

        bool enlist( const int who, const int many )
        {
            int n = 0;
            for ( Force & f : me().army )
                if ( f.who == NOBODY ) {
                    f = { static_cast<uint16_t>( who ), static_cast<uint16_t>( many ) };
                    ++n;
                }
            n ? tell( "Cheat: %d %s in each empty slot", many, creature[who].plural ) : tell( "%s has no empty slot", me().name );
            return n;
        }

        /* the whole map is as it was before anybody saw it, but for what the player's own see now */
        void forget()
        {
            memset( seen, 0, static_cast<size_t>( m->size * m->size * m->levels + 7 ) / 8 );
            for ( int z = 0; z < m->levels; ++z )
                for ( int y = 0; y < m->size; ++y )
                    sceneSeen( y, 0, m->size - 1, z );
            clearPath();
            makeGround();
            lookAround();
        }

        bool everything( Town & t ) /* false: there was nothing to build */
        {
            bool any = false;
            for ( bool more = true; more; )
                for ( int id = more = false; id < BUILDINGS; ++id ) {
                    if ( id == HORDE_1_UP || id == HORDE_2 + 1 || ( id >= HALL_EXTRA && id < HALL_EXTRA + 3 ) ) /* they come with others */
                        continue;
                    const BuildState s = worldBuildState( t, id );
                    if ( s != TODAY && s != POOR && s != CAN )
                        continue;
                    raise( t, id );
                    any = more = true;
                }
            return any;
        }
    }

    void tricksStep() /* what lasts for good */
    {
        for ( int i = 0; i < person.heroes && cheated; ++i ) {
            Hero & h = person.list[i];
            if ( h.tricks & ENDLESS )
                h.points = h.most = 40000;
            if ( h.tricks & LUCKY )
                h.fortune = std::max<int8_t>( h.fortune, 6 );
            if ( h.tricks & BRAVE )
                h.cheer = std::max<int8_t>( h.cheer, 6 );
        }
    }

    bool worldCheated()
    {
        return cheated;
    }
    void worldCheats()
    {
        cheated = 1;
    }

    Cheat worldCheat( const char * const line, const int number, int x, int y )
    {
        char word[32] = "", first[32] = "", second[32] = "";
        const int given = sscanf( line, "%31s %31s %31s", word, first, second ) - 1;
        int code = -1;
        for ( const auto & c : CODES )
            if ( !strcmp( c.word, word ) )
                code = c.what;
        if ( code == C_BATTLE )
            return CHEAT_BATTLE;
        if ( !worldCalm() || several() || w != &person ) {
            tell( "Not now" );
            return CHEAT_NONE;
        }
        if ( code < 0 ) {
            tell( "There is no such code: %s", word );
            return CHEAT_NONE;
        }
        const bool ofHero = code != C_RICHES && code != C_MAP && code != C_NO_MAP && code != C_BUILD && code != C_OBELISKS && code != C_WIN && code != C_LOSE;
        if ( ofHero && w->now == MOST_HEROES ) {
            tell( "Choose a hero first" );
            return CHEAT_NONE;
        }
        Hero & h = me();
        bool done = true;
        switch ( code ) {
        case C_RICHES:
            for ( int r = 0; r < RESOURCES; ++r )
                w->have[r] = std::min( w->have[r], 900000000 ) + ( r == GOLD ? 100000 : 100 );
            tell( "Cheat: 100000 gold and 100 of each resource" );
            break;
        case C_MAP:
            for ( int z = 0; z < m->levels; ++z )
                lookAll( z, []( int ) { return true; } );
            sameWay();
            tell( "Cheat: the whole map is seen" );
            break;
        case C_NO_MAP:
            forget();
            tell( "Cheat: the map is hidden" );
            break;
        case C_BUILD:
            if ( number < 0 || number >= towns || town[number].owner != w->player ) {
                tell( "Choose a town first" );
                return CHEAT_NONE;
            }
            done = everything( town[number] );
            tell( done ? "Cheat: all is built in %s" : "All is built in %s already", town[number].name );
            break;
        case C_SPELLS:
            h.book = true;
            for ( int id = 0; id < SPELLS; ++id )
                h.spells[id / 8] |= static_cast<uint8_t>( 1 << id % 8 );
            h.mana = 999;
            tell( "Cheat: %s has all the spells", h.name );
            break;
        case C_MOVE:
            h.tricks |= ENDLESS;
            h.points = h.most = 40000;
            sameWay();
            tell( "Cheat: %s moves without end", h.name );
            break;
        case C_LEVEL:
        case C_EXPERIENCE: {
            const int limit = worldExperience( levelLimit() ), was = h.experience, n = given > 0 ? std::max( 0, std::min( atoi( first ), 2000000000 ) ) : code == C_LEVEL ? 1 : 10000;
            const int64_t to = code == C_LEVEL ? worldExperience( std::min( h.level + std::min( n, MOST_LEVELS ), levelLimit() ) ) : int64_t( was ) + n;
            h.experience = std::max( was, static_cast<int>( std::min<int64_t>( to, limit ) ) );
            done = h.experience != was;
            done ? tell( "Cheat: %s has %d experience", h.name, h.experience ) : tell( "%s learns no more", h.name );
            break;
        }
        case C_ANGELS:
            done = enlist( 13, 5 );
            break;
        case C_KNIGHTS:
            done = enlist( 66, 10 );
            break;
        case C_CRYSTAL:
            done = enlist( 133, 5000 );
            break;
        case C_AZURE:
            done = enlist( 132, 5000 );
            break;
        case C_FAERIE:
            done = enlist( 134, 5000 );
            break;
        case C_ARMY: {
            const int who = given > 0 ? creatureNamed( first ) : -1;
            if ( who < 0 ) {
                tell( "vcmiarmy CREATURE NUMBER: its name in one word, or 0..%d", CREATURES - 1 );
                return CHEAT_NONE;
            }
            done = enlist( who, given > 1 ? std::max( 1, std::min( atoi( second ), 65535 ) ) : 100 );
            break;
        }
        case C_MACHINES:
            h.machines |= static_cast<uint8_t>( machineBit( BALLISTA ) | machineBit( TENT ) | machineBit( CART ) );
            tell( "Cheat: %s has the war machines", h.name );
            break;
        case C_LUCK:
            h.tricks |= LUCKY;
            tell( "Cheat: luck is with %s", h.name );
            break;
        case C_MORALE:
            h.tricks |= BRAVE;
            tell( "Cheat: the army of %s is in high spirits", h.name );
            break;
        case C_OBELISKS: {
            int n = 0;
            for ( int i = 0; i < m->things; ++i ) {
                bool known = m->kind[m->thing[i].kind].id != OBELISK;
                for ( int k = 0; k < beens && !known; ++k )
                    known = been[k].thing == i && been[k].hero == everyone();
                if ( !known && beens < BEEN ) {
                    learnt( i, true );
                    ++n;
                }
            }
            done = n;
            tell( n ? "Cheat: %d obelisks are read" : "No obelisk is left", n );
            break;
        }
        case C_GRAIL:
            done = !wears( THE_GRAIL ) && artGive( h, THE_GRAIL );
            done ? tell( "Cheat: %s has the Grail", h.name ) : tell( "%s cannot take it", h.name );
            break;
        case C_WIN:
        case C_LOSE:
            wished = code == C_WIN ? WON : LOST;
            tell( "Cheat" );
            break;
        case C_TELEPORT:
            if ( given > 1 ) {
                x = atoi( first );
                y = atoi( second );
            }
            if ( h.z == NOWHERE || x < 0 || y < 0 || x >= m->size || y >= m->size || !stays( x, y, h.z ) ) {
                tell( "%s cannot stand there", h.name );
                return CHEAT_NONE;
            }
            moves( x, y, h.z );
            tell( "Cheat: %s is at %d, %d", h.name, x, y );
            break;
        default:
            break;
        }
        if ( !done )
            return CHEAT_NONE;
        cheated = 1;
        tricksStep();
        ++changes;
        return CHEAT_DONE;
    }
}
