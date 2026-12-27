/*
 * pico-heroes - see battle.h: the picture of a battle, and what the mouse does there.
 *
 * Which picture is shown when, how fast, and where everything lies on the screen is as in the original; OpenHeroes1
 * (github.com/sonchau-dev/openheroes1) has measured it: Copyright (c) 2026 OpenHeroes1 contributors, MIT licence,
 * ../LICENSE.openheroes1.
 *
 * The ground is drawn once, into a picture of its own. After that only the pieces in which something has changed are put together, from
 * the back to the front, in fast memory, and then copied to the screen.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace h1
{
    namespace
    {
        constexpr int CYCLOPS = 11, PHOENIX = 17, HYDRA = 22, DRAGON = 23;
        constexpr int GLOW = 228, HARM = 224, HELP = 247, GLOWS = 4, GLOW_MS = 160;
        constexpr int SWING_MS = 125, SHOT_MS = 83, HIT_MS = 83, WINCE_MS = 450, BIRD_MS = 189, LUCK_MS = 200, WALK_MS = 83, HOLD_MS = 100;
        constexpr int WALK_X = 160, WALK_Y = 215, FLY = 180, MISSILE = 2500; /* points in a second */
        constexpr int ROOT = 13; /* a walk's pictures go so far each */
        constexpr int SPLIT = 10; /* from this picture of .std on: shadows */
        constexpr Box AUTO_BUTTON = { 0, Arena::BAR, 48, Arena::H }, SKIP_BUTTON = { 592, Arena::BAR, 640, Arena::H };
        constexpr int OFF_X = 85, OFF_Y = 137, OFF_W = 470, OFF_H = 205; /* the offer to who gives up */
        constexpr int GEN_X = 195, GEN_Y = 61, GEN_W = 250, GEN_H = 202, GEN_SHADE = 16;
        constexpr int END_X = 159, END_Y = 3, END_W = 320, END_H = 458, OKAY_X = 120, OKAY_Y = 414, SCENE_X = 49, SCENE_Y = 38, SCENE_W = 223, SCENE_H = 125, STRIP = 640;

        Box around( const Box & a, const Box & b )
        {
            return a.empty() ? b : b.empty() ? a : Box{ std::min( a.x0, b.x0 ), std::min( a.y0, b.y0 ), std::max( a.x1, b.x1 ), std::max( a.y1, b.y1 ) };
        }
        Box frameBox( const Frame & f, const int x, const int y, const bool mirror )
        {
            return mirror ? Box{ x - f.x - f.w + 1, y + f.y, x - f.x + 1, y + f.y + f.h } : Box{ x + f.x, y + f.y, x + f.x + f.w, y + f.y + f.h };
        }
        void put( const Canvas & c, const Frame & f, const int x, const int y, const bool mirror )
        {
            mirror ? drawMirror( c, f, x, y ) : draw( c, f, x, y );
        }
        /* its corner there, whatever the picture says */
        void at( const Canvas & c, const Frame & f, const int x, const int y )
        {
            draw( c, f, x - f.x, y - f.y );
        }
        bool inside( const Box & b, const int x, const int y )
        {
            return x >= b.x0 && y >= b.y0 && x < b.x1 && y < b.y1;
        }
        bool solid( const Frame & f, const int x, const int y, const bool mirror, const int px, const int py )
        {
            uint8_t one = 0, two = 1;
            put( { &one, 1, { px, py, px + 1, py + 1 } }, f, x, y, mirror );
            put( { &two, 1, { px, py, px + 1, py + 1 } }, f, x, y, mirror );
            return one == two;
        }
        bool reaching( const int kind )
        {
            return kind == CYCLOPS || kind == PHOENIX || kind == DRAGON;
        }
        int tagX( const Unit & u, const int cell )
        {
            return feetX( cell ) + ( u.wide() ? ( u.side ? -95 : 75 ) : ( u.side ? -39 : 8 ) );
        }
        /* what is seen of a spell: which pictures, how often, and does he bend from the second time on */
        const char * const SPIRIT[] = { "magic01", "magic02", "magic03", "magic04", "magic06", "magic07", "magic08", "elecfire", "fireball", "meteor", "storm" };
        struct Looks
        {
            uint8_t which, times;
            bool bends;
        };
        constexpr Looks looksOf( const int spell )
        {
            switch ( spell ) {
            case SLOW:
            case BLIND:
            case HASTE:
                return { 1, 2, false };
            case PARALYZE:
                return { 2, 2, true };
            case TELEPORT:
                return { 3, 1, false };
            case CURSE:
                return { 4, 2, true };
            case BLESS:
                return { 5, 2, false };
            case ANTI_MAGIC:
                return { 5, 1, false };
            case TURN_UNDEAD:
                return { 6, 1, false };
            case LIGHTNING:
                return { 7, 1, false };
            case FIREBALL:
                return { 8, 1, false };
            case METEORS:
                return { 9, 1, false };
            case STORM:
                return { 10, 5, false };
            default:
                return { 0, 2, spell == BERSERK };
            }
        }
        constexpr int RAIN = 64, RAIN_COLS = 10, RAIN_ROWS = 7;
        /* a siege. Of castle0?.icn: */
        enum { OUTER_EDGE = 1, INNER_EDGE = 3, PAVING, RUBBLE_ODD, RUBBLE_EVEN, BACK_WALL, TOWER, BETWEEN, BROKEN };
        constexpr int TOWER_X = 28; /* the towers are drawn from right to left */
        constexpr int CATAPULT_X = 30, CATAPULT_Y = 380, ARM_MS = 80, THROWN = 7, SWUNG = 8, ARMS = 14, ARM_SHADE = 15; /* THROWN has a shadow of its own, the next one */
        constexpr int STONE_X = CATAPULT_X + 58, STONE_Y = CATAPULT_Y - 104, STONE_MS = 1500, SPIN_MS = 90, SPINS = 3, ARC = 150, STRUCK = 62;
        constexpr int CLOUD_X0 = 300, CLOUD_X1 = 490, CLOUD_FALLS = 5;
        constexpr int SLIT_X = 33, SLIT_Y = 24, BOLT = 1400, CHEST = 35;
        const char * const HITS[5] = { "physical.icn", "redfire.icn", "bluefire.icn", "electric.icn", "cloud.icn" };
    }

    /* more trees than mountains around */
    Arena::Field Arena::fieldAt( const Map & m, const int x, const int y )
    {
        Field f;
        f.ground = static_cast<uint8_t>( m.ground( x, y ) );
        int lead = 0;
        for ( int far = 0; far < 3; ++far )
            for ( int d = 0; d < 8; ++d ) {
                const int tx = x + World::DX[d] * far, ty = y + World::DY[d] * far;
                if ( !Map::in( tx, ty ) || m.at( tx, ty ).sprite1 == NO_SPRITE )
                    continue;
                const int group = m.at( tx, ty ).group1 % 16;
                lead += ( group == TREES ) - ( group == MOUNTAINS );
            }
        f.woods = lead > 0;
        return f;
    }

    bool Arena::open( const Agg & a, Battle & b, const Field & f, uint32_t seed, uint8_t * const screen, uint8_t * const band, const int bandSize )
    {
        static const char * const GROUNDS[7] = { "boat", "grass", "snow", "swamp", "lava", "desert", "dgrass" };
        static const char * const SKIES[7][2] = { { "boat", "boat" }, { "mtnwgrsf", "frstwgrs" }, { "snowmtnf", "snowfrst" }, { "swamp", "swamp" }, { "lava", "lava" }, { "desert", "desert" }, { "mtnwdrtf", "frstwdrt" } };
        close();
        _agg = &a;
        _battle = &b;
        _screen = screen;
        _band = band;
        _bandSize = bandSize;
        const bool siege = b.siege();
        _mine = b.computer( 0 ) && !b.computer( 1 );
        const int ground = std::min<int>( f.ground, 6 );
        char name[16];
        _back = static_cast<uint8_t *>( bigAlloc( W * BAR ) );
        _script.beat = static_cast<Beat *>( bigAlloc( Script::MOST * sizeof( Beat ) ) );
        if ( !_back || !_script.beat ) {
            close();
            lastError = "no memory for the battle";
            return false;
        }
        bool ok = darkMake( a, _dark ) && _font.load( a, "font.icn" ) && _little.load( a, "smalfont.icn" ) && _bar.load( a, "textbar.icn" ) && _tent.load( a, "tent.icn" ) && _spells.load( a, "spells.icn" );
        uint32_t fires = 0;
        for ( int i = 0; i < b.units(); ++i )
            fires |= 1u << b.unit( i ).breed().fire;
        for ( int i = 0; i < 5; ++i )
            ok = ok && ( !( fires >> i & 1 ) || _hits[i].load( a, HITS[i] ) );
        ok = ok && _birds[0].load( a, "moraleb.icn" ) && _birds[1].load( a, "moraleg.icn" ) && _lucks[0].load( a, "cloudluk.icn" )
             && _lucks[1].load( a, "rainbluk.icn" );
        int banks = 0;
        for ( int i = 0; i < b.units() && ok; ++i ) {
            const int kind = b.unit( i ).kind;
            int k = 0;
            while ( k < banks && _bank[k].kind != kind )
                ++k;
            _of[i] = static_cast<int8_t>( k );
            if ( k < banks )
                continue;
            static const char * const ENDS[BANKS] = { "std", "wlk", "atk" };
            _bank[banks++].kind = kind;
            for ( int j = 0; j < BANKS && ok; ++j )
                if ( j != SHOOT || BREED[kind].shots ) {
                    snprintf( name, sizeof name, "%s.%s", BREED[kind].file, ENDS[j] );
                    ok = _bank[k].icn[j].load( a, name );
                }
        }

        /* the ground, once for all */
        snprintf( name, sizeof name, "%s.bkg", SKIES[ground][f.woods] );
        uint8_t * const sky = ok ? pictureLoad( a, name, W, SKY ) : nullptr;
        Icn tiles;
        snprintf( name, sizeof name, "%s.xtl", GROUNDS[ground] );
        ok = sky && tiles.load( a, name );
        snprintf( name, sizeof name, "%s.obj", GROUNDS[ground] );
        ok = ok && _things.load( a, name );
        if ( ok ) {
            memcpy( _back, sky + 6, W * SKY );
            memset( _back + W * SKY, 0, W * ( BAR - SKY ) );
            static const uint8_t VARIANTS[11] = { 4, 4, 5, 5, 6, 6, 7, 7, 8, 9, 10 };
            const Canvas field = { _back + W * SKY, W, { 0, SKY, W, BAR } };
            for ( int row = 0; row <= 5; ++row )
                for ( int col = -2; col <= 7; ++col ) {
                    const int mixed = ( ( col * 37 + row * 61 + col * row * 17 + 5 ) % 11 + 11 ) % 11;
                    if ( VARIANTS[mixed] < tiles.count() )
                        h1::draw( field, tiles.frame( VARIANTS[mixed] ), FEET_X + col * STEP_X + ( row & 1 ) * STEP_X / 2, FEET_Y + row * STEP_Y );
                }
            /* what stands in the way; two in one cell: the later one is there */
            const auto roll = [&seed]( const uint32_t n ) {
                seed = seed * 1103515245u + 12345u;
                return static_cast<int>( ( seed >> 8 ) % n );
            };
            for ( int i = siege ? 0 : roll( 4 ); i > 0; --i ) {
                const int cell = 2 + roll( 3 ) + COLS * roll( ROWS );
                int frame = roll( 3 ), k = 0;
                if ( frame == 2 && ( ground == WATERY || ground == LAVA ) )
                    frame = 0;
                while ( k < _obstacles && _obstacle[k].cell != cell )
                    ++k;
                _obstacle[k] = { cell, frame % _things.count() };
                _obstacles += k == _obstacles;
                b.block( cell );
            }
        }
        bigFree( sky );
        ok = ok && ( !siege || siegeOpen() );
        if ( !ok ) {
            close();
            return false;
        }
        sound( "prebattl.82m" );
        for ( int i = 0; i < b.units(); ++i ) {
            _cell[i] = b.unit( i ).cell;
            _many[i] = b.unit( i ).many;
            _spell[i] = NO_SPELL;
            rest( i );
            _was[i] = _look[i];
        }
        return true;
    }

    void Arena::close()
    {
        paneClose();
        for ( Bank & b : _bank ) {
            b.kind = -1;
            for ( Icn & i : b.icn )
                i.drop();
        }
        for ( Icn * const i : { &_bar, &_tent, &_things, &_spells, &_birds[0], &_birds[1], &_lucks[0], &_lucks[1], &_castle, &_keep, &_catapult, &_boulder } )
            i->drop();
        _works = {};
        for ( Icn & i : _hits )
            i.drop();
        for ( Icn & i : _magic )
            i.drop();
        _font.drop();
        _little.drop();
        bigFree( _back );
        bigFree( _script.beat );
        _back = nullptr;
        _script = {};
        memset( _thing, 0, sizeof _thing );
        memset( _thingWas, 0, sizeof _thingWas );
        _agg = nullptr;
        _battle = nullptr;
        _acting = _glow = _barPressed = -1;
        _beat = _obstacles = _dirts = _tick = 0;
        _playing = _over = _waiting = _begun = _bare = _again = automatic = false;
        _rain = _rainWas = -1;
        _drain = 0;
        _aim = {};
        _hold = 0;
        _text[0] = 0;
    }

    /* ---- a siege ---- */
    bool Arena::siegeOpen()
    {
        char castle[16], keep[16];
        const int look = _battle->army( 1 ).keep.side % 4; /* castle00 to 03 go as Side */
        snprintf( castle, sizeof castle, "castle%02d.icn", look );
        snprintf( keep, sizeof keep, "keep%02d.icn", look );
        if ( !_castle.load( *_agg, castle ) || !_keep.load( *_agg, keep ) || !_catapult.load( *_agg, "catapult.icn" ) || !_boulder.load( *_agg, "boulder.icn" ) )
            return false;
        if ( _castle.count() <= BROKEN || _keep.count() < 4 || _catapult.count() <= ARM_SHADE + 1 || _boulder.count() < SPINS ) {
            lastError = "no pictures of a siege";
            return false;
        }
        for ( int i = 0; i < ROWS; ++i )
            _works.wall[i] = static_cast<int8_t>( _battle->wall( i ) );
        _works.at = _works.cloud = -1;
        _worksWas = _works;
        yard();
        return true;
    }
    /* all of it is painted each time, in the same order, so it does not matter when a part of the wall falls */
    void Arena::yard()
    {
        const Canvas all = { _back, W, { 0, 0, W, BAR } }, ground = { _back + W * SKY, W, { 0, SKY, W, BAR } };
        const auto put = [&]( const int frame, const int col, const int row ) { h1::draw( ground, _castle.frame( frame ), feetX( row * COLS ) + col * STEP_X, feetY( row * COLS ) ); };
        for ( int row = 0; row < ROWS; ++row ) {
            const bool odd = row & 1;
            for ( int col = WALL + 1; col <= COLS; ++col )
                put( PAVING, col, row );
            put( odd ? INNER_EDGE : OUTER_EDGE, odd ? WALL + 1 : COLS, row );
            if ( !_works.wall[row] )
                put( odd ? RUBBLE_ODD : RUBBLE_EVEN, WALL, row );
        }
        for ( const int x : { 639, 529 } )
            h1::draw( all, _castle.frame( BACK_WALL ), x, FEET_Y );
        const Frame f = _keep.frame( 0 );
        at( all, f, W - f.w, 0 );
    }
    /* a part of the wall, and what joins it to the next one */
    void Arena::wall( const Canvas & c, const int row ) const
    {
        const int cell = row * COLS + WALL;
        if ( !_works.wall[row] )
            return;
        const Frame tower = _castle.frame( _works.wall[row] == WHOLE_WALL ? TOWER : BROKEN );
        drawMirror( c, tower, feetX( cell ) + TOWER_X, feetY( cell ) );
        const Frame f = _castle.frame( BETWEEN );
        const int x = feetX( WALL ) + f.x, y = feetY( cell );
        if ( row < ROWS - 1 )
            row & 1 ? drawMirror( c, f, x + f.w - 1 + f.x, y ) : h1::draw( c, f, x - f.x, y );
    }
    /* one puff where a stone has struck, up to three where the wall falls, cut off at the edges of a window */
    void Arena::cloud( const Canvas & c ) const
    {
        const int row = _works.at, k = _works.cloud, x = feetX( row * COLS + WALL ), y = feetY( row * COLS );
        const Box window = Box{ CLOUD_X0, row * STEP_Y - 30, CLOUD_X1, row * STEP_Y + 190 }.cut( c.box );
        if ( window.empty() )
            return;
        const Canvas in = { c.px + ( window.y0 - c.box.y0 ) * c.stride + window.x0 - c.box.x0, c.stride, window };
        const Icn & icn = _hits[CLOUD];
        const bool odd = row & 1, last = row == ROWS - 1;
        h1::draw( in, icn.frame( k ), x + 15, y - ( row ? 36 : 20 ) );
        if ( !_works.broken )
            return;
        h1::draw( in, icn.frame( k ), x + ( last ? 15 : odd ? 8 : -8 ), y + ( last ? 8 : 40 ) );
        if ( k && !last )
            h1::draw( in, icn.frame( k - 1 ), x + ( odd ? -32 : 40 ), y + 60 );
    }
    void Arena::centred( const Icn & icn, const int frame, const int x, const int y )
    {
        const Frame f = icn.frame( frame );
        _thing[MISSILE_SLOT] = { static_cast<int16_t>( x - f.w / 2 ), static_cast<int16_t>( y - f.h / 2 ), &icn, static_cast<int16_t>( frame ), 0 };
    }
    /* the arm goes up, the stone flies, the cloud, and it is loaded again */
    bool Arena::stone( const Beat & b, int t )
    {
        constexpr int UP = ( SWUNG + 1 ) * ARM_MS;
        const int clouds = _hits[CLOUD].count();
        _thing[MISSILE_SLOT] = {};
        if ( t < UP ) {
            _works.arm = static_cast<int8_t>( t / ARM_MS );
            return false;
        }
        t -= UP;
        _works.arm = SWUNG;
        if ( t < STONE_MS ) {
            const int cell = b.at * COLS + WALL, x1 = feetX( cell ), y1 = feetY( cell ) - STRUCK;
            const float part = static_cast<float>( t ) / STONE_MS;
            centred( _boulder, t / SPIN_MS % SPINS, STONE_X + ( x1 - STONE_X ) * t / STONE_MS, STONE_Y + ( y1 - STONE_Y ) * t / STONE_MS - static_cast<int>( ARC * sinf( 3.14159265f * part ) ) );
            return false;
        }
        t -= STONE_MS;
        const int k = t / HIT_MS;
        if ( !_paces ) {
            _paces = 1;
            sound( "catsnd02.82m" );
        }
        if ( k >= CLOUD_FALLS && _works.wall[b.at] != b.many ) {
            _works.wall[b.at] = static_cast<int8_t>( b.many );
            if ( !b.many )
                yard();
        }
        _works.broken = !b.many;
        _works.at = k < clouds ? b.at : -1;
        _works.cloud = static_cast<int8_t>( k < clouds ? k : -1 );
        if ( k < clouds )
            return false;
        t = ( t - clouds * HIT_MS ) / ARM_MS + SWUNG + 1;
        _works.arm = static_cast<int8_t>( t < ARMS ? t : 0 );
        _works.broken = 0;
        return t >= ARMS;
    }
    bool Arena::bolt( const Beat & b, const int t )
    {
        const int x0 = W - _keep.frame( 0 ).w + SLIT_X, y0 = SLIT_Y, dx = feetX( _cell[b.at] ) - x0, dy = feetY( _cell[b.at] ) - CHEST - y0;
        const float far = sqrtf( static_cast<float>( dx * dx + dy * dy ) ), steep = atan2f( static_cast<float>( dy ), fabsf( static_cast<float>( dx ) ) ) * 57.29578f;
        const int ms = std::max( static_cast<int>( far * 1000 / BOLT ), 80 );
        _thing[MISSILE_SLOT] = {};
        if ( t >= ms )
            return true;
        centred( _keep, steep >= 60 ? 3 : steep >= 25 ? 2 : 1, x0 + dx * t / ms, y0 + dy * t / ms );
        return false;
    }

    /* ---- how one looks ---- */
    const Icn & Arena::pictures( const int who, const int bank ) const
    {
        return _bank[_of[who]].icn[bank];
    }
    Arena::Look Arena::stand( const int who, const bool left ) const
    {
        const Unit & u = _battle->unit( who );
        const int cell = _cell[who];
        const bool away = left != ( u.side == 1 );
        Look l;
        memset( &l, 0, sizeof l );
        l.x = static_cast<int16_t>( feetX( cell ) + ( u.wide() && away ? ( u.side ? -STEP_X : STEP_X ) : 0 ) );
        l.y = static_cast<int16_t>( feetY( cell ) );
        l.many = _many[who];
        l.bank = STAND;
        l.body = 1;
        l.over = -1;
        l.shade = static_cast<int8_t>( u.kind == HYDRA ? 9 : reaching( u.kind ) ? 16 : SPLIT );
        l.mirror = left;
        l.there = _many[who] > 0;
        l.tag = l.there && !_bare;
        l.row = static_cast<uint8_t>( cell / COLS );
        l.cell = static_cast<uint8_t>( cell );
        l.spell = _spell[who];
        return l;
    }
    void Arena::rest( const int who )
    {
        _left[who] = _battle->unit( who ).side == 1;
        _look[who] = stand( who, _left[who] );
    }
    void Arena::wince( const int who )
    {
        Look & l = _look[who];
        const int kind = _battle->unit( who ).kind;
        l = stand( who, _left[who] );
        l.body = 2;
        l.shade = static_cast<int8_t>( kind == HYDRA ? 10 : reaching( kind ) ? 17 : 11 );
    }

    Box Arena::boxOf( const int who, const Look & l ) const
    {
        if ( !l.there )
            return {};
        const Icn & icn = pictures( who, l.bank );
        Box b = frameBox( icn.frame( l.body ), l.x, l.y, l.mirror );
        if ( l.over >= 0 )
            b = around( b, frameBox( icn.frame( l.over ), l.x, l.y, l.mirror ) );
        if ( l.shade >= 0 )
            b = around( b, frameBox( icn.frame( l.shade ), l.x, l.y, l.mirror ) );
        if ( l.hue )
            b = around( b, frameBox( icn.frame( 0 ), l.x, l.y, l.mirror ) );
        if ( l.tag ) {
            const int x = tagX( _battle->unit( who ), l.cell ), y = feetY( l.cell );
            b = around( b, { x - 6, y - 12, x + 26, y + 2 } );
            if ( l.spell != NO_SPELL )
                b = around( b, { x - 8, y - 39, x + 36, y + 6 } );
        }
        return b;
    }
    Box Arena::boxOf( const Thing & t )
    {
        if ( !t.icn )
            return {};
        const Frame f = t.icn->frame( t.frame );
        return { t.x, t.y, t.x + f.w, t.y + f.h };
    }

    void Arena::unit( const Canvas & c, const int who ) const
    {
        const Look & l = _look[who];
        const Unit & u = _battle->unit( who );
        const Icn & icn = pictures( who, l.bank );
        if ( l.hue ) { /* its shape is a point larger on all sides, and the body covers the rest */
            uint8_t flat[256];
            memset( flat, l.hue, sizeof flat );
            drawShade( c, icn.frame( 0 ), l.x, l.y, l.mirror, flat );
        }
        put( c, icn.frame( l.body ), l.x, l.y, l.mirror );
        if ( l.over >= 0 )
            put( c, icn.frame( l.over ), l.x, l.y, l.mirror );
        if ( !l.tag )
            return;
        const int x = tagX( u, l.cell ), y = feetY( l.cell ) - 11;
        char n[8];
        snprintf( n, sizeof n, "%d", l.many );
        if ( l.spell != NO_SPELL ) /* it looks out from behind the number */
            h1::draw( c, _spells.frame( SPELL[l.spell].icon ), x - 8, y - 28 );
        at( c, _bar.frame( 5 ), x, y );
        _little.middle( c, x + 10, y + 8, n );
    }

    void Arena::tent( const Canvas & c, const int side ) const
    {
        const Hero * const h = _battle->army( side ).hero;
        if ( !h )
            return;
        const int look = CREST[h->side], x = side ? 560 : 48, y = side ? 235 : 155;
        const Frame body = _tent.frame( look );
        if ( side )
            drawMirror( c, body, W - 1 + body.x, 172 );
        else
            h1::draw( c, body, -body.x, 89 );
        at( c, _tent.frame( 4 + h->owner % PLAYERS ), x, y );
        h1::draw( c, _tent.frame( 8 + look ), x + 8, y + 16 );
    }
    int Arena::tentAt( const int x, const int y ) const
    {
        for ( int side = 0; side < 2; ++side ) {
            const Hero * const h = _battle->army( side ).hero;
            if ( !h )
                continue;
            const Frame body = _tent.frame( CREST[h->side] ), flag = _tent.frame( 4 );
            if ( !( side ? solid( body, W - 1 + body.x, 172, true, x, y ) : solid( body, -body.x, 92, false, x, y ) ) && !solid( flag, side ? 560 : 48, side ? 235 : 155, false, x, y ) )
                continue;
            for ( int i = 0; i < _battle->units(); ++i ) /* who stands before it is meant */
                if ( const Look & l = _look[i]; l.there && l.row > side + 1 && solid( pictures( i, l.bank ).frame( l.body ), l.x, l.y, l.mirror, x, y ) )
                    return -1;
            return side;
        }
        return -1;
    }

    /* ---- the picture ---- */
    void Arena::draw( const Canvas & c ) const
    {
        const Box & b = c.box;
        for ( int y = b.y0; y < b.y1; ++y )
            memcpy( c.px + ( y - b.y0 ) * c.stride, _back + y * W + b.x0, b.x1 - b.x0 );
        const auto shade = [&]( const int i ) {
            const Look & l = _look[i];
            if ( l.there && l.shade >= 0 )
                drawShade( c, pictures( i, l.bank ).frame( l.shade ), l.x, l.y, l.mirror, _dark );
        };
        const bool siege = _castle.count();
        if ( siege ) {
            drawShade( c, _catapult.frame( ARM_SHADE + ( _works.arm == THROWN ) ), CATAPULT_X, CATAPULT_Y, false, _dark );
            h1::draw( c, _catapult.frame( _works.arm ), CATAPULT_X, CATAPULT_Y );
        }
        for ( int row = 0; row < ROWS; ++row ) {
            for ( int i = 0; i < _battle->units(); ++i )
                if ( _look[i].row == row && !_look[i].high )
                    shade( i );
            if ( siege )
                wall( c, row );
            for ( int i = 0; i < _obstacles; ++i )
                if ( _obstacle[i].cell / COLS == row )
                    h1::draw( c, _things.frame( _obstacle[i].frame ), feetX( _obstacle[i].cell ), feetY( _obstacle[i].cell ) );
            for ( int i = 0; i < _battle->units(); ++i )
                if ( _look[i].there && _look[i].row == row && !_look[i].high )
                    unit( c, i );
            if ( row == 1 || row == 2 ) /* before those of its row: a gargoyle's tail is behind the flag */
                tent( c, row - 1 );
        }
        for ( int i = 0; i < _battle->units(); ++i )
            if ( _look[i].there && _look[i].high ) {
                shade( i );
                unit( c, i );
            }
        for ( const Thing & t : _thing )
            if ( t.icn ) {
                const Frame f = t.icn->frame( t.frame );
                t.mirror ? drawMirror( c, f, t.x + f.w - 1 + f.x, t.y - f.y ) : at( c, f, t.x, t.y );
            }
        if ( siege && _works.at >= 0 )
            cloud( c );
        if ( _rain >= 0 && _rain < _magic[looksOf( STORM ).which].count() ) {
            const Frame f = _magic[looksOf( STORM ).which].frame( _rain );
            for ( int i = 0; i < RAIN_COLS * RAIN_ROWS; ++i )
                h1::draw( c, f, i % RAIN_COLS * RAIN, i / RAIN_COLS * RAIN );
        }
        if ( _pane )
            paneDraw( c );
    }
    void Arena::part( Box b )
    {
        b = b.cut( { 0, 0, W, BAR } );
        if ( b.empty() )
            return;
        b.x0 &= ~3;
        b.x1 = ( b.x1 + 3 ) & ~3;
        const int w = b.x1 - b.x0, most = _bandSize / w;
        redrawn += static_cast<uint32_t>( w * ( b.y1 - b.y0 ) );
        for ( int y = b.y0; y < b.y1; y += most ) {
            const Canvas c = { _band, w, { b.x0, y, b.x1, std::min( y + most, b.y1 ) } };
            draw( c );
            for ( int i = y; i < c.box.y1; ++i )
                memcpy( _screen + i * W + b.x0, _band + ( i - y ) * w, w );
        }
    }
    void Arena::touch( const Box & b )
    {
        if ( b.empty() )
            return;
        for ( int i = 0; i < _dirts; ++i ) /* those that lie on each other are one */
            if ( !_dirt[i].cut( b ).empty() ) {
                const Box both = around( _dirt[i], b );
                _dirt[i] = _dirt[--_dirts];
                touch( both );
                return;
            }
        if ( _dirts == static_cast<int>( std::size( _dirt ) ) ) {
            const Box both = around( _dirt[--_dirts], b );
            touch( both );
            return;
        }
        _dirt[_dirts++] = b;
    }
    void Arena::update()
    {
        for ( int i = 0; i < _battle->units(); ++i )
            if ( memcmp( &_look[i], &_was[i], sizeof( Look ) ) ) {
                touch( boxOf( i, _was[i] ) );
                touch( boxOf( i, _look[i] ) );
                _was[i] = _look[i];
            }
        for ( int i = 0; i < static_cast<int>( std::size( _thing ) ); ++i ) {
            const Thing & a = _thing[i];
            Thing & w = _thingWas[i];
            if ( a.icn == w.icn && a.x == w.x && a.y == w.y && a.frame == w.frame && a.mirror == w.mirror )
                continue;
            touch( boxOf( w ) );
            touch( boxOf( a ) );
            w = a;
        }
        if ( memcmp( &_works, &_worksWas, sizeof _works ) ) {
            if ( _works.arm != _worksWas.arm )
                touch( { 0, CATAPULT_Y - 110, 150, CATAPULT_Y + 5 } );
            for ( const Works * const w : { &_works, &_worksWas } )
                if ( w->at >= 0 )
                    touch( { CLOUD_X0, w->at * STEP_Y - 30, CLOUD_X1, w->at * STEP_Y + 190 } );
            for ( int i = 0; i < ROWS; ++i )
                if ( _works.wall[i] != _worksWas.wall[i] )
                    touch( { 330, feetY( i * COLS ) - 135, 480, feetY( i * COLS ) + 65 } );
            _worksWas = _works;
        }
        if ( _rain != _rainWas )
            touch( { 0, 0, W, RAIN * RAIN_ROWS } );
        _rainWas = _rain;
        for ( int i = 0; i < _dirts; ++i )
            part( _dirt[i] );
        _dirts = 0;
    }
    void Arena::all()
    {
        _dirts = 0;
        for ( int i = 0; i < _battle->units(); ++i )
            _was[i] = _look[i];
        memcpy( _thingWas, _thing, sizeof _thing );
        _rainWas = _rain;
        _worksWas = _works;
        part( { 0, 0, W, BAR } );
        bar();
    }

    /* ---- the line below ---- */
    void Arena::bar()
    {
        const Canvas c = { _band, W, { 0, BAR, W, H } };
        at( c, _bar.frame( 1 + ( _barPressed == 0 || automatic ) ), AUTO_BUTTON.x0, BAR );
        at( c, _bar.frame( 3 + ( _barPressed == 1 ) ), SKIP_BUTTON.x0, BAR );
        const Frame half = _bar.frame( 0 );
        drawMirror( c, half, 319 + half.x, BAR );
        h1::draw( c, half, 320, BAR );
        _font.middle( c, W / 2, BAR + 15, _text );
        memcpy( _screen + BAR * W, _band, W * ( H - BAR ) );
    }
    void Arena::say( const char * const s )
    {
        if ( !strcmp( s, _text ) )
            return;
        snprintf( _text, sizeof _text, "%s", s );
        bar();
    }
    void Arena::hint( const char * const fmt, ... )
    {
        char s[sizeof _text];
        va_list va;
        va_start( va, fmt );
        vsnprintf( s, sizeof s, fmt, va );
        va_end( va );
        say( s );
    }
    void Arena::hintOf( const int who, const Action & a )
    {
        const Unit & u = _battle->unit( who );
        const char * const whom = a.at >= 0 ? _battle->unit( a.at ).breed().name : "";
        if ( a.what == Action::SHOOT )
            hint( "Shoot %s(%d shot%s left)", whom, u.shots, u.shots > 1 ? "s" : "" );
        else if ( a.what == Action::STRIKE )
            hint( "Attack %s", whom );
        else if ( a.what == Action::MOVE )
            hint( "%s %s here.", u.flies() ? "Fly" : "Move", u.breed().name );
    }

    /* ---- what happens is played ---- */
    void Arena::effect( const int slot, const int who, const Icn & icn, const int frame )
    {
        Thing & t = _thing[slot];
        if ( frame < 0 || frame >= icn.count() ) {
            t = {};
            return;
        }
        const Unit & u = _battle->unit( who );
        const Look l = stand( who, _left[who] );
        const Frame f = icn.frame( frame );
        const int x = l.x + ( u.wide() ? ( _left[who] ? -STEP_X / 2 : STEP_X / 2 ) : 0 );
        t = { static_cast<int16_t>( std::max( x + f.x, 0 ) ), static_cast<int16_t>( std::max( l.y + f.y, 0 ) ), &icn, static_cast<int16_t>( frame ), 0 };
    }

    void Arena::effectAt( const int slot, const int cell, const Icn & icn, const int frame, const bool mirror )
    {
        Thing & t = _thing[slot];
        if ( frame < 0 || frame >= icn.count() ) {
            t = {};
            return;
        }
        const Frame f = icn.frame( frame );
        const Box b = frameBox( f, feetX( cell ), feetY( cell ), mirror );
        t = { static_cast<int16_t>( b.x0 ), static_cast<int16_t>( b.y0 ), &icn, static_cast<int16_t>( frame ), mirror };
    }
    const Icn & Arena::spirit( const int spell )
    {
        const int i = looksOf( spell ).which;
        char name[16];
        snprintf( name, sizeof name, "%s.icn", SPIRIT[i] );
        if ( !_magic[i].count() )
            _magic[i].load( *_agg, name ); /* without it nothing is seen, that is all */
        return _magic[i];
    }
    /* what comes down on a place, or on all of the field */
    bool Arena::area( const Beat & b, const int t )
    {
        if ( b.many == ARMAGEDDON ) {
            _drain = std::min( 1 + t * 12 / 1000, DRAINS );
            return t >= DRAINS * 1000 / 12;
        }
        const Icn & icn = spirit( b.many );
        const int k = t / HIT_MS;
        const bool over = k >= looksOf( b.many ).times * icn.count();
        if ( b.many == STORM )
            _rain = over ? -1 : k % icn.count();
        else if ( b.many == FIREBALL )
            for ( int i = 0; i < 2; ++i )
                effectAt( i, b.at, icn, over ? -1 : k, i );
        else
            for ( int d = -1; d < 6; ++d ) {
                const int cell = d < 0 ? b.at : beside( b.at, d );
                effectAt( d + 1, std::max( cell, 0 ), icn, over || cell < 0 ? -1 : k );
            }
        return over;
    }

    /* the way: on foot from cell to cell, a flyer straight there */
    bool Arena::move( const Beat & b, int t )
    {
        const Unit & u = _battle->unit( b.who );
        const bool flies = b.what == Beat::FLY;
        bool left = u.side == 1;
        int from = _cell[b.who], gone = 0;
        for ( int i = 0; i < b.n; ++i ) {
            const int to = b.path[i], dx = feetX( to ) - feetX( from ), dy = feetY( to ) - feetY( from );
            if ( ( flies || !dy ) && dx )
                left = dx < 0;
            const int ms = std::max( flies ? static_cast<int>( sqrtf( static_cast<float>( dx * dx + dy * dy ) ) ) * 1000 / FLY : std::max( std::abs( dx ) * 1000 / WALK_X, std::abs( dy ) * 1000 / WALK_Y ), 1 );
            if ( t < ms ) {
                constexpr int BEAT_MS = STEP_X * 1000 / FLY; /* a flyer's wings are heard once a cell */
                if ( const int pace = flies ? ( gone + t ) / BEAT_MS : i; pace > _paces ) {
                    _paces = static_cast<int16_t>( pace );
                    soundOf( "move", u.kind, 100 );
                }
                Look & l = _look[b.who];
                const int8_t home = _cell[b.who];
                _cell[b.who] = static_cast<int8_t>( from );
                l = stand( b.who, left );
                _cell[b.who] = home;
                const int k = flies ? ( gone + t ) / WALK_MS % 6 : t * 6 / ms;
                l.bank = WALK;
                l.body = static_cast<int8_t>( k );
                l.shade = static_cast<int8_t>( 6 + k );
                l.x = static_cast<int16_t>( l.x + dx * t / ms + ( left ? ROOT : -ROOT ) * k );
                l.y = static_cast<int16_t>( l.y + dy * t / ms );
                l.high = flies;
                l.tag = 0;
                return false;
            }
            t -= ms;
            gone += ms;
            from = to;
        }
        return true;
    }

    void Arena::cast( const int spell )
    {
        static const int8_t SOUND[] = { 8, 6, 9, 10, 13, -1, -1, 12, 3, 1, 7, 11, 5, -1, -1, 14, 0, 18, 2, 16, -1, -1, -1, 15, 4, 17 }; /* as SPELL has them */
        if ( spell >= 0 && spell < static_cast<int>( std::size( SOUND ) ) && SOUND[spell] >= 0 )
            soundOf( "spell", SOUND[spell], 100 );
    }
    void Arena::begin( const Beat & b )
    {
        const auto middle = [this]( const int who ) { return feetX( _cell[who] ) + ( _battle->unit( who ).wide() ? ( _battle->unit( who ).side ? -STEP_X / 2 : STEP_X / 2 ) : 0 ); };
        switch ( b.what ) {
        case Beat::SAY:
            say( b.text );
            if ( b.good )
                sound( "rsbryfzl.82m" );
            break;
        case Beat::WALK:
        case Beat::FLY:
            _glow = -1;
            _paces = -1;
            break;
        case Beat::SWING:
            _left[b.who] = middle( b.at ) < middle( b.who );
            soundOf( "atksnd", _battle->unit( b.who ).kind, 100 );
            break;
        case Beat::MAGIC:
        case Beat::JUMP:
            cast( b.what == Beat::JUMP ? static_cast<int>( TELEPORT ) : b.many );
            _paces = 0;
            break;
        case Beat::MORALE:
            sound( b.good ? "goodmrle.82m" : "badmrle.82m" );
            break;
        case Beat::LUCK:
            sound( b.good ? "goodluck.82m" : "badluck.82m" );
            break;
        case Beat::BOLT:
            sound( "shoot01.82m" );
            break;
        case Beat::SHOT: {
            const int a = _cell[b.who], to = _cell[b.at];
            _left[b.who] = to % COLS < a % COLS || ( to % COLS == a % COLS && ( a / COLS & 1 ) );
            soundOf( "shoot", _battle->unit( b.who ).kind, 100 );
            break;
        }
        case Beat::AREA:
            _bare = b.many == ARMAGEDDON;
            cast( b.many );
            for ( int i = 0; i < _battle->units() && _bare; ++i )
                rest( i );
            break;
        case Beat::STONE:
            if ( !_hits[CLOUD].count() )
                _hits[CLOUD].load( *_agg, HITS[CLOUD] );
            _paces = 0;
            sound( "catsnd00.82m" );
            break;
        case Beat::HURT:
            if ( !_hits[b.many].count() )
                _hits[b.many].load( *_agg, HITS[b.many] );
            for ( int i = 0; i < b.n; ++i ) {
                const Beat::Hit & h = b.hit[i];
                const auto kind = [&]( const Beat::Hit & o ) { return _battle->unit( o.who ).kind; };
                if ( std::none_of( b.hit, b.hit + i, [&]( const Beat::Hit & o ) { return kind( o ) == kind( h ); } ) )
                    soundOf( "wince", kind( h ), 100 );
                _many[h.who] = h.many;
                if ( _spell[h.who] == BLIND || _spell[h.who] == PARALYZE )
                    _spell[h.who] = NO_SPELL;
                wince( h.who );
                _look[h.who].there = 1; /* until the blood covers him */
            }
            break;
        case Beat::GROW:
            _many[b.who] = b.many;
            _look[b.who].many = b.many;
            break;
        default:
            break;
        }
    }

    bool Arena::play( const Beat & b, const int t )
    {
        switch ( b.what ) {
        case Beat::WALK:
        case Beat::FLY:
            if ( !move( b, t ) )
                return false;
            _cell[b.who] = b.path[b.n - 1];
            rest( b.who );
            return true;
        case Beat::SWING: {
            const Unit & u = _battle->unit( b.who );
            const int steps = reaching( u.kind ) ? 2 + b.n : 1, k = std::min( t / SWING_MS, steps - 1 );
            const int dy = _cell[b.at] / COLS - _cell[b.who] / COLS, way = dy < 0 ? 0 : dy ? 2 : 1;
            Look & l = _look[b.who];
            l = stand( b.who, _left[b.who] );
            if ( u.kind == HYDRA ) {
                static const int8_t BODY[3] = { 7, 5, 6 }, SHADE[3] = { 15, 13, 14 };
                l.body = BODY[way];
                l.shade = SHADE[way];
            }
            else {
                l.body = 5;
                l.over = static_cast<int8_t>( 6 + 3 * k + way );
                l.shade = static_cast<int8_t>( ( reaching( u.kind ) ? 21 : 15 ) + 3 * k + way );
            }
            return t >= steps * SWING_MS;
        }
        case Beat::SHOT: {
            const int k = std::min( t / SHOT_MS, 3 ), fly = t - 4 * SHOT_MS;
            Look & l = _look[b.who];
            l = stand( b.who, _left[b.who] );
            l.bank = SHOOT;
            l.body = 0;
            l.over = static_cast<int8_t>( 1 + k );
            l.shade = static_cast<int8_t>( 10 + k );
            _thing[MISSILE_SLOT] = {};
            if ( fly < 0 )
                return false;
            const Unit & at = _battle->unit( b.at );
            const int from = _cell[b.who], to = _cell[b.at] + ( at.wide() ? ( at.side ? -1 : 1 ) : 0 );
            const int dc = to % COLS - from % COLS, dr = to / COLS - from / COLS, far = std::abs( dc ), high = std::abs( dr ), sign = ( dr > 0 ) - ( dr < 0 );
            static const int8_t RAISED[5] = { -20, -15, 0, 15, 20 };
            const int frame = 7 + sign * ( ( high > 1 ) + ( far <= 3 && high > 2 ) + ( far <= 3 && high == 1 ) );
            const int x0 = feetX( from ) + ( _left[b.who] ? -80 : 80 ), y0 = feetY( from ) - 90 + RAISED[std::clamp( frame, 5, 9 ) - 5], x1 = feetX( to ), y1 = feetY( to ) - 90;
            const int ms = static_cast<int>( sqrtf( static_cast<float>( ( x1 - x0 ) * ( x1 - x0 ) + ( y1 - y0 ) * ( y1 - y0 ) ) ) ) * 1000 / MISSILE;
            if ( fly >= ms )
                return true;
            const Icn & icn = pictures( b.who, SHOOT );
            if ( icn.count() <= 9 )
                return true;
            const Frame f = icn.frame( std::clamp( frame, 5, 9 ) );
            const int x = x0 + ( x1 - x0 ) * fly / ms, y = y0 + ( y1 - y0 ) * fly / ms;
            _thing[MISSILE_SLOT] = { static_cast<int16_t>( dc < 0 ? x - f.x - f.w + 1 : x + f.x ), static_cast<int16_t>( y + f.y ), &icn, static_cast<int16_t>( std::clamp( frame, 5, 9 ) ), dc < 0 };
            return false;
        }
        case Beat::HURT: {
            const int fire = b.many;
            const Icn & icn = _hits[fire];
            const int k = t / HIT_MS, covered = fire == PHYSICAL ? 5 : icn.count() - 1;
            bool blood = false;
            for ( int i = 0; i < b.n; ++i ) {
                if ( !b.hit[i].fell )
                    continue;
                blood = true;
                effect( i, b.hit[i].who, icn, k );
                if ( !b.hit[i].many && k >= covered )
                    _look[b.hit[i].who].there = 0;
            }
            if ( blood ? k < icn.count() : t < WINCE_MS )
                return false;
            for ( int i = 0; i < b.n; ++i ) {
                effect( i, b.hit[i].who, icn, -1 );
                rest( b.hit[i].who );
            }
            return true;
        }
        case Beat::MAGIC: {
            const Looks looks = looksOf( b.many );
            const Icn & icn = spirit( b.many );
            const int k = t / HIT_MS;
            const bool over = k >= looks.times * icn.count();
            for ( int i = 0; i < b.n; ++i ) {
                const int who = b.hit[i].who;
                if ( looks.bends && ( b.good || k >= icn.count() ) )
                    wince( who );
                effect( i, who, icn, over ? -1 : k % icn.count() );
                if ( !over )
                    continue;
                _spell[who] = static_cast<uint8_t>( b.hit[i].many );
                rest( who );
            }
            return over || !b.n;
        }
        case Beat::AREA:
            return area( b, t );
        case Beat::JUMP: {
            const Icn & icn = spirit( TELEPORT );
            const int k = t / HIT_MS, n = icn.count();
            if ( k >= n && !_paces ) {
                _paces = 1;
                sound( "telein.82m" );
            }
            if ( k >= n && _cell[b.who] != b.at ) {
                _cell[b.who] = b.at;
                rest( b.who );
            }
            effect( 0, b.who, icn, k < n ? k : k - n );
            return k >= 2 * n;
        }
        case Beat::CALM:
            _spell[b.who] = NO_SPELL;
            rest( b.who );
            return true;
        case Beat::MORALE:
        case Beat::LUCK: {
            const bool bird = b.what == Beat::MORALE;
            const Icn & icn = ( bird ? _birds : _lucks )[b.good];
            const int k = t / ( bird ? BIRD_MS : LUCK_MS );
            if ( bird && !b.good )
                wince( b.who );
            effect( 0, b.who, icn, k );
            if ( k < icn.count() )
                return false;
            rest( b.who );
            return true;
        }
        case Beat::STONE:
            return stone( b, t );
        case Beat::BOLT:
            return bolt( b, t );
        case Beat::REST:
            rest( b.who );
            return true;
        case Beat::PAUSE:
            return t >= b.many;
        default:
            return true;
        }
    }

    void Arena::begun()
    {
        aimEnd();
        _waiting = false;
        _playing = true;
        _begun = false;
        _beat = 0;
        _since = _ms;
    }
    void Arena::perform( const Action & a )
    {
        _script.n = 0;
        _battle->act( _acting, a, _script );
        begun();
    }
    void Arena::conjure( const Cast & c )
    {
        _script.n = 0;
        _again = _battle->cast( _battle->unit( _acting ).side, c, _script );
        begun();
    }

    /* the turn of one who is not asked, or who is berserk */
    void Arena::decide()
    {
        const int side = _battle->unit( _acting ).side;
        const bool asked = !_battle->computer( side ) && !automatic;
        Action a;
        if ( !_battle->rages( _acting, asked, a ) ) {
            if ( asked ) {
                _waiting = true;
                return;
            }
            if ( const Cast c = _battle->wish( side ); c.spell != NO_SPELL ) {
                conjure( c );
                return;
            }
            a = _battle->choose( _acting );
        }
        const Action walks = { Action::MOVE, a.to, -1 };
        if ( a.what != Action::PASS )
            hintOf( _acting, a.to >= 0 ? walks : a );
        perform( a );
    }

    /* whose turn it is; a computer waits a moment, so one sees who it is */
    void Arena::turn( const uint32_t ms )
    {
        const auto ask = [&]( const int wait ) {
            if ( _battle->computer( _battle->unit( _acting ).side ) || automatic || _battle->unit( _acting ).spell == BERSERK )
                _hold = ms + wait / std::max( pace, 1 ) + 1;
            else
                _waiting = true;
        };
        const auto know = [&] { /* what a new round, or a spell, has changed */
            for ( int i = 0; i < _battle->units(); ++i ) {
                _spell[i] = _battle->unit( i ).spell;
                rest( i );
            }
        };
        if ( _hold ) {
            if ( static_cast<int32_t>( ms - _hold ) < 0 )
                return;
            _hold = 0;
            decide();
            return;
        }
        if ( _waiting ) {
            if ( automatic )
                _hold = ms + 1;
            return;
        }
        if ( _again ) { /* the turn goes on after a spell, if he is still there */
            _again = false;
            know();
            if ( _battle->winner() >= 0 || _battle->unit( _acting ).many <= 0 )
                perform( {} );
            else
                ask( HOLD_MS );
            return;
        }
        _script.n = 0;
        const int who = _battle->next( _script );
        know();
        if ( who == Battle::OVER ) {
            _glow = _acting = -1;
            paneOpen( RESULT );
            return;
        }
        if ( who < 0 ) { /* something happens first */
            _acting = _glow = -1;
            _playing = true;
            _begun = false;
            _beat = 0;
            _since = ms;
            return;
        }
        _acting = _glow = who;
        ask( HOLD_MS );
    }

    void Arena::outlines()
    {
        const int k = static_cast<int>( _ms / GLOW_MS % GLOWS );
        for ( int i = 0; i < _battle->units(); ++i ) {
            Look & l = _look[i];
            const bool still = l.there && l.bank == STAND && l.body == 1;
            l.hue = static_cast<uint8_t>( !still ? 0 : i == _glow ? GLOW + k : l.spell == NO_SPELL ? 0 : ( harms( l.spell ) ? HARM : HELP ) + k );
        }
    }

    void Arena::step( const uint32_t ms )
    {
        if ( !_battle || _over )
            return;
        _ms = ms;
        if ( _pane ) {
            const int tick = static_cast<int>( ms / ( _pane == RESULT && _battle->winner() != _mine ? 187 : _pane == RESULT ? 150 : 100 ) );
            if ( tick != _tick && ( _pane == RESULT || _pane == INFO ) ) {
                _tick = tick;
                touch( _pane == INFO ? Box{ _infoX, _infoY, _infoX + 215, _infoY + 180 } : Box{ END_X + SCENE_X, END_Y + SCENE_Y, END_X + SCENE_X + SCENE_W, END_Y + SCENE_Y + SCENE_H } );
            }
        }
        else
            for ( int guard = 0; guard < 8; ++guard ) { /* what takes no time is over at once */
                if ( !_playing ) {
                    turn( ms );
                    if ( !_playing )
                        break;
                }
                if ( _beat >= _script.n ) {
                    _playing = false;
                    _drain = 0;
                    if ( _bare ) {
                        _bare = false;
                        for ( int i = 0; i < _battle->units(); ++i )
                            rest( i );
                    }
                    continue;
                }
                const Beat & b = _script.beat[_beat];
                if ( !_begun ) {
                    begin( b );
                    _begun = true;
                    _since = ms;
                }
                if ( !play( b, static_cast<int>( ( ms - _since ) * static_cast<uint32_t>( std::max( pace, 1 ) ) ) ) )
                    break;
                ++_beat;
                _begun = false;
            }
        outlines();
        update();
    }

    /* ---- the mouse ---- */
    int Arena::cellAt( const int x, const int y )
    {
        int best = -1, least = 1 << 30;
        for ( int c = 0; c < FIELD; ++c ) {
            const int dx = x - feetX( c ), dy = y - ( feetY( c ) - STEP_Y / 2 ), d = dx * dx + dy * dy;
            if ( d < least ) {
                best = c;
                least = d;
            }
        }
        return best;
    }

    /* what a click there would do. sword: the picture for an attack. From which side: where the mouse is, seen from who is attacked */
    Action Arena::aim( const int x, const int y, int & sword ) const
    {
        const int cell = cellAt( x, y ), at = _battle->unitAt( cell );
        const Unit & u = _battle->unit( _acting );
        const uint64_t reach = _battle->reach( _acting );
        if ( at < 0 ) {
            const int back = u.side ? cell + 1 : cell - 1;
            const int to = reach >> cell & 1 ? cell : u.wide() && back >= 0 && back / COLS == cell / COLS && ( reach >> back & 1 ) ? back : -1;
            return to < 0 ? Action{} : Action{ Action::MOVE, static_cast<int8_t>( to ), -1 };
        }
        if ( _battle->unit( at ).side == u.side )
            return {};
        if ( _battle->shoots( _acting ) )
            return { Action::SHOOT, -1, static_cast<int8_t>( at ) };
        constexpr float PI = 3.14159265f;
        const Unit & t = _battle->unit( at );
        const auto turned = []( float a ) {
            while ( a > PI )
                a -= 2 * PI;
            while ( a < -PI )
                a += 2 * PI;
            return fabsf( a );
        };
        Action best;
        float least = 0, nearest = 0;
        int length = 0;
        for ( int c = 0; c < FIELD; ++c ) {
            const bool stays = c == u.cell;
            if ( !stays && !( reach >> c & 1 ) )
                continue;
            const Action a = { Action::STRIKE, static_cast<int8_t>( stays ? -1 : c ), static_cast<int8_t>( at ) };
            if ( !_battle->can( _acting, a ) )
                continue;
            /* of his cells and those of the other the two that touch, nearest to the mouse */
            float away = 1e9f;
            int mine = c, his = t.cell;
            const int cells[2] = { c, u.wide() ? ( u.side ? c - 1 : c + 1 ) : c }, others[2] = { t.cell, t.front() };
            for ( const int p : cells )
                for ( const int q : others )
                    for ( int d = 0; d < 6; ++d )
                        if ( beside( p, d ) == q ) {
                            const float dx = static_cast<float>( x - feetX( p ) ), dy = static_cast<float>( y - feetY( p ) + STEP_Y / 2 );
                            if ( dx * dx + dy * dy < away ) {
                                away = dx * dx + dy * dy;
                                mine = p;
                                his = q;
                            }
                        }
            const float cx = static_cast<float>( feetX( mine ) - feetX( his ) ), cy = static_cast<float>( feetY( mine ) - feetY( his ) );
            const float mx = static_cast<float>( x - feetX( his ) ), my = static_cast<float>( y - feetY( his ) + STEP_Y / 2 );
            const float angle = mx * mx + my * my < 4 ? 0 : turned( atan2f( my, mx ) - atan2f( cy, cx ) );
            int8_t path[FIELD];
            const int steps = stays ? 0 : _battle->wayOf( _acting, c, path );
            if ( best.what == Action::PASS || angle < least - .05f || ( angle <= least + .05f && ( steps < length || ( steps == length && away < nearest ) ) ) ) {
                best = a;
                least = angle;
                length = steps;
                nearest = away;
                static const uint8_t SWORDS[8] = { 8, 9, 14, 10, 11, 12, 13, 7 }; /* from the east on with the clock */
                sword = SWORDS[static_cast<int>( lroundf( atan2f( -cy, -cx ) / ( PI / 4 ) ) + 8 ) % 8];
            }
        }
        return best;
    }

    bool Arena::target( const int x, const int y, Cast & c ) const
    {
        const int cell = cellAt( x, y ), at = _battle->unitAt( cell ), side = _battle->unit( _acting ).side;
        c = _aim;
        switch ( Battle::aimOf( c.spell ) ) {
        case Battle::ON_CELL:
            c.to = static_cast<int8_t>( cell );
            break;
        case Battle::ON_JUMP:
            if ( c.at < 0 ) {
                c.at = static_cast<int8_t>( at );
                return at >= 0 && _battle->unit( at ).side == side && !_battle->unit( at ).closed();
            }
            c.to = static_cast<int8_t>( _battle->jumpTo( c.at, cell ) );
            break;
        default:
            c.at = static_cast<int8_t>( at );
            if ( at < 0 )
                return false;
        }
        return _battle->canAim( side, c );
    }
    void Arena::aimEnd()
    {
        _aim = {};
    }

    int Arena::pointer( const int x, const int y )
    {
        constexpr int ARROW = -1, NO = 0, GO = 1, SHOT = 3, GENERAL = 4, VIEW = 5;
        if ( !_battle || _pane == INFO || _pane == ASK || _pane == RESULT || _pane == NOTE || _pane == OFFER )
            return ARROW;
        if ( _pane == BOOK ) {
            say( _book.hint( _book.at( x, y ) ) );
            return ARROW;
        }
        if ( _pane == OPTIONS ) {
            static const char * const WHAT[4] = { "Cast Spell", "Retreat", "Surrender", "Cancel" };
            const int i = paneButtonAt( x, y );
            say( i < 0 ? "General's Options" : WHAT[i] );
            return ARROW;
        }
        if ( y >= BAR ) {
            if ( _waiting && ( x < AUTO_BUTTON.x1 || x >= SKIP_BUTTON.x0 ) )
                say( x < AUTO_BUTTON.x1 ? "Auto Combat" : "Skip This Unit" );
            return ARROW;
        }
        if ( !_waiting )
            return ARROW;
        if ( _aim.spell != NO_SPELL ) {
            Cast c;
            const bool there = target( x, y, c ), jumps = _aim.at >= 0;
            const Charm & k = SPELL[_aim.spell];
            if ( jumps )
                say( there ? "Teleport Here" : "Invalid Teleport Destination" );
            else if ( !there )
                say( "Select Spell Target" );
            else if ( c.at >= 0 )
                hint( "Cast %s on %s", k.name, _battle->unit( c.at ).breed().name );
            else
                hint( "Cast %s", k.name );
            return CHARM + k.icon;
        }
        if ( const int side = tentAt( x, y ); side >= 0 ) {
            say( side == general() ? "General's Options" : "View Opposing General" );
            return GENERAL;
        }
        int sword = NO;
        const Action a = aim( x, y, sword );
        if ( a.what != Action::PASS ) {
            hintOf( _acting, a );
            return a.what == Action::MOVE ? GO : a.what == Action::SHOOT ? SHOT : sword;
        }
        const int at = _battle->unitAt( cellAt( x, y ) );
        const Unit & u = _battle->unit( _acting );
        if ( at >= 0 && _battle->unit( at ).side == u.side ) {
            hint( "View %s info.", _battle->unit( at ).breed().name );
            return VIEW;
        }
        say( at >= 0 && u.breed().shots && !u.shots ? "No shots left!" : "" );
        return NO;
    }

    void Arena::click( const int x, const int y, const bool right )
    {
        if ( !_battle || _over )
            return;
        if ( _pane ) {
            const int b = paneButtonAt( x, y );
            if ( _pane == BOOK && _message.isOpen() )
                return;
            if ( _pane == BOOK && right ) {
                Tale t;
                const int spell = _book.spellOf( b );
                const char * const name = spell != Book::NONE ? SPELL[spell].about : Book::nameOf( b );
                if ( !name )
                    return;
                t.say( false, "%s", name );
                t.held = true;
                if ( spell != Book::NONE )
                    t.show( Tale::SPELL, spell );
                if ( _message.open( *_agg, t, 195, 60 ) )
                    touch( _message.box() );
                return;
            }
            if ( b >= 0 && !right ) {
                _pressed = b;
                _message.pressed = b;
                touch( paneButtonBox( b ) );
            }
            else if ( _pane == INFO || ( _pane == OPTIONS && right ) )
                paneClose();
            return;
        }
        if ( automatic ) { /* whatever is pressed takes the command back */
            automatic = false;
            bar();
            return;
        }
        if ( y >= BAR ) {
            if ( !right )
                _barPressed = x < AUTO_BUTTON.x1 ? 0 : x >= SKIP_BUTTON.x0 && _waiting ? 1 : -1;
            bar();
            return;
        }
        if ( !_waiting )
            return;
        if ( _aim.spell != NO_SPELL ) {
            Cast c;
            if ( right )
                aimEnd();
            else if ( target( x, y, c ) ) {
                if ( Battle::aimOf( c.spell ) == Battle::ON_JUMP && _aim.at < 0 ) {
                    _aim.at = c.at;
                    say( "Select teleport destination." );
                }
                else
                    conjure( c );
            }
            return;
        }
        const int at = _battle->unitAt( cellAt( x, y ) ), tents = tentAt( x, y );
        if ( right || ( tents < 0 && at >= 0 && _battle->unit( at ).side == _battle->unit( _acting ).side ) ) {
            _held = right; /* as long as the button is down */
            if ( at >= 0 )
                paneOpen( INFO, at );
            return;
        }
        if ( tents >= 0 ) {
            paneOpen( OPTIONS, tents );
            return;
        }
        int sword = 0;
        const Action a = aim( x, y, sword );
        if ( a.what != Action::PASS )
            perform( a );
    }
    void Arena::asks( const bool down )
    {
        if ( !down && _pane == INFO && _held )
            paneClose();
        if ( down || _pane != BOOK || !_message.isOpen() )
            return;
        touch( _message.box() );
        _message.close();
    }
    void Arena::castAsk()
    {
        const int side = _battle->unit( _acting ).side;
        const Hero * const h = _battle->army( side ).hero;
        _note = !h ? "You have no hero to cast a spell." : _battle->castDone( side ) ? "You have already cast a spell this round." : !h->casts( true ) ? "No spells to cast." : "";
        paneOpen( *_note ? NOTE : BOOK, side );
    }
    void Arena::hold( const int x, const int y )
    {
        if ( _pressed >= 0 && _pane ) {
            const int now = paneButtonAt( x, y ) == _pressed ? _pressed : -1;
            if ( now != _message.pressed ) {
                _message.pressed = now;
                touch( paneButtonBox( _pressed ) );
            }
        }
    }
    void Arena::let( const int x, const int y )
    {
        if ( _barPressed >= 0 ) {
            const int b = _barPressed;
            _barPressed = -1;
            if ( inside( b ? SKIP_BUTTON : AUTO_BUTTON, x, y ) ) {
                aimEnd();
                if ( !b )
                    automatic = true;
                else if ( _waiting )
                    perform( {} );
            }
            bar();
        }
        if ( _pressed >= 0 ) {
            const int b = _pressed;
            const bool there = _pane && paneButtonAt( x, y ) == b;
            _pressed = _message.pressed = -1;
            if ( _pane )
                touch( paneButtonBox( b ) );
            if ( there )
                paneAct( b );
        }
    }
    void Arena::key( const uint8_t k )
    {
        constexpr uint8_t ENTER = 13, ESC = 27;
        if ( !_battle || _over )
            return;
        if ( _pane == ASK || _pane == OFFER ) {
            if ( k == 'Y' || k == ENTER )
                paneAct( 0 );
            else if ( k == 'N' || k == ESC )
                paneAct( 1 );
        }
        else if ( _pane == BOOK ) {
            if ( k == ESC || k == ENTER )
                paneAct( Book::EXIT );
            else if ( k == Papers::EARLIER || k == Papers::LATER )
                paneAct( k == Papers::EARLIER ? Book::BEFORE : Book::NEXT );
        }
        else if ( _pane == OPTIONS ) {
            if ( k == ESC )
                paneAct( 3 );
            else if ( k == 'C' )
                paneAct( 0 );
            else if ( k == 'R' )
                paneAct( 1 );
            else if ( k == 'S' )
                paneAct( 2 );
        }
        else if ( _pane ) {
            if ( k == ENTER || k == ESC || k == ' ' )
                paneAct( 0 );
        }
        else if ( automatic || k == 'A' ) {
            automatic = !automatic;
            aimEnd();
            bar();
        }
        else if ( !_waiting )
            return;
        else if ( k == ' ' || k == 'S' )
            perform( {} );
        else if ( _aim.spell != NO_SPELL ) {
            if ( k == ESC )
                aimEnd();
        }
        else if ( k == 'C' )
            castAsk();
        else if ( k == 'H' && _battle->army( general() ).hero )
            paneOpen( OPTIONS, general() );
        else if ( k == 'T' ) {
            _held = false;
            paneOpen( INFO, _acting );
        }
    }

    /* ---- windows ---- */
    void Arena::paneOpen( const int pane, const int who )
    {
        paneClose();
        char name[16];
        bool ok = false;
        if ( pane == INFO ) {
            ok = Troop::load( *_agg, _battle->unit( who ).kind, _pane1, _pane2 );
            const int cell = _battle->unit( who ).cell; /* beside him: where the original puts it */
            _infoX = std::min( feetX( cell ) - 80, 151 );
            _infoY = std::clamp( feetY( cell ) - 164, 0, BAR - Troop::H );
            _paneBox = { _infoX, _infoY, _infoX + Troop::W, _infoY + Troop::H };
        }
        else if ( pane == OPTIONS ) {
            snprintf( name, sizeof name, "port%04d.icn", _battle->army( who ).hero->id );
            ok = _pane1.load( *_agg, "viewgen.icn" ) && _pane2.load( *_agg, name );
            _paneBox = { GEN_X, GEN_Y, GEN_X + GEN_W + GEN_SHADE, GEN_Y + GEN_H + GEN_SHADE };
        }
        else if ( pane == BOOK ) {
            ok = _book.open( *_agg, *_battle->army( who ).hero, Book::ONLY_FIGHTS );
            _paneBox = _book.box();
        }
        else if ( pane == ASK || pane == NOTE ) {
            Tale t;
            t.say( pane == ASK, "%s", pane == ASK ? "Are you sure you want to retreat?" : _note );
            ok = _message.open( *_agg, t, 195, 60 );
            _paneBox = _message.box();
        }
        else if ( pane == OFFER ) {
            snprintf( name, sizeof name, "port%04d.icn", _battle->army( 1 - who ).hero->id );
            _picture = pictureLoad( *_agg, "surrendr.bmp", OFF_W, OFF_H );
            ok = _picture && _pane1.load( *_agg, "surrendr.icn" ) && _pane2.load( *_agg, name );
            _paneBox = { OFF_X, OFF_Y, OFF_X + OFF_W, OFF_Y + OFF_H };
        }
        else if ( pane == RESULT ) {
            const bool won = _battle->winner() == _mine;
            _picture = pictureLoad( *_agg, "winlose.bmp", 324, 459 );
            _panorama = won ? nullptr : pictureLoad( *_agg, "losecmbt.bmp", STRIP, SCENE_H );
            ok = _picture && ( won || _panorama ) && _pane1.load( *_agg, won ? "wincmbt.icn" : "losecmbt.icn" ) && ( won || _pane2.load( *_agg, "losewalk.icn" ) ) && _pane3.load( *_agg, "mons32.icn" );
            _paneBox = { END_X, END_Y, END_X + END_W, END_Y + END_H };
        }
        if ( !ok ) { /* no window, but it goes on */
            _paneBox = {};
            paneClose();
            if ( pane == RESULT )
                _over = true;
            else if ( pane == ASK )
                perform( { Action::FLEE, -1, -1 } );
            return;
        }
        _pane = pane;
        _paneWho = who;
        _tick = 0;
        touch( _paneBox );
    }
    void Arena::paneClose()
    {
        if ( _pane )
            touch( _paneBox );
        if ( _message.isOpen() )
            touch( _message.box() );
        _pane = NO_PANE;
        _pressed = -1;
        _message.close();
        _book.close();
        for ( Icn * const i : { &_pane1, &_pane2, &_pane3 } )
            i->drop();
        bigFree( _picture );
        bigFree( _panorama );
        _picture = _panorama = nullptr;
    }

    Box Arena::paneButtonBox( const int i ) const
    {
        const Box b = _pane == OPTIONS ? Box{ GEN_X + 15 + 59 * i, GEN_Y + 148, 43, 48 } : Box{ END_X + OKAY_X, END_Y + OKAY_Y, 80, 25 };
        if ( _pane == OFFER )
            return { OFF_X + 75 + 204 * i, OFF_Y + 152, OFF_X + 75 + 204 * i + 116, OFF_Y + 152 + 27 };
        return _pane == ASK || _pane == NOTE ? _message.buttonBox( i ) : _pane == BOOK ? _book.boxOf( i ) : _pane == INFO ? ( _held ? Box{} : Troop().buttonBox( _infoX, _infoY, i ) ) : Box{ b.x0, b.y0, b.x0 + b.x1, b.y0 + b.y1 };
    }
    int Arena::paneButtonAt( const int x, const int y ) const
    {
        if ( _pane == ASK || _pane == NOTE )
            return _message.buttonAt( x, y );
        if ( _pane == BOOK )
            return _message.isOpen() ? -1 : _book.at( x, y );
        for ( int i = 0; i < ( _pane == OPTIONS ? 4 : _pane == OFFER ? 2 : 1 ); ++i )
            if ( inside( paneButtonBox( i ), x, y ) )
                return i;
        return -1;
    }
    int Arena::general() const /* two persons at one board: whose turn it is */
    {
        return _acting < 0 || _battle->computer( 0 ) || _battle->computer( 1 ) ? _mine : _battle->unit( _acting ).side;
    }
    bool Arena::may( const int button ) const
    {
        const int side = general();
        return button == 3 || ( _paneWho == side && ( !button || ( button == 1 ? !( side && _battle->army( 1 ).keep.town ) : _battle->army( 1 - side ).hero != nullptr ) ) );
    }
    void Arena::paneAct( const int button )
    {
        const int pane = _pane, who = _paneWho;
        if ( pane == OPTIONS && !may( button ) )
            return;
        if ( pane == BOOK && button != Book::EXIT ) {
            const int spell = _book.spellOf( button );
            _book.turn( button );
            touch( _paneBox );
            if ( spell == Book::NONE )
                return;
            paneClose();
            if ( Battle::aimOf( spell ) == Battle::NO_AIM )
                conjure( { static_cast<uint8_t>( spell ), -1, -1 } );
            else {
                _aim.spell = static_cast<uint8_t>( spell );
                say( "Select Spell Target" );
            }
            return;
        }
        paneClose();
        if ( pane == RESULT )
            _over = true;
        else if ( pane == OPTIONS && button == 0 )
            castAsk();
        else if ( pane == OPTIONS && button == 1 )
            paneOpen( ASK );
        else if ( pane == ASK && button == 0 )
            perform( { Action::FLEE, -1, -1 } );
        else if ( pane == OPTIONS && button == 2 )
            paneOpen( OFFER, who );
        else if ( pane == OFFER && button == 0 ) {
            if ( _battle->can( _acting, { Action::YIELD, -1, -1 } ) )
                perform( { Action::YIELD, -1, -1 } );
            else {
                _note = "You don't have enough gold!";
                paneOpen( NOTE );
            }
        }
    }

    void Arena::paneDraw( const Canvas & c ) const
    {
        char s[64];
        if ( _pane == BOOK ) {
            _book.draw( c, _dark, _little );
        }
        if ( _pane == ASK || _pane == NOTE || _pane == BOOK ) {
            if ( _message.isOpen() )
                _message.draw( c );
        }
        else if ( _pane == INFO ) {
            Troop t;
            t.kind = _battle->unit( _paneWho ).kind;
            t.many = _many[_paneWho];
            t.attack = _battle->attackOf( _paneWho );
            t.defense = _battle->defenseOf( _paneWho );
            t.shots = _battle->unit( _paneWho ).shots;
            t.morale = _battle->moraleOf( _paneWho );
            t.luck = _battle->luckOf( _paneWho );
            t.fight = t.own = true;
            t.left = _battle->unit( _paneWho ).side;
            t.held = _held;
            t.draw( c, _pane1, _pane2, _font, _infoX, _infoY, _tick, _message.pressed );
        }
        else if ( _pane == OPTIONS ) {
            const Hero & h = *_battle->army( _paneWho ).hero;
            constexpr int MIDDLE = GEN_X + 189;
            darken( c, Box{ GEN_X + GEN_SHADE, GEN_Y + GEN_SHADE, GEN_X + GEN_SHADE + GEN_W, GEN_Y + GEN_SHADE + GEN_H }, _dark );
            at( c, _pane1.frame( 0 ), GEN_X, GEN_Y );
            at( c, _pane1.frame( 1 + h.owner % PLAYERS ), GEN_X + 133, GEN_Y + 36 );
            at( c, _pane2.frame( 0 ), GEN_X + 12, GEN_Y + 42 );
            snprintf( s, sizeof s, "%s the %s", HERO_NAMES[h.id], SIDE_NAMES[h.side] );
            _font.middle( c, GEN_X + 125, GEN_Y + 20, s );
            int y = GEN_Y + 54;
            const auto row = [&]( const char * const fmt, const auto... what ) {
                snprintf( s, sizeof s, fmt, what... );
                _little.middle( c, MIDDLE, y, s );
                y += 12;
            };
            int morale = 0;
            for ( int i = 0; i < _battle->units(); ++i ) /* the dead ones of an army do not count */
                if ( _battle->unit( i ).side == _paneWho && !( _battle->unit( i ).breed().can & DEAD ) )
                    morale = _battle->moraleOf( i );
            row( "Attack: %d", h.skillOf( 0 ) );
            row( "Defense: %d", h.skillOf( 1 ) );
            row( "Spell Power: %d", h.skillOf( 2 ) );
            row( "Knowledge: %d", h.skillOf( 3 ) );
            row( "Morale: %s", MORALE[morale + 3] );
            row( "Luck: %s", LUCK[h.luck() + 3] );
            for ( int i = 0; i < 4; ++i ) {
                const Box b = paneButtonBox( i );
                at( c, _pane1.frame( 7 + 2 * i + ( _message.pressed == i ) ), b.x0, b.y0 );
                if ( !may( i ) )
                    darken( c, b, _dark );
            }
        }
        else if ( _pane == OFFER ) {
            const Box on = _paneBox.cut( c.box );
            for ( int y = on.y0; y < on.y1 && on.x0 < on.x1; ++y )
                memcpy( c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, _picture + 6 + ( y - OFF_Y ) * OFF_W + on.x0 - OFF_X, on.x1 - on.x0 );
            at( c, _pane1.frame( 4 ), OFF_X + 39, OFF_Y + 32 );
            at( c, _pane2.frame( 0 ), OFF_X + 44, OFF_Y + 38 );
            char offer[160];
            snprintf( offer, sizeof offer, "%s states:\n\n\"I will accept your surrender and grant you and your troops safe passage for the price of %d gold.",
                      HERO_NAMES[_battle->army( 1 - _paneWho ).hero->id], static_cast<int>( _battle->ransom( _paneWho ) ) );
            _font.block( &c, OFF_X + 182 + 118, OFF_Y + 38 + 14, 236, 16, offer );
            for ( int i = 0; i < 2; ++i )
                at( c, _pane1.frame( 2 * i + ( _message.pressed == i ) ), paneButtonBox( i ).x0, paneButtonBox( i ).y0 );
        }
        else if ( _pane == RESULT )
            result( c );
    }

    void Arena::result( const Canvas & c ) const
    {
        const Box on = _paneBox.cut( c.box );
        for ( int y = on.y0; y < on.y1; ++y )
            memcpy( c.px + ( y - c.box.y0 ) * c.stride + on.x0 - c.box.x0, _picture + 6 + ( y - END_Y ) * 324 + on.x0 - END_X, std::max( on.x1 - on.x0, 0 ) );
        const Box window = { END_X + SCENE_X, END_Y + SCENE_Y, END_X + SCENE_X + SCENE_W, END_Y + SCENE_Y + SCENE_H }, seen = window.cut( c.box );
        const bool won = _battle->winner() == _mine;
        const Hero * const h = _battle->army( _mine ).hero;
        const char * const name = h ? HERO_NAMES[h->id] : "";
        char s[200];
        if ( won ) {
            at( c, _pane1.frame( 0 ), window.x0, window.y0 );
            const Frame f = _pane1.frame( 1 + _tick % 6 );
            h1::draw( c, f, window.x0, window.y0 );
            const int32_t gain = _battle->experienceFor( _mine );
            const int levels = h ? levelOf( h->experience + gain ) - levelOf( h->experience ) : 0;
            int n = snprintf( s, sizeof s, "%s", _battle->sold() ? "The enemy has surrendered!" : _battle->fled() ? "The enemy has fled!" : "A glorious victory!" );
            if ( h )
                n += snprintf( s + n, sizeof s - n, "\n\nFor valor in combat, %s receives %d experience", name, static_cast<int>( gain ) );
            if ( levels > 0 )
                snprintf( s + n, sizeof s - n, ", and gains %d level(s).", levels );
        }
        else {
            const int pan = _tick * 2 % 418;
            for ( int y = seen.y0; y < seen.y1 && seen.x0 < seen.x1; ++y )
                memcpy( c.px + ( y - c.box.y0 ) * c.stride + seen.x0 - c.box.x0, _panorama + 6 + ( y - window.y0 ) * STRIP + pan + seen.x0 - window.x0, seen.x1 - seen.x0 );
            drawPlain( c, _pane2.frame( _tick % 8 ), 270, 140, 0 );
            if ( !h )
                snprintf( s, sizeof s, "Your forces suffer a bitter defeat." );
            else if ( _battle->sold() )
                snprintf( s, sizeof s, "%s surrenders to the enemy, and departs in shame.", name );
            else if ( _battle->fled() )
                snprintf( s, sizeof s, "The cowardly %s flees from battle.", name );
            else
                snprintf( s, sizeof s, "Your forces suffer a bitter defeat, and %s abandons your cause.", name );
        }
        constexpr int MIDDLE = END_X + END_W / 2;
        _font.block( &c, MIDDLE, END_Y + 173 + 14, 264, 16, s );
        _little.middle( c, MIDDLE - 1, END_Y + 256 + 12, "Battlefield Casualties" );
        for ( int side = 0; side < 2; ++side ) {
            const int y = END_Y + ( side ? 345 : 280 );
            _little.middle( c, MIDDLE - 1, y + 9, side ? "Defender" : "Attacker" );
            int kind[STACKS], many[STACKS], n = 0;
            for ( int i = 0; i < _battle->units(); ++i ) {
                const Unit & u = _battle->unit( i );
                if ( u.side != side || u.many >= u.first )
                    continue;
                int k = 0;
                while ( k < n && kind[k] != u.kind )
                    ++k;
                if ( k == n ) {
                    kind[n] = u.kind;
                    many[n++] = 0;
                }
                many[k] += u.first - u.many;
            }
            if ( !n )
                _little.middle( c, MIDDLE, y + 30, "None" );
            for ( int k = 0, x = END_X + ( END_W - 40 * n ) / 2 + 3; k < n; ++k, x += 40 ) {
                h1::draw( c, _pane3.frame( kind[k] ), x, y + 15 );
                snprintf( s, sizeof s, "%d", many[k] );
                _little.middle( c, x + 16, y + 55, s );
            }
        }
        at( c, _pane1.frame( ( won ? 7 : 0 ) + ( _message.pressed == 0 ) ), END_X + OKAY_X, END_Y + OKAY_Y );
    }
}
