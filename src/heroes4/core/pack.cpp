/*
 * pico-heroes - see h4.h: the file with the pictures unpacked, and the memory of what was read from it.
 *
 * In the game's archives a file is packed as one, with all its frames: to show a fire, half a megabyte would be unpacked. Here each layer
 * can be read by itself, with its colours in 16 bits; what a town shows is made smaller once, when it is put here.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "h4.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace h4
{
    namespace
    {
        constexpr uint32_t KIND_OF_FILE = 0x32503448; /* "H4P2": another number when the layout changes */

        uint32_t half( const uint8_t * const p )
        {
            return p[0] | p[1] << 8;
        }
        uint32_t whole( const uint8_t * const p )
        {
            return half( p ) | half( p + 2 ) << 16;
        }
        uint16_t colourOf( const uint8_t * const bgr )
        {
            return static_cast<uint16_t>( ( bgr[2] >> 3 ) << 11 | ( bgr[1] >> 2 ) << 5 | bgr[0] >> 3 );
        }

        /* the commonest colours: by 4 bits a channel */
        struct Census
        {
            struct Cell
            {
                uint32_t n, r, g, b;
            };
            Cell * cell;
            Census()
                : cell( static_cast<Cell *>( bigAlloc( 4096 * sizeof( Cell ) ) ) )
            {
                if ( cell )
                    memset( cell, 0, 4096 * sizeof( Cell ) );
            }
            ~Census()
            {
                bigFree( cell );
            }
            void count( const uint16_t c )
            {
                const uint32_t r = c >> 11, g = c >> 5 & 63, b = c & 31;
                Cell & k = cell[( r >> 1 ) << 8 | ( g >> 2 ) << 4 | b >> 1];
                ++k.n;
                k.r += r;
                k.g += g;
                k.b += b;
            }
            void tell( Tint & t )
            {
                t = {};
                uint32_t all = 0;
                for ( int i = 0; i < 4096; ++i )
                    all += cell[i].n;
                for ( int i = 0; i < 16; ++i ) {
                    Cell * const most = std::max_element( cell, cell + 4096, []( const Cell & a, const Cell & b ) { return a.n < b.n; } );
                    if ( !most->n )
                        return;
                    t.colour[i] = static_cast<uint16_t>( ( most->r / most->n ) << 11 | ( most->g / most->n ) << 5 | most->b / most->n );
                    t.weight[i] = static_cast<uint16_t>( std::min<uint32_t>( 65535, most->n / 16 + 1 ) );
                    most->n = 0;
                }
            }
        };

        /* a pixel of a layer: false when it is not seen */
        bool pixel( const Layer & l, const int x, const int y, uint32_t & v, const uint8_t *& bgr )
        {
            if ( x < l.box.x0 || x >= l.box.x1 || y < l.box.y0 || y >= l.box.y1 )
                return false;
            const uint8_t * const row = l.rows + ( y - l.box.y0 ) * 8;
            const int at = x - l.box.x0 - static_cast<int>( half( row ) );
            if ( at < 0 || at >= static_cast<int>( half( row + 2 ) ) - static_cast<int>( half( row ) ) )
                return false;
            const uint32_t k = whole( row + 4 ) + at, i = l.index[k];
            v = l.depth == 4 ? l.alpha[k / 2] >> ( k % 2 * 4 ) & 15 : l.depth == 1 && !i ? 0 : 15;
            bgr = l.colours + std::min<uint32_t>( i, l.many - 1 ) * 3;
            return v != 0;
        }
        int down( const int a, const int b )
        {
            return a >= 0 ? a / b : -( ( b - 1 - a ) / b );
        }
    }

    /* what is being made; it grows by halves */
    struct Pack::Out
    {
        uint8_t * p = nullptr;
        uint32_t n = 0, room = 0, gone = 0; /* gone: so much of n is in the file already */
        bool ok = true;
        ~Out()
        {
            bigFree( p );
        }
        uint8_t * more( const uint32_t bytes ) /* in fours */
        {
            const uint32_t need = ( bytes + 3 ) & ~3u;
            const uint32_t here = n - gone;
            if ( ok && here + need > room ) {
                room = std::max( here + need, room + room / 2 );
                uint8_t * q = static_cast<uint8_t *>( bigAlloc( room ) );
                if ( !q ) /* then without any to spare, and the map gives way: a creature in a dwelling's window was only its face on Sea Politics */
                    q = static_cast<uint8_t *>( h3::roomAlloc( room = here + need ) );
                if ( q && here )
                    memcpy( q, p, here );
                bigFree( p );
                p = q;
                ok = q;
            }
            if ( !ok ) {
                printf( "h4: no memory for %u bytes of a picture, %u are there\n", static_cast<unsigned>( here + need ), static_cast<unsigned>( here ) );
                lastError = "no memory to unpack a picture";
                return nullptr;
            }
            n += need;
            memset( p + here, 0, need );
            return p + here;
        }

        bool layer( const Layer & l, Ref & r, const int dx, const int dy )
        {
            r.kind = static_cast<uint8_t>( l.depth );
            r.at = n;
            const uint32_t h = std::max( 0, l.box.y1 - l.box.y0 );
            const Box b = l.box.moved( dx, dy );
            r.x0 = static_cast<int16_t>( b.x0 );
            r.y0 = static_cast<int16_t>( b.y0 );
            r.x1 = static_cast<int16_t>( b.x1 );
            r.y1 = static_cast<int16_t>( b.y1 );
            if ( h && l.rows ) {
                const uint8_t * const last = l.rows + ( h - 1 ) * 8;
                const uint32_t size = whole( last + 4 ) + half( last + 2 ) - half( last );
                if ( uint8_t * const q = more( 4 + l.many * 2 ) ) {
                    memcpy( q, &l.many, 4 );
                    for ( int i = 0; i < l.many; ++i )
                        reinterpret_cast<uint16_t *>( q + 4 )[i] = colourOf( l.colours + i * 3 );
                }
                if ( uint8_t * const q = more( h * 8 ) )
                    memcpy( q, l.rows, h * 8 );
                if ( uint8_t * const q = more( size ) )
                    memcpy( q, l.index, size );
                if ( l.depth == 4 )
                    if ( uint8_t * const q = more( ( size + 1 ) / 2 ) )
                        memcpy( q, l.alpha, ( size + 1 ) / 2 );
            }
            else
                r.x1 = r.x0, r.y1 = r.y0;
            r.bytes = n - r.at;
            return ok;
        }

        /* num / den of its size: each pixel is the mean of what it covers */
        bool smaller( const Layer & l, Ref & r, const int num, const int den )
        {
            const Box b{ down( l.box.x0 * num, den ), down( l.box.y0 * num, den ), -down( -l.box.x1 * num, den ), -down( -l.box.y1 * num, den ) };
            r.at = n;
            r.kind = 4;
            r.x0 = static_cast<int16_t>( b.x0 );
            r.y0 = static_cast<int16_t>( b.y0 );
            r.x1 = static_cast<int16_t>( b.x1 );
            r.y1 = static_cast<int16_t>( b.y1 );
            const int w = b.x1 - b.x0, h = b.y1 - b.y0;
            if ( l.box.empty() || !l.rows ) {
                r.x1 = r.x0;
                r.y1 = r.y0;
                r.bytes = 0;
                return ok;
            }
            uint16_t * const line = static_cast<uint16_t *>( bigAlloc( w * 3 ) );
            Out px, soft;
            uint32_t size = 0;
            bool solid = true;
            ok = ok && line;
            more( 4 );
            const uint32_t rows = n;
            more( h * 8 );
            uint8_t * const level = reinterpret_cast<uint8_t *>( line + w );
            for ( int y = 0; y < h && ok; ++y ) {
                int from = w, to = 0;
                const int top = ( b.y0 + y ) * den, low = top + den;
                for ( int x = 0; x < w; ++x ) {
                    const int left = ( b.x0 + x ) * den, right = left + den;
                    uint32_t sum = 0, red = 0, green = 0, blue = 0;
                    for ( int j = down( top, num ); j * num < low; ++j )
                        for ( int i = down( left, num ); i * num < right; ++i ) {
                            uint32_t v;
                            const uint8_t * c;
                            if ( !pixel( l, i, j, v, c ) )
                                continue;
                            v *= ( std::min( low, ( j + 1 ) * num ) - std::max( top, j * num ) ) * ( std::min( right, ( i + 1 ) * num ) - std::max( left, i * num ) );
                            sum += v;
                            blue += v * c[0];
                            green += v * c[1];
                            red += v * c[2];
                        }
                    const uint32_t is = ( sum + den * den / 2 ) / ( den * den );
                    level[x] = static_cast<uint8_t>( is );
                    if ( !is )
                        continue;
                    const uint8_t bgr[3] = { static_cast<uint8_t>( blue / sum ), static_cast<uint8_t>( green / sum ), static_cast<uint8_t>( red / sum ) };
                    line[x] = colourOf( bgr );
                    from = std::min( from, x );
                    to = x + 1;
                }
                if ( from >= to )
                    from = to = 0;
                uint8_t * const q = p + rows - gone + y * 8;
                q[0] = static_cast<uint8_t>( from );
                q[1] = static_cast<uint8_t>( from >> 8 );
                q[2] = static_cast<uint8_t>( to );
                q[3] = static_cast<uint8_t>( to >> 8 );
                memcpy( q + 4, &size, 4 );
                /* both grow in fours: the end is put right after each row */
                const uint32_t end = size + to - from;
                if ( px.n < end * 2 )
                    px.more( end * 2 - px.n );
                if ( soft.n < ( end + 1 ) / 2 )
                    soft.more( ( end + 1 ) / 2 - soft.n );
                ok = px.ok && soft.ok;
                for ( int x = from; x < to && ok; ++x, ++size ) {
                    reinterpret_cast<uint16_t *>( px.p )[size] = level[x] ? line[x] : 0;
                    soft.p[size / 2] = static_cast<uint8_t>( soft.p[size / 2] | level[x] << ( size % 2 * 4 ) );
                    solid = solid && level[x] == 15;
                }
                if ( !( y & 15 ) )
                    h3::alive();
            }
            bigFree( line );
            if ( ok && size )
                if ( uint8_t * const q = more( size * 2 ) )
                    memcpy( q, px.p, size * 2 );
            if ( solid )
                r.kind = 0;
            else if ( ok )
                if ( uint8_t * const q = more( ( size + 1 ) / 2 ) )
                    memcpy( q, soft.p, ( size + 1 ) / 2 );
            r.bytes = n - r.at;
            return ok;
        }
    };

    bool Pack::open( const char * const file, const Store & s, const uint32_t size )
    {
        close();
        _store = &s;
        _stamp = s.count();
        for ( uint32_t i = 0; i < s.count(); ++i ) {
            const Store::Entry & e = s.entry( i );
            _stamp = ( _stamp ^ e.at ^ e.packed ^ e.hash ) * 16777619u;
        }
        _file = h3::fileOpen( file, size );
        _slot = static_cast<Slot *>( bigAlloc( SLOTS * sizeof( Slot ) ) );
        if ( !_file || !_slot ) {
            lastError = _file ? "no memory for the pictures' table" : "the file for the pictures cannot be made: is there room on the card?";
            close();
            return false;
        }
        uint32_t head[4] = {};
        if ( !fileRead( _file, 0, head, sizeof head ) || head[0] != KIND_OF_FILE || head[1] != _stamp || head[2] < DATA || !fileRead( _file, TABLE, _slot, SLOTS * sizeof( Slot ) ) ) {
            memset( _slot, 0, SLOTS * sizeof( Slot ) );
            head[2] = DATA;
            head[3] = 0;
            _unsaved = true;
        }
        _end = head[2];
        _count = head[3];
        _size = fileSize( _file );
        return true;
    }

    /* Only while nobody holds a Ref to the file */
    bool Pack::room( const uint32_t bytes )
    {
        if ( _end + bytes <= _size && _count < SLOTS / 4 * 3 )
            return true;
        const uint32_t none[4] = {}; /* what the card has of the table is over at once: the new pictures go over the old ones */
        if ( !fileWrite( _file, 0, none, sizeof none ) || !fileSync( _file ) )
            return true; /* then as it is, as long as it lasts */
        memset( _slot, 0, SLOTS * sizeof( Slot ) );
        _end = DATA;
        _count = 0;
        _unsaved = true;
        return false;
    }

    void Pack::close()
    {
        if ( _file && _slot )
            sync();
        if ( _file )
            h3::fileClose( _file );
        bigFree( _slot );
        _file = nullptr;
        _slot = nullptr;
        _unsaved = false;
    }

    /* The board may be reset at any moment: a table is only believed with its head, and that is taken away before anything of the table
     * or behind the old end is written */
    bool Pack::sync()
    {
        if ( !_unsaved )
            return true;
        const uint32_t head[4] = { KIND_OF_FILE, _stamp, _end, _count };
        const uint32_t none[4] = {}; /* while the table is written the file is no good */
        const bool ok = fileSync( _file ) && fileWrite( _file, 0, none, sizeof none ) && fileSync( _file ) && fileWrite( _file, TABLE, _slot, SLOTS * sizeof( Slot ) ) && fileSync( _file ) && fileWrite( _file, 0, head, sizeof head ) && fileSync( _file );
        _unsaved = !ok;
        if ( !ok )
            lastError = "the card does not take the pictures";
        return ok;
    }

    Pack::Slot * Pack::slot( const uint32_t hash )
    {
        uint32_t i = hash % SLOTS;
        while ( _slot[i].hash && _slot[i].hash != hash )
            i = ( i + 1 ) % SLOTS;
        return &_slot[i];
    }

    /* between two layers: a big figure would not fit beside its file, so what is done goes into the file */
    bool Pack::leave( Out & o )
    {
        const uint32_t n = ( o.n - o.gone ) & ~511u;
        if ( n < 48 * 1024 )
            return true;
        _unsaved = true;
        if ( _end + o.n > _size || !fileWrite( _file, _end + o.gone, o.p, n ) ) {
            lastError = _end + o.n > _size ? "the file of the pictures is full: begin the map anew" : "the card does not take a picture";
            return false;
        }
        o.gone += n;
        memmove( o.p, o.p + n, o.n - o.gone );
        return true;
    }

    /* gone: so much of the n bytes is in the file already, p has the rest */
    bool Pack::add( const uint32_t hash, const uint8_t * const p, const uint32_t n, const uint32_t headAt, const uint32_t headBytes, const uint32_t gone )
    {
        _unsaved = true; /* behind what the table knows: if it ends here, only the new ones are lost */
        const bool full = _count >= SLOTS - 64 || _end + n > _size;
        if ( full || !fileWrite( _file, _end + gone, p, n - gone ) ) {
            lastError = full ? "the file of the pictures is full: begin the map anew" : "the card does not take a picture";
            return false;
        }
        *slot( hash ) = { hash, _end + headAt, headBytes };
        ++_count;
        ++made;
        _end += ( n + 511 ) & ~511u;
        return true;
    }

    bool Pack::read( const uint32_t at, void * const to, const uint32_t n )
    {
        if ( fileRead( _file, at, to, n ) )
            return true;
        lastError = "card read failed";
        return false;
    }

    Head * Pack::head( const Slot & s )
    {
        Head * const h = static_cast<Head *>( h3::roomAlloc( s.bytes ) );
        if ( !h )
            lastError = "no memory for a picture";
        else if ( read( s.at, h, s.bytes ) )
            return h;
        bigFree( h );
        return nullptr;
    }

    /* a file of the game that is being put here */
    struct Pack::Making
    {
        static constexpr int MOST = 400;
        uint8_t * const from;
        Ref * const ref;
        Out out;
        Census census;
        Head h = {};
        Box all = {}, image = {};
        explicit Making( uint8_t * const file )
            : from( file )
            , ref( static_cast<Ref *>( bigAlloc( MOST * sizeof( Ref ) ) ) )
        {
            if ( !ref || !census.cell )
                lastError = "no memory to unpack a picture";
        }
        ~Making()
        {
            bigFree( from );
            bigFree( ref );
        }
        bool ok() const
        {
            return ref && census.cell;
        }
    };

    bool Pack::frames( Making & m, const Object & o, const int num, const int den )
    {
        Head & h = m.h;
        Bytes b( o.layer, static_cast<uint32_t>( o.end - o.layer ) );
        for ( int i = 0; i < o.layers; ++i ) {
            Layer l;
            layerRead( b, l );
            const bool base = l.name.is( "base_frame" ) || l.name.is( "base_shadow" );
            const What what = l.name.starts( "frame " ) || l.name.is( "base_frame" ) ? PICTURE : l.name.starts( "shadow " ) || l.name.is( "base_shadow" ) ? SHADOW : OTHER;
            if ( what == OTHER || ( l.depth && l.depth != 1 && l.depth != 4 ) )
                continue;
            Ref r = {};
            Layer moved = l;
            moved.box = l.box.moved( o.dx, o.dy );
            if ( num == den ? !m.out.layer( l, r, o.dx, o.dy ) : !m.out.smaller( moved, r, num, den ) )
                return false;
            if ( !leave( m.out ) )
                return false;
            r.what = what;
            r.name = Store::hash( l.name.s, l.name.n );
            m.all = m.all.with( r.box() );
            if ( what == PICTURE )
                m.image = m.image.with( r.box() );
            if ( base && h.refs < Making::MOST ) {
                m.ref[h.refs++] = r;
                continue;
            }
            /* "frame 1 2": of several */
            int n = 0;
            for ( uint32_t k = what == PICTURE ? 6 : 7; k <= l.name.n; ++k ) {
                const char c = k < l.name.n ? l.name.s[k] : ' ';
                if ( c >= '0' && c <= '9' )
                    n = n * 10 + c - '0';
                else if ( n ) {
                    r.frame = static_cast<uint16_t>( n );
                    h.frames = std::max( h.frames, r.frame );
                    if ( h.refs < Making::MOST )
                        m.ref[h.refs++] = r;
                    if ( n == 1 && what == PICTURE )
                        for ( int y = l.box.y0; y < l.box.y1; ++y )
                            for ( int x = l.box.x0; x < l.box.x1; ++x ) {
                                uint32_t v;
                                const uint8_t * bgr;
                                if ( pixel( l, x, y, v, bgr ) && v > 7 )
                                    m.census.count( colourOf( bgr ) );
                            }
                    n = 0;
                }
            }
        }
        h.direct = num != den;
        h3::alive();
        return true;
    }

    /* the Head behind the layers, and all of it into the file; o: of an object of the map */
    Head * Pack::finish( Making & m, const uint32_t hash, const Object * const o )
    {
        Head & h = m.h;
        h.x0 = static_cast<int16_t>( m.all.x0 );
        h.y0 = static_cast<int16_t>( m.all.y0 );
        h.x1 = static_cast<int16_t>( m.all.x1 );
        h.y1 = static_cast<int16_t>( m.all.y1 );
        h.ix0 = static_cast<int16_t>( m.image.x0 );
        h.ix1 = static_cast<int16_t>( m.image.x1 );
        h.size = m.out.n;
        h.from = _end;
        m.census.tell( h.tint );
        const auto bits = []( const uint32_t n ) { return ( n + 7 ) / 8; };
        uint32_t flats = 0, depths = 0, cells = 0, triggers = 0, walls = 0, heights = 0;
        if ( o ) {
            h.first = static_cast<int16_t>( o->first );
            h.deep = static_cast<uint16_t>( o->deep );
            h.rows = static_cast<uint8_t>( o->rows );
            h.columns = static_cast<uint8_t>( o->columns );
            h.lies = o->lies;
            h.fps = static_cast<uint8_t>( o->fps );
            h.flagged = o->flagged;
            h.flagX = static_cast<int16_t>( o->flagX );
            h.flagY = static_cast<int16_t>( o->flagY );
            flats = ( o->rows * o->columns + 31 ) / 32 * 4;
            depths = ( o->deep + 1 ) / 2 * 4;
            const uint32_t left = o->rows * ( o->columns + 1 ), right = o->columns * ( o->rows + 1 );
            cells = bits( o->rows * o->columns );
            triggers = o->triggers ? bits( left ) + bits( right ) : 0;
            walls = o->walls ? bits( left * 2 ) + bits( right * 2 ) : 0;
            heights = o->heights ? ( o->rows + 1 ) * ( o->columns + 1 ) : 0;
            /* most have none of it */
            const auto none = []( const uint8_t * const p, const uint32_t n ) { return std::all_of( p, p + n, []( const uint8_t c ) { return !c; } ); };
            triggers = none( o->triggers, triggers ) ? 0 : triggers;
            walls = none( o->walls, walls ) ? 0 : walls;
            heights = none( o->heights, heights ) ? 0 : heights;
            h.foot = static_cast<uint8_t>( ( triggers ? TRIGGERS : 0 ) | ( walls ? WALLS : 0 ) | ( heights ? HEIGHTS : 0 ) );
        }
        const uint32_t headAt = m.out.n, refs = h.refs * sizeof( Ref ), bytes = ( sizeof h + flats + depths + refs + cells + triggers + walls + heights + 3 ) & ~3u;
        h.bytes = static_cast<uint16_t>( bytes );
        if ( bytes > 65535 ) {
            lastError = "a picture has too many frames";
            return nullptr;
        }
        uint8_t * const q = m.out.more( bytes );
        if ( !q )
            return nullptr;
        for ( int i = 0; o && i < o->rows; ++i )
            for ( int j = 0; j < o->columns; ++j )
                if ( o->flatCell( i, j ) ) {
                    q[sizeof h + ( j * o->rows + i ) / 8] = static_cast<uint8_t>( q[sizeof h + ( j * o->rows + i ) / 8] | 1 << ( j * o->rows + i ) % 8 );
                    h.flat = 1;
                }
        memcpy( q, &h, sizeof h );
        for ( int i = 0; i < h.refs; ++i )
            m.ref[i].at += _end;
        uint8_t * p = q + sizeof h + flats;
        const auto put = [&p]( const void * const from, const uint32_t n, const uint32_t room ) {
            if ( n )
                memcpy( p, from, n );
            p += room;
        };
        put( o ? o->depths : nullptr, o ? o->deep * 2 : 0, depths );
        put( m.ref, refs, refs );
        if ( o ) {
            put( o->blocked, cells, cells );
            put( o->triggers, triggers, triggers );
            put( o->walls, walls, walls );
            put( o->heights, heights, heights );
        }
        Head * const made_ = add( hash, m.out.p, m.out.n, headAt, bytes, m.out.gone ) ? static_cast<Head *>( bigAlloc( bytes ) ) : nullptr;
        if ( made_ )
            memcpy( made_, q, bytes );
        return made_;
    }

    Head * Pack::object( const uint32_t hash )
    {
        const Slot * const s = slot( hash );
        if ( s->hash )
            return head( *s );
        const Store::Entry * const e = _store->find( hash );
        uint32_t size = 0;
        uint8_t * const from = e ? _store->load( *e, size ) : nullptr;
        if ( !from )
            return nullptr;
        Object o;
        Making m( from );
        if ( !objectRead( from, size, o ) ) {
            lastError = "a picture of the map is broken";
            return nullptr;
        }
        return m.ok() && frames( m, o ) ? finish( m, hash, &o ) : nullptr;
    }

    /* before: so many bytes, and a word after them, stand before the sequence, as what stands on a battlefield has it */
    Head * Pack::sequence( const uint32_t name, const int num, const int den, const uint32_t before )
    {
        const uint32_t hash = num == den ? name : ( name ^ static_cast<uint32_t>( num << 8 | den ) ) * 16777619u;
        const Slot * const s = slot( hash );
        if ( s->hash )
            return head( *s );
        const Store::Entry * const e = _store->find( name );
        uint32_t size = 0;
        uint8_t * const from = e ? _store->load( *e, size ) : nullptr;
        if ( !from )
            return nullptr;
        Object o;
        Making m( from );
        Bytes b( from, size );
        if ( before ) {
            b.take( before );
            word( b );
        }
        if ( !b.ok || !sequenceRead( b.p, static_cast<uint32_t>( b.end - b.p ), o, before != 0 ) ) {
            lastError = "a figure's picture is broken";
            return nullptr;
        }
        return m.ok() && frames( m, o, num, den ) ? finish( m, hash, nullptr ) : nullptr;
    }

    Head * Pack::moving( const char * const name, const int num, const int den )
    {
        const uint32_t own = Store::hash( name, static_cast<uint32_t>( strlen( name ) ) ), hash = num == den ? own : ( own ^ static_cast<uint32_t>( num << 8 | den ) ) * 16777619u;
        const Slot * const s = slot( hash );
        if ( s->hash )
            return head( *s );
        uint32_t size = 0;
        uint8_t * const from = _store->load( name, size );
        if ( !from )
            return nullptr;
        Object o = {};
        Making m( from );
        Bytes b( from, size );
        o.layers = static_cast<int>( b.u16() );
        o.layer = b.p;
        Box all = {};
        for ( int i = 0; i < o.layers; ++i ) {
            Layer l;
            if ( !layerRead( b, l ) )
                break;
            all = all.with( l.box );
        }
        o.end = b.p;
        const uint32_t version = b.u16(), ms = b.u16();
        b.take( b.u32() * 4 );
        const bool x = version >= 2 && b.u8(), y = version >= 2 && b.u8();
        const int px = version >= 2 ? b.i32() : 0, py = version >= 2 ? b.i32() : 0;
        if ( !b.ok ) {
            lastError = "an animation is broken";
            return nullptr;
        }
        o.dx = -( x ? px : ( all.x0 + all.x1 ) / 2 );
        o.dy = -( y ? py : num == den ? ( all.y0 + all.y1 ) / 2 : all.y1 );
        m.h.fps = static_cast<uint8_t>( 1000 / std::max<uint32_t>( ms, 10 ) );
        return m.ok() && frames( m, o, num, den ) ? finish( m, hash, nullptr ) : nullptr;
    }
    /* what a group is called at num/den of its size; the numbers till 6 are as they were, so the files on the cards stay good */
    static uint32_t smaller( const char * const name, const int num, const int den )
    {
        const uint32_t is = Store::hash( ".small", static_cast<uint32_t>( std::min( den, 6 ) ), Store::hash( name, static_cast<uint32_t>( strlen( name ) ) ) );
        return is + static_cast<uint32_t>( num ) + ( den > 6 ? static_cast<uint32_t>( den ) * 0x9E3779B1u : 0 );
    }

    bool Pack::has( const char * const name, const int num, const int den )
    {
        return slot( smaller( name, num, den ) )->hash;
    }
    Head * Pack::group( const char * const name, const int num, const int den )
    {
        const uint32_t hash = smaller( name, num, den );
        const Slot * const s = slot( hash );
        if ( s->hash )
            return head( *s );
        uint32_t size = 0;
        uint8_t * const from = _store->load( name, size );
        if ( !from ) {
            printf( "h4: %s is not there, or cannot be read (%u bytes)\n", name, static_cast<unsigned>( size ) );
            return nullptr;
        }
        struct Free
        {
            uint8_t * p;
            Ref * r = nullptr;
            ~Free()
            {
                bigFree( p );
                bigFree( r );
            }
        } both{ from };
        Out out;
        Head h = {};
        Bytes b( from, size );
        const uint32_t layers = b.u16();
        Ref * const ref = both.r = static_cast<Ref *>( h3::roomAlloc( ( layers + 1 ) * sizeof( Ref ) ) );
        Box all = {};
        for ( uint32_t i = 0; i < layers && ref; ++i ) {
            Layer l;
            Ref & r = ref[h.refs];
            r = {};
            if ( !layerRead( b, l ) ) {
                lastError = "a picture is broken";
                return nullptr;
            }
            r.name = Store::hash( l.name.s, l.name.n );
            r.what = OTHER;
            if ( !out.smaller( l, r, num, den ) ) {
                printf( "h4: %s, %u bytes: its layer %u of %u, %d x %d\n", name, static_cast<unsigned>( size ), static_cast<unsigned>( i ), static_cast<unsigned>( layers ), l.box.x1 - l.box.x0, l.box.y1 - l.box.y0 );
                return nullptr;
            }
            if ( !leave( out ) ) /* a window over the whole screen has a dozen layers: together they do not fit */
                return nullptr;
            all = all.with( r.box() );
            ++h.refs;
        }
        if ( !ref ) {
            lastError = "no memory to unpack a picture";
            return nullptr;
        }
        if ( b.p != b.end ) { /* an animation: the order of its frames */
            b.u16();
            const uint32_t ms = b.u16(), frames = b.u32();
            h.fps = static_cast<uint8_t>( 1000 / std::max<uint32_t>( ms, 10 ) );
            for ( uint32_t i = 0; i < frames && b.ok; ++i ) {
                const uint32_t is = b.u32();
                if ( is < layers ) {
                    if ( !ref[is].frame )
                        ref[is].frame = static_cast<uint16_t>( i + 1 );
                    h.frames = static_cast<uint16_t>( i + 1 );
                }
            }
        }
        h.x0 = static_cast<int16_t>( all.x0 );
        h.y0 = static_cast<int16_t>( all.y0 );
        h.x1 = static_cast<int16_t>( all.x1 );
        h.y1 = static_cast<int16_t>( all.y1 );
        h.direct = 1;
        h.from = _end;
        h.size = out.n;
        const uint32_t headAt = out.n, bytes = sizeof h + h.refs * sizeof( Ref );
        h.bytes = static_cast<uint16_t>( bytes );
        uint8_t * const q = out.more( bytes );
        if ( !q )
            return nullptr;
        for ( int i = 0; i < h.refs; ++i )
            ref[i].at += _end;
        memcpy( q, &h, sizeof h );
        memcpy( q + sizeof h, ref, h.refs * sizeof( Ref ) );
        Head * const made_ = add( hash, out.p, out.n, headAt, bytes, out.gone ) ? static_cast<Head *>( bigAlloc( bytes ) ) : nullptr;
        if ( made_ )
            memcpy( made_, q, bytes );
        return made_;
    }

    /* a Tint, 256 colours, where the 100 tiles are, the tiles */
    bool Pack::ground( const char * const name, uint32_t & at, uint32_t & bytes )
    {
        const uint32_t hash = Store::hash( name, static_cast<uint32_t>( strlen( name ) ) );
        const Slot * const s = slot( hash );
        if ( s->hash ) {
            at = s->at;
            bytes = s->bytes;
            return true;
        }
        uint32_t size = 0;
        uint8_t * const from = _store->load( name, size );
        if ( !from )
            return false;
        constexpr uint32_t FRONT = sizeof( Tint ) + 512 + 400;
        uint8_t * const out = static_cast<uint8_t *>( bigAlloc( FRONT + size ) );
        Census census;
        Bytes b( from, size );
        bool ok = out && census.cell;
        if ( !ok )
            lastError = "no memory to unpack a ground";
        else {
            memset( out, 0, FRONT );
            uint32_t * const tile = reinterpret_cast<uint32_t *>( out + sizeof( Tint ) + 512 );
            uint16_t * const colour = reinterpret_cast<uint16_t *>( out + sizeof( Tint ) );
            for ( int i = 0; i < 100; ++i ) {
                tile[i] = FRONT + static_cast<uint32_t>( b.p - from );
                b.take( b.u32() );
                b.take( 256 );
            }
            const uint32_t body = static_cast<uint32_t>( b.p - from ), colours = b.u32();
            const uint8_t * const c = b.take( colours * 3 );
            ok = c && colours <= 256 && FRONT + body <= GROUND;
            lastError = "a ground's picture is broken";
            for ( uint32_t i = 0; i < colours && ok; ++i )
                colour[i] = colourOf( c + i * 3 );
            memcpy( out + FRONT, from, body );
            for ( int i = 0; i < 100 && ok; ++i ) {
                const uint8_t * const t = out + tile[i];
                const uint32_t bytes = whole( t );
                for ( int x = 0; x < 64; ++x ) {
                    const uint8_t * p = t + 4 + whole( t + 4 + bytes + x * 4 );
                    const int rows = ( x < 32 ? x : 63 - x ) / 2 * 2 + 1;
                    bool clear = true;
                    for ( int y = 0; y < rows; clear = !clear ) {
                        const int n = *p++;
                        for ( int k = 0; k < n && !clear; ++k )
                            census.count( colour[*p++] );
                        y += n;
                    }
                }
            }
            if ( ok ) {
                census.tell( *reinterpret_cast<Tint *>( out ) );
                at = _end;
                bytes = FRONT + body;
                ok = add( hash, out, FRONT + body, 0, FRONT + body );
            }
        }
        bigFree( out );
        bigFree( from );
        h3::alive();
        return ok;
    }

    /* ---- the ring ---- */
    bool Ring::open( const uint32_t bytes )
    {
        close();
        _mem = static_cast<uint8_t *>( bigAlloc( bytes ) );
        _size = _lap = _mem ? bytes & ~7u : 0;
        if ( !_mem )
            lastError = "no memory for the pictures";
        return _mem;
    }
    void Ring::close()
    {
        while ( _count )
            drop();
        bigFree( _mem );
        *this = {};
    }
    void Ring::drop()
    {
        const Block & b = *reinterpret_cast<const Block *>( _mem + _old );
        b.owner->cached = 0;
        _old += b.size;
        if ( !--_count )
            _old = _at = 0, _lap = _size, _over = false;
        else if ( _over && _old == _lap )
            _old = 0, _lap = _size, _over = false;
    }
    const uint8_t * Ring::get( Pack & p, Ref & r )
    {
        if ( r.cached )
            return _mem + r.cached - 1;
        const uint32_t need = ( r.bytes + sizeof( Block ) + 7 ) & ~7u;
        if ( !r.bytes || need > _size )
            return nullptr;
        for ( ;; ) {
            if ( !_over ) {
                if ( _size - _at >= need )
                    break;
                if ( !_count )
                    _old = _at = 0;
                else {
                    _lap = _at; /* again from the beginning, behind the oldest */
                    _at = 0;
                    _over = true;
                }
            }
            else if ( _old - _at >= need )
                break;
            else
                drop();
        }
        Block & b = *reinterpret_cast<Block *>( _mem + _at );
        if ( !p.read( r.at, &b + 1, r.bytes ) )
            return nullptr;
        b = { need, &r };
        r.cached = _at + sizeof( Block ) + 1;
        _at += need;
        ++_count;
        ++reads;
        readBytes += r.bytes;
        return _mem + r.cached - 1;
    }
}
