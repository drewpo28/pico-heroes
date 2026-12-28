/*
 * pico-heroes - the others' last turn once more. What changes on the map is written down as it happens: where each army stands and what it looks
 * like, whose a thing is, what was taken. To show it, the picture is turned back to where the person's turn ended and all of it is done again; the
 * armies of the game stay as they are, the things are lent to it and given back. It is not in the saved games.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace h4
{
    namespace
    {
        constexpr int EVENTS = 2000;
        constexpr uint32_t PAUSE_MS = 250, LOOK_MS = 400; /* before another army; after something was taken or somebody is gone */
    }
    struct World::Past
    {
        enum What : uint8_t { STANDS_, OWNED, GONE_, LOOKS };
        struct Event
        {
            uint32_t of : 24; /* an army, or a thing */
            uint32_t what : 8;
            union
            {
                Pose pose;
                struct /* of a thing what it was, or, while it is turned back, what it is */
                {
                    uint16_t model;
                    uint8_t owner, kind;
                };
            };
            uint8_t eye; /* who looked, when it was seen; NOBODY */
        } event[EVENTS];
        int events, since[PLAYERS] /* where each one's own turn ended */, began /* and where that of the person who sits here began */;
        /* the show */
        int at, chosen;
        int32_t of;     /* who walks, -1 */
        uint32_t last, spent, pause, step;
        Spot to;
        bool on, going, walks, flagged;
        Pose * is, * base, * shown; /* of each army: as it was written down last, before the first event, and in the show */
        uint8_t * owner; /* of each thing */
    };

    World::Pose World::poseOf( const int army ) const
    {
        const Army & a = _army[army];
        return { a.at, a.figure, a.facing, a.owner, a.there, a.there && a.empty(), false };
    }

    /* as the first turn ends: before that nobody has seen anything */
    void World::pastOpen()
    {
        const uint32_t poses = static_cast<uint32_t>( _room ) * sizeof( Pose );
        _past = static_cast<Past *>( bigAlloc( sizeof( Past ) + 3 * poses + _map->things ) );
        if ( !_past )
            return; /* then there is no such thing */
        Past & p = *_past;
        p.is = reinterpret_cast<Pose *>( _past + 1 );
        p.base = p.is + _room;
        p.shown = p.base + _room;
        p.owner = reinterpret_cast<uint8_t *>( p.shown + _room );
        p.events = p.began = 0;
        p.on = false;
        memset( p.since, 0, sizeof p.since );
        memset( static_cast<void *>( p.is ), 0, 3 * poses );
        for ( int i = 0; i < _armies; ++i )
            p.is[i] = p.base[i] = poseOf( i );
        for ( uint32_t i = 0; i < _map->things; ++i )
            p.owner[i] = _map->thing[i].owner;
    }
    void World::pastClose()
    {
        bigFree( _past );
        _past = nullptr;
    }

    bool World::pastGives()
    {
        if ( !_past || _past->on )
            return false;
        pastClose();
        return true;
    }

    void World::notes( const int army )
    {
        if ( !_past || _past->on )
            return;
        Past & p = *_past;
        Pose now = poseOf( army );
        Pose & was = p.is[army];
        if ( now.is( was ) )
            return;
        const auto lit = [this]( const Pose & s ) { return s.there && _fog.at( s.at.row, s.at.column, s.at.level ) == Fog::SEEN; };
        now.seen = eye < PLAYERS && ( now.owner == eye || ( ( lit( now ) || lit( was ) ) && ( !now.there || !unseen( army, eye ) ) ) );
        if ( p.events < EVENTS )
{
            Past::Event & e = p.event[p.events++];
            e.of = static_cast<uint32_t>( army ) & 0xFFFFFF;
            e.what = Past::STANDS_;
            e.pose = now;
            e.eye = static_cast<uint8_t>( now.seen ? eye : NOBODY );
        }
        was = now;
    }
    /* before it is another one; after a change of who has it, for that is seen by its flag */
    void World::notes( const Thing & t, const int what )
    {
        if ( !_past || _past->on )
            return;
        Past & p = *_past;
        const uint32_t i = static_cast<uint32_t>( &t - _map->thing );
        const bool seen = eye < PLAYERS && _fog.at( t.row, t.column, t.level ) == Fog::SEEN;
        if ( p.events < EVENTS )
{
            Past::Event & e = p.event[p.events++];
            e.of = i & 0xFFFFFF;
            e.what = static_cast<uint8_t>( what );
            e.model = t.model;
            e.owner = p.owner[i];
            e.kind = t.kind;
            e.eye = static_cast<uint8_t>( seen ? eye : NOBODY );
        }
        p.owner[i] = t.owner;
    }
    bool World::regained( const Thing & t ) const
    {
        return _past && !_past->on && _past->owner[&t - _map->thing] != t.owner;
    }

    /* the person's turn is over: what was before nobody will want */
    void World::pastEnds()
    {
        if ( eye >= PLAYERS )
            return;
        if ( !_past )
            pastOpen();
        if ( !_past )
            return;
        Past & p = *_past;
        p.since[eye] = p.events;
        int first = p.events;
        for ( int i = 0; i < PLAYERS; ++i )
            if ( human( i ) && plays( i ) )
                first = std::min( first, p.since[i] );
        for ( int i = 0; i < first; ++i )
            if ( p.event[i].what == Past::STANDS_ )
                p.base[p.event[i].of] = p.event[i].pose;
        p.events -= first;
        memmove( static_cast<void *>( p.event ), p.event + first, static_cast<size_t>( p.events ) * sizeof *p.event );
        for ( int & s : p.since )
            s = std::max( 0, s - first );
    }
    void World::pastBegins()
    {
        if ( _past )
            _past->began = _past->events;
    }

    /* whether the person sees it now, or did then */
    bool World::pastSeen( const int event ) const
    {
        const Past::Event & e = _past->event[event];
        if ( e.eye == eye )
            return true;
        if ( e.what != Past::STANDS_ ) {
            const Thing & t = _map->thing[e.of];
            return _fog.at( t.row, t.column, t.level ) == Fog::SEEN;
        }
        const Spot & s = e.pose.at;
        return e.pose.there && _fog.at( s.row, s.column, s.level ) == Fog::SEEN && !unseen( static_cast<int>( e.of ), eye );
    }

    bool World::replays() const
    {
        if ( !_past || turning() || _walks || eye >= PLAYERS )
            return false;
        for ( int i = _past->since[eye]; i < _past->began; ++i )
            if ( pastSeen( i ) )
                return true;
        return false;
    }

    /* the thing is as it was before, and the event knows how it was till now */
    void World::pastSwap( const int event )
    {
        Past::Event & e = _past->event[event];
        if ( e.what == Past::STANDS_ )
            return;
        Thing & t = _map->thing[e.of];
        if ( e.what == Past::OWNED ) {
            std::swap( t.owner, e.owner );
            _past->flagged = true;
            return;
        }
        const Thing now = t;
        _view->drop( t );
        t.kind = e.what == Past::GONE_ ? e.kind : now.kind;
        const uint16_t model = e.what == Past::LOOKS ? e.model : now.model;
        if ( t.kind != GONE )
            _view->wears( t, model );
        else
            t.model = model;
        e.kind = now.kind;
        e.model = now.model;
        _past->flagged = true;
    }

    void World::pastStand( const int army )
    {
        const Pose & s = _past->shown[army];
        int x, y;
        point( s.at, x, y );
        picture( army, s, x, y, Doing::STANDS, 0 );
    }

    bool World::replay()
    {
        if ( !replays() )
            return false;
        Past & p = *_past;
        p.chosen = chosen;
        p.going = _steps > 0;
        if ( p.going )
            p.to = { _way[_steps - 1].row, _way[_steps - 1].column, _army[chosen].at.level, _way[_steps - 1].up != 0 };
        p.on = true; /* first: head() may give all this up for a picture */
        choose( -1 );
        p.flagged = false;
        const int from = p.since[eye];
        for ( int i = p.events; i-- > from; )
            pastSwap( i );
        for ( int i = 0; i < _room; ++i )
            p.shown[i] = p.base[i];
        for ( int i = 0; i < from; ++i )
            if ( p.event[i].what == Past::STANDS_ )
                p.shown[p.event[i].of] = p.event[i].pose;
        for ( int i = 0; i < _armies; ++i ) {
            Pose & s = p.shown[i];
            s.seen = s.there && ( s.owner == eye || ( _fog.at( s.at.row, s.at.column, s.at.level ) == Fog::SEEN && ( _army[i].owner != s.owner || !unseen( i, eye ) ) ) );
            pastStand( i );
        }
        flags();
        p.at = from;
        p.of = -1;
        p.last = 0;
        p.spent = 0;
        p.pause = 2 * LOOK_MS;
        p.walks = false;
        return true;
    }
    bool World::replaying() const
    {
        return _past && _past->on;
    }
    int World::replayed() const
    {
        return _past && _past->on && _past->walks ? static_cast<int>( _past->of ) : -1;
    }

    int World::poseLevel() const
    {
        const int i = replayed();
        return i < 0 ? 0 : _past->shown[i].at.level;
    }

    void World::replayEnd()
    {
        if ( !replaying() )
            return;
        Past & p = *_past;
        for ( ; p.at < p.events; ++p.at )
            pastSwap( p.at );
        const int was = p.chosen;
        const bool going = p.going;
        const Spot to = p.to;
        p.on = false; /* from here on it may be given up for a picture */
        for ( int i = 0; i < _armies; ++i )
            stand( i );
        flags();
        choose( was );
        if ( going )
            plan( to );
    }

    /* false: it is over */
    bool World::replay( const uint32_t ms )
    {
        if ( !replaying() )
            return false;
        Past & p = *_past;
        const uint32_t by = p.last ? std::min<uint32_t>( ms - p.last, 100 ) : 0;
        p.last = ms;
        if ( p.pause > by ) {
            p.pause -= by;
            return true;
        }
        if ( !p.pause )
            p.spent += by;
        p.pause = 0;
        for ( int turn = 0; turn < 400; ++turn ) {
            if ( p.at >= p.began ) {
                if ( p.walks ) { /* the last look */
                    p.walks = false;
                    p.pause = 2 * LOOK_MS;
                    return true;
                }
                replayEnd();
                return false;
            }
            const Past::Event & e = p.event[p.at];
            const bool seen = pastSeen( p.at );
            if ( e.what != Past::STANDS_ ) {
                pastSwap( p.at++ );
                if ( seen ) {
                    if ( p.flagged )
                        flags();
                    p.flagged = false;
                    p.pause = LOOK_MS;
                    return true;
                }
                continue;
            }
            Pose & s = p.shown[e.of];
            const Pose & to = e.pose;
            const int rows = to.at.row - s.at.row, columns = to.at.column - s.at.column;
            const bool goes = seen && s.there && to.there && s.figure == to.figure && s.at.level == to.at.level && ( rows || columns ) && std::abs( rows ) <= 1 && std::abs( columns ) <= 1;
            if ( goes && p.of != static_cast<int32_t>( e.of ) ) { /* another one */
                p.of = static_cast<int32_t>( e.of );
                p.walks = true;
                p.spent = p.step = 0;
                p.pause = PAUSE_MS;
                s.seen = true; /* it comes out of the fog */
                pastStand( static_cast<int>( e.of ) );
                return true;
            }
            if ( goes ) {
                const Figure & f = _figure[to.figure];
                const Head * const h = head( _figure[to.figure], Doing::WALKS, to.facing );
                const uint32_t frames = h ? h->frames : 1, fps = std::max<uint32_t>( f.fps[static_cast<int>( Doing::WALKS )], 1 ), far = to.facing & 1 ? 48 : 32;
                const uint32_t all = std::clamp<uint32_t>( far * 2000 * frames / ( std::max<uint32_t>( f.length[1], 1 ) * fps * 3 ), 40, 1000 );
                if ( p.spent < all ) {
                    int x0, y0, x1, y1;
                    point( s.at, x0, y0 );
                    point( to.at, x1, y1 );
                    Pose now = to;
                    now.seen = true;
                    const int done = static_cast<int>( p.spent );
                    picture( static_cast<int>( e.of ), now, x0 + ( x1 - x0 ) * done / static_cast<int>( all ), y0 + ( y1 - y0 ) * done / static_cast<int>( all ), h ? Doing::WALKS : Doing::STANDS,
                             h ? static_cast<int>( ( p.step + p.spent ) * fps * 3 / 2000 % frames ) : 0 );
                    p.walks = true;
                    return true;
                }
                p.spent -= all;
                p.step += all;
            }
            s = to;
            s.seen = seen || to.owner == eye;
            pastStand( static_cast<int>( e.of ) );
            ++p.at;
            if ( !goes ) {
                if ( seen ) { /* somebody came from nowhere, or is gone */
                    p.pause = LOOK_MS;
                    p.walks = false;
                    p.of = -1;
                    return true;
                }
                p.of = p.of == static_cast<int32_t>( e.of ) ? -1 : p.of;
            }
        }
        return true;
    }
}
