/*
 * pico-heroes3 - the opponents' last turn once more: a part of world.cpp. As in the original only where several persons
 * play: against the computer alone the button stays grey. Each step of theirs is written down, and what it changed
 * on the map (a thing that was taken, a flag). To show it, the map is turned back to where it was and all of it is done again:
 * only the picture, nothing of the game. It is not in the saved games.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
namespace h3
{
    namespace
    {
        constexpr int TRODS = 4096, CHANGES = 1024, NO_TROD = 0xFFFF;
        struct Trod
        {
            uint8_t x, y, z, dir; /* from that tile */
            uint8_t type, owner, boat, id;
        };
        struct Change /* of a thing: how it was, or, while it is turned back, how it is */
        {
            uint16_t at; /* so many steps were made before */
            uint16_t thing;
            uint8_t z, owner;
        };
        struct
        {
            Trod trod[TRODS];
            Change change[CHANGES];
            int trods, changes;
            struct
            {
                int trod, change;
            } since[8]; /* where each one's own turn ended */
            bool hold;
            /* the show */
            bool on;
            int at, done, first; /* the step that is seen, the next change, the first step of all */
            uint32_t part, pause;
            uint16_t begins[256], last[256], ends[256]; /* of each hero: his first step, the last one till now, the last of all; NO_TROD */
            Hero mover;
        } past H3_COLD;

        constexpr int8_t PAST_X[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, PAST_Y[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
        constexpr uint32_t PAUSE_MS = 250; /* before another hero, and at the end */

        bool pastSeen( const Trod & s ) /* by the person who is at the board now */
        {
            return s.owner != person.player && ( worldSeen( s.x, s.y, s.z ) || worldSeen( s.x + PAST_X[s.dir & 7], s.y + PAST_Y[s.dir & 7], s.z ) );
        }
        void pastSwap( Change & c )
        {
            if ( c.thing >= m->things )
                return;
            Thing & t = m->thing[c.thing];
            const uint8_t z = t.z, owner = t.owner;
            if ( z == c.z && owner == c.owner )
                return;
            if ( z != NOWHERE )
                sceneThing( c.thing );
            t.z = c.z;
            t.owner = c.owner;
            if ( t.z != NOWHERE )
                sceneThing( c.thing );
            c.z = z;
            c.owner = owner;
        }
        /* to the next step that is seen, from this one on; false: there is none */
        bool pastNext()
        {
            const int was = past.at;
            while ( past.at < past.trods && !pastSeen( past.trod[past.at] ) ) {
                past.last[past.trod[past.at].id] = static_cast<uint16_t>( past.at );
                ++past.at;
            }
            while ( past.done < past.changes && past.change[past.done].at <= past.at )
                pastSwap( past.change[past.done++] );
            if ( past.at == past.trods )
                return false;
            const Trod & s = past.trod[past.at];
            Hero & h = past.mover;
            if ( !past.at || past.at == past.first || was != past.at || past.trod[past.at - 1].id != s.id )
                past.pause = PAUSE_MS;
            h.x = s.x;
            h.y = s.y;
            h.z = s.z;
            h.dir = s.dir;
            h.type = s.type;
            h.owner = s.owner;
            h.boat = s.boat;
            h.id = s.id;
            h.done = 0;
            h.at = 0;
            h.steps = 1;
            h.path[0] = { static_cast<uint8_t>( s.x + PAST_X[s.dir & 7] ), static_cast<uint8_t>( s.y + PAST_Y[s.dir & 7] ), s.dir, 0 };
            past.part = 0;
            return true;
        }
    }

    static void pastDrop()
    {
        past.on = false;
        if ( past.hold )
            return;
        past.trods = past.changes = 0;
        memset( past.since, 0, sizeof past.since );
    }

    /* the hero makes a step, anyone's: who may see it is asked when it is shown */
    static void pastTrod( const Hero & h )
    {
        if ( several() && past.trods < TRODS )
            past.trod[past.trods++] = { h.x, h.y, h.z, h.dir, h.type, w->player, h.boat, h.id };
    }

    /* called before a thing becomes another one */
    void worldChanges( const int thing )
    {
        if ( !plays || past.on || past.changes == CHANGES || !several() || thing < 0 || thing >= m->things )
            return;
        past.change[past.changes++] = { static_cast<uint16_t>( past.trods ), static_cast<uint16_t>( thing ), m->thing[thing].z, m->thing[thing].owner };
    }

    /* the person's turn is over: what was before nobody will want */
    static void pastBegin()
    {
        past.since[person.player & 7] = { past.trods, past.changes };
        int trod = past.trods, change = past.changes;
        for ( int p = 0; p < 8; ++p )
            if ( human( p ) && !( outs >> p & 1 ) ) {
                trod = std::min( trod, past.since[p].trod );
                change = std::min( change, past.since[p].change );
            }
        past.trods -= trod;
        past.changes -= change;
        memmove( past.trod, past.trod + trod, past.trods * sizeof past.trod[0] );
        memmove( past.change, past.change + change, past.changes * sizeof past.change[0] );
        for ( int i = 0; i < past.changes; ++i )
            past.change[i].at = static_cast<uint16_t>( std::max( 0, past.change[i].at - trod ) );
        for ( auto & s : past.since )
            s = { std::max( 0, s.trod - trod ), std::max( 0, s.change - change ) };
    }

    void worldPastHold( const bool on )
    {
        past.hold = on;
    }

    bool worldPast()
    {
        if ( !plays || turning || past.on || !several() )
            return false;
        for ( int i = past.since[person.player & 7].trod; i < past.trods; ++i )
            if ( pastSeen( past.trod[i] ) )
                return true;
        return false;
    }

    bool worldReplay()
    {
        if ( !worldPast() || me().walking || fights )
            return false;
        past.on = true;
        past.at = past.first = past.since[person.player & 7].trod;
        past.done = past.since[person.player & 7].change;
        for ( int i = past.changes; i-- > past.done; )
            pastSwap( past.change[i] );
        memset( past.begins, 0xFF, sizeof past.begins );
        memset( past.last, 0xFF, sizeof past.last );
        memset( past.ends, 0xFF, sizeof past.ends );
        for ( int i = past.at; i < past.trods; ++i ) {
            const uint8_t id = past.trod[i].id;
            if ( past.begins[id] == NO_TROD )
                past.begins[id] = static_cast<uint16_t>( i );
            past.ends[id] = static_cast<uint16_t>( i );
        }
        memset( &past.mover, 0, sizeof past.mover );
        pastNext();
        return true;
    }

    bool worldReplaying()
    {
        return past.on;
    }

    void worldReplayEnd()
    {
        if ( !past.on )
            return;
        while ( past.done < past.changes )
            pastSwap( past.change[past.done++] );
        past.on = false;
    }

    static void pastStep( const uint32_t ms )
    {
        if ( past.pause > ms ) {
            past.pause -= ms;
            return;
        }
        past.pause = 0;
        if ( past.at == past.trods )
            return worldReplayEnd();
        const uint32_t tile = prefs.enemy < 2 ? prefs.enemyMs() : 100; /* he wants to see it, however fast it was */
        past.part += ms;
        past.mover.done = static_cast<uint16_t>( std::min<uint32_t>( 32, std::max<uint32_t>( 1, past.part * 32 / tile ) ) );
        if ( past.mover.done < 32 )
            return;
        past.last[past.mover.id] = static_cast<uint16_t>( past.at++ );
        if ( !pastNext() )
            past.pause = 2 * PAUSE_MS;
    }

    static const Hero * pastMover()
    {
        past.mover.walking = !past.pause;
        return past.at < past.trods ? &past.mover : nullptr;
    }

    /* those of the map as they were at the step that is seen; n are there now */
    static int pastStrangers( Stranger * const to, int n )
    {
        static bool there[256] H3_COLD;
        memset( there, 0, sizeof there );
        const auto stands = [&]( Stranger & s, const int id ) { /* false: he is where he is now, if at all */
            const bool walks = past.at < past.trods && past.trod[past.at].id == id;
            const int last = past.last[id], i = walks ? past.at : last != NO_TROD ? last : past.begins[id];
            if ( i == NO_TROD || ( !walks && last == past.ends[id] ) )
                return false;
            const Trod & k = past.trod[i];
            const bool moved = !walks && last != NO_TROD;
            s = { static_cast<uint8_t>( k.x + ( moved ? PAST_X[k.dir & 7] : 0 ) ), static_cast<uint8_t>( k.y + ( moved ? PAST_Y[k.dir & 7] : 0 ) ), k.z, k.dir, k.type, k.owner, k.boat,
                  walks && !past.pause, static_cast<uint16_t>( walks ? past.mover.done : 0 ), k.id };
            return true;
        };
        for ( int i = 0; i < n; ++i ) {
            there[to[i].id] = true;
            stands( to[i], to[i].id );
        }
        for ( int id = 0; id < 256 && n < STRANGERS; ++id )
            if ( !there[id] && past.ends[id] != NO_TROD && past.trod[past.ends[id]].owner != person.player && stands( to[n], id ) )
                ++n;
        int seen = 0;
        for ( int i = 0; i < n; ++i )
            if ( worldSeen( to[i].x, to[i].y, to[i].z ) )
                to[seen++] = to[i];
        return seen;
    }
}
