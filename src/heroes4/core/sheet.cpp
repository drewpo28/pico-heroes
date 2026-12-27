/*
 * pico-heroes - see sheet.h: the game's windows for the target of a healing spell and for what a player knows of an army, 4/5 as large as all
 * the others.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "sheet.h"
#include "skills.h"
#include "table.h"
#include "window.h"

#include <cstdio>

namespace h4
{
    using namespace skill;
    namespace
    {
        const char *const TARGET = "layers.dialog.healing_target", *const KNOWN = "layers.dialog.army_right_click", *const GENERIC = "layers.dialog.generic", *const RINGS = "layers.icons.creature_rings",
                          *const SEATS_ = "layers.control.creature_select", *const FACES = "layers.icons.creatures.52", *const MOODS = "layers.icons.morale.34", *const GIFTS = "layers.icons.skills.creature.52",
                          *const OK = "layers.button.ok", *const CANCEL = "layers.button.cancel";
        const char * const SCHOOL[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" }; /* of the heroes' faces */
        const char * const SIDE[TOWNS] = { "Life", "Order", "Death", "Chaos", "Nature", "Might" };
        const char * const FAMILY[FAMILIES] = { "tactics", "combat", "scouting", "nobility", "life", "order", "death", "chaos", "nature" };
        const char * const WELL[] = { "Advanced", "Expert", "Master", "Grandmaster" };
        /* the window has a box for each of these numbers */
        enum { DAMAGE_, STRIKES, STANDS_, HEALTH, MORALE, SPEED_, MOVES, SHOTS_HIT, SHOTS_STAND, SHOTS, POINTS, LUCK, LEARNT };
        const char * const NUMBER[] = { "Damage_Text", "Melee_Attack_Text", "Melee_Defense_Text", "Hit_Points_Text", "Morale_Text", "Speed_Text", "Movement_Text", "Ranged_Attack_Text", "Ranged_Defense_Text", "Shots_Text", "Spell_Points_Text", "Luck_Text", "Experience_Text" };
        /* what a creature can do, and how its picture is called */
        constexpr struct
        {
            Can can;
            const char * layer;
        } GIFT[] = { { SHOOTS, "Ranged" },         { FAR_SHOT, "Long_Range" },      { SHORT_SHOT, "Short_Range" },      { ENDLESS, "Unlimited_Shots" }, { TWO_SHOTS, "Shoots_Twice" },   { SHOT_FIRST, "Ranged_First_Strike" }, { AREA, "Area_Effect" },
                     { GREAT_AREA, "large_area_effect" }, { HAND_TO_HAND, "Normal_Melee" }, { FLIES, "Flying" },         { JUMPS, "Teleport" },          { RETURNS, "Strike_And_Return" }, { CHARGES, "Charging" },          { STRIKES_FIRST, "First_Strike" },
                     { NEVER_SECOND, "First_Strike_Immunity" }, { TWO_BLOWS, "Strikes_Twice" }, { NO_ANSWER, "No_Retaliation" }, { ALWAYS_ANSWERS, "Unlimited_Retaliation" }, { LONG_WEAPON, "Long_Weapon" }, { THREE_HEADS, "3_Headed_Attack" }, { ALL_AROUND, "Hydra_Strike" },
                     { BREATH, "Breath_Attack" },  { WIDE_BREATH, "arc_breath_attack" }, { GHOSTLY, "Insubstantial" }, { BONES, "Skeletal" },         { UNDEAD, "Undead" },            { MACHINE, "Mechanical" },         { ELEMENTAL, "Elemental" },
                     { STONE_SKIN, "Stone_skin" }, { BLOCKS, "Block" },             { MENDS, "Regeneration" },       { DRINKS, "Vampire" },          { AT_SEA, "Sea_Bonus" },         { AGES, "Aging" },                 { CURSES, "Curse" },
                     { WEAKENS, "Weakness" },      { POISONS, "Poison" },           { FREEZES, "Freezing_Attack" },  { STUNS, "Stunning" },          { BLINDS, "Blinding" },          { STONES, "Stone_Gaze" },          { BINDS, "Binding" },
                     { FRIGHTENS, "Terror" },      { DEVOURS, "Devouring" },        { LIGHTNING, "Lightning" },      { FIRE_SHIELD, "Fire_Shield" }, { SLAYS_GIANTS, "Giantslayer" }, { HYPNOTIZES, "Hypnotize" },       { RAGES, "Berserk" },
                     { FIRE, "Fire_Attack" },      { COLD, "Cold_Attack" },         { NO_FIRE, "Fire_Resistance" },  { NO_COLD, "Cold_Resistance" }, { LIFE_WARD, "Life_Protection" }, { DEATH_WARD, "Death_Protection" }, { CHAOS_WARD, "Chaos_Protection" },
                     { NO_MAGIC, "Magic_Immunity" }, { HALF_MAGIC, "Magic_Resistance" }, { MOST_MAGIC, "Magic_Resistance" }, { REBORN, "Rebirth" } };
        constexpr int BY = 58; /* from ring to ring */
        constexpr uint16_t PALE = 0xCE59;
        int to( const int v )
        {
            return v * 4 / 5;
        }
        const char * sizeOf( const int many )
        {
            static const struct
            {
                int below;
                const char * key;
            } ARE[] = { { 5, "few" }, { 10, "several" }, { 20, "band" }, { 50, "dozens" }, { 100, "scores" }, { 250, "company" }, { 500, "hundreds" }, { 1000, "host" }, { 2500, "legion" } };
            for ( const auto & a : ARE )
                if ( many < a.below )
                    return a.key;
            return "thousands";
        }
        Box lies( const Part * const p, const Box & at )
        {
            return p && p->data ? Box{ 0, 0, p->ref.x1 - p->ref.x0, p->ref.y1 - p->ref.y0 }.moved( at.x0, at.y0 ) : Box{};
        }
    }

    bool Sheet::prepare( Pack & p )
    {
        const char * const names[] = { TARGET, KNOWN, GENERIC, RINGS, SEATS_, FACES, MOODS, GIFTS, OK, CANCEL };
        bool ok = groups( p, names, sizeof names / sizeof *names );
        for ( const char * const f : FAMILY ) {
            char name[48];
            snprintf( name, sizeof name, "layers.icons.skills.%s.52", f );
            const char * const one = name;
            ok = groups( p, &one, 1 ) && ok;
        }
        for ( const char * const a : AURA ) /* unpacked now: there may be no memory for it with a map */
            bigFree( p.moving( a ) );
        return ok;
    }

    /* ---- its parts ---- */
    const Part * Sheet::part( const char * const group, const uint32_t name )
    {
        const uint32_t id = hashed( group ) * 31 + name;
        int i = 0;
        while ( i < PARTS && _r->id[i] && _r->id[i] != id )
            ++i;
        if ( i == PARTS ) {
            lastError = "too many pictures in a window";
            _ok = false;
            return nullptr;
        }
        if ( _r->id[i] )
            return &_r->part[i];
        Head * const h = _pack->group( group, 4, 5 );
        _ok = h && partRead( *_pack, _r->part[i], h, name ) && _ok;
        bigFree( h );
        _r->id[i] = id;
        h3::alive();
        return &_r->part[i];
    }
    const Part * Sheet::part( const char * const group, const char * const layer )
    {
        return part( group, hashed( layer ) );
    }
    const Part * Sheet::faceOf( const int hero )
    {
        char name[48];
        const uint32_t face = _world->hero( hero ).face;
        for ( int i = 0; i < TOWNS && _ok; ++i ) { /* a map may give it the face of another school */
            snprintf( name, sizeof name, "layers.icons.hero.%s.52", SCHOOL[( _world->schoolOf( hero ) + i ) % TOWNS] );
            Head * const h = _pack->group( name, 4, 5 );
            bool has = false;
            for ( int k = 0; h && k < h->refs; ++k )
                has = has || h->ref()[k].name == face;
            bigFree( h );
            if ( has )
                return part( name, face );
        }
        return nullptr;
    }

    /* ---- it opens ---- */
    bool Sheet::begin( Pack & p, World & w, uint8_t * const screen, uint16_t * const canvas )
    {
        close();
        _pack = &p;
        _world = &w;
        _screen = screen;
        _canvas = canvas;
        _seats = _on = 0;
        _spell = _army = -1;
        _ok = true;
        _r = static_cast<Room *>( bigAlloc( sizeof( Room ) ) );
        if ( !_r ) {
            lastError = "no memory for a window";
            return false;
        }
        memset( static_cast<void *>( _r ), 0, sizeof *_r );
        _ok = _font.open( p.store(), "font.prose_antique.18" ) && _small.open( p.store(), "font.prose_antique.14" ) && _tiny.open( p.store(), "font.prose_antique.12" );
        _r->okay = part( OK, "released" );
        return true;
    }
    bool Sheet::finish()
    {
        if ( _ok )
            compose();
        if ( _ok )
            return true;
        const char * const why = lastError;
        close();
        lastError = why;
        return false;
    }

    bool Sheet::open( Pack & p, World & w, const int spell, uint8_t * const screen, uint16_t * const canvas )
    {
        if ( !begin( p, w, screen, canvas ) )
            return false;
        _spell = spell;
        _seats = w.needy( _r->who );
        _ok = _ok && _seats && frameRead( p, _r->frame, GENERIC );
        _r->no = part( CANCEL, "released" );
        Head * h = p.group( TARGET, 4, 5 );
        const auto find = [&]( const char * const layer ) {
            Part a = {};
            _ok = h && partRead( p, a, h, hashed( layer ) ) && _ok;
            bigFree( a.data );
            return a.ref.box();
        };
        const Box title = find( "title" ), portrait = find( "portrait" ), name = find( "name" ), health = find( "health" ), okay = find( "ok_button" ), cancel = find( "cancel_button" );
        const int down = find( "next_line" ).y0 - portrait.y0, right = find( "next_column" ).x0 - portrait.x0;
        bigFree( h );
        h = p.group( SEATS_, 4, 5 );
        const Box model = find( "hero_1_of_1" ), face = find( "hero_icon" );
        bigFree( h );
        const Part *const ring = part( SEATS_, "Ring_Released" ), *const lit = part( SEATS_, "Ring_Pressed" );
        if ( !_ok )
            return finish();
        /* as large as what is in it */
        const Frame & f = _r->frame;
        const int lines = ( _seats - 1 ) / 2, left = f.inside.x0 - f.all.x0, top = f.inside.y0 - f.all.y0;
        const int wide = std::max<int>( title.x1, ( _seats > 1 ? right : 0 ) + name.x1 ), high = okay.y1 + lines * down;
        _r->all = { 0, 0, left + wide + f.all.x1 - f.inside.x1, top + high + f.all.y1 - f.inside.y1 };
        _r->all = _r->all.moved( ( SHOW_W - _r->all.x1 ) / 2, ( SHOW_H - _r->all.y1 ) / 2 );
        const int x0 = _r->all.x0 + left, y0 = _r->all.y0 + top;
        _r->title = title.moved( x0, y0 );
        for ( int i = 0; i < _seats; ++i ) {
            const int x = x0 + i % 2 * right, y = y0 + i / 2 * down, hero = _r->who[i];
            Room::Place & s = _r->place[i];
            s.x = static_cast<int16_t>( x + portrait.x0 - model.x0 );
            s.y = static_cast<int16_t>( y + portrait.y0 - model.y0 );
            s.ring = ring;
            s.lit = lit;
            s.face = faceOf( hero );
            _r->seat[i] = portrait.moved( x, y );
            _r->name[i] = name.moved( x, y );
            _r->state[i] = health.moved( x, y );
            _r->count[i] = face.moved( s.x, s.y ); /* where the face goes */
            snprintf( _r->label[i], sizeof _r->label[i], "%s", w.hero( hero ).name[0] ? w.hero( hero ).name : "a hero" );
            w.phrase( "current_health.misc", _r->state_[i], sizeof _r->state_[i] );
            char n[8];
            snprintf( n, sizeof n, "%d", w.healthOf( hero ) - w.deeds( hero ).hurt );
            replaced( _r->state_[i], sizeof _r->state_[i], "%current_hits", n );
            snprintf( n, sizeof n, "%d", w.healthOf( hero ) );
            replaced( _r->state_[i], sizeof _r->state_[i], "%total_hits", n );
        }
        _r->ok = lies( _r->okay, okay.moved( x0, y0 + lines * down ) );
        _r->cancel = lies( _r->no, cancel.moved( x0, y0 + lines * down ) );
        return finish();
    }

    bool Sheet::look( Pack & p, World & w, const int army, uint8_t * const screen, uint16_t * const canvas )
    {
        if ( !begin( p, w, screen, canvas ) )
            return false;
        _army = army;
        _knows = w.insight( army );
        const Army & a = w.army( army );
        _r->back = part( KNOWN, "Background" );
        for ( const char * const name : { "Damage", "Melee_Attack", "Melee_Defense", "Hit_Points", "Speed", "Movement", "Ranged_Attack", "Ranged_Defense", "Shots", "Spell_Points", "Experience", "Skills_Frame" } )
            part( KNOWN, name );
        if ( !_ok )
            return finish();
        _r->all = _r->back->ref.box();
        const int x0 = ( SHOW_W - _r->all.x1 ) / 2, y0 = ( SHOW_H - _r->all.y1 ) / 2;
        _r->all = _r->all.moved( x0, y0 );
        Head * const h = p.group( KNOWN, 4, 5 );
        const auto find = [&]( const char * const layer ) {
            Part b = {};
            _ok = h && partRead( p, b, h, hashed( layer ) ) && _ok;
            bigFree( b.data );
            return b.ref.box().moved( x0, y0 );
        };
        _r->title = find( "Title" );
        _r->level = find( "Level" );
        _r->side = find( "Alignment" );
        _r->outlook = find( "Stealth" );
        _r->ok = lies( _r->okay, find( "Close_Button" ) );
        for ( int i = 0; i < NUMBERS; ++i )
            _r->number[i] = find( NUMBER[i] );
        _r->icon[0] = find( "Morale" );
        _r->icon[1] = find( "Luck" );
        for ( int i = 0; i < SKILLS_; ++i ) {
            char name[12];
            snprintf( name, sizeof name, "Skill_%d", i + 1 );
            _r->skill[i] = find( name );
        }
        const Box from = find( "creature_circles" );
        bigFree( h );
        static const char * const NAME[] = { "Left", "Middle", "Right" };
        for ( int i = 0; i < STACKS; ++i ) {
            Room::Place & s = _r->place[i];
            s.x = static_cast<int16_t>( from.x0 + to( i * BY ) );
            s.y = static_cast<int16_t>( from.y0 );
            const char * const name = NAME[!i ? 0 : i < STACKS - 1 ? 1 : 2];
            char lit[24];
            snprintf( lit, sizeof lit, "%s_Highlight", name );
            s.ring = part( RINGS, name );
            s.lit = part( RINGS, lit );
            const Stack & k = a.stack[i];
            _r->who[i] = k.what;
            _r->seat[i] = Box{ to( 15 ), to( 15 ), to( 67 ), to( 67 ) }.moved( s.x, s.y );
            _r->count[i] = Box{ to( 11 ), to( 80 ), to( 68 ), to( 105 ) }.moved( s.x, s.y );
            if ( k.what == NONE )
                continue;
            s.face = k.what & HERO ? faceOf( k.what & ~HERO ) : part( FACES, w.creature( k.what ).word );
            if ( k.what & HERO )
                continue;
            if ( _knows > 1 )
                snprintf( _r->many[i], sizeof _r->many[i], "%d", k.many );
            else {
                char key[24];
                snprintf( key, sizeof key, "%s.creatures", sizeOf( k.many ) );
                w.phrase( key, _r->many[i], sizeof _r->many[i] );
            }
        }
        _seats = STACKS;
        w.phrase( a.owner >= PLAYERS ? "right_click_title.neutral_army" : a.owner == w.eye ? "right_click_title.your_army" : "right_click_title.other_army", _r->head, sizeof _r->head );
        static const char * const COLOURS[PLAYERS] = { "Red", "Blue", "Green", "Orange", "Purple", "Teal" };
        for ( const char * const word : { "%Color", "%color" } )
            replaced( _r->head, sizeof _r->head, word, a.owner < PLAYERS ? COLOURS[a.owner] : "" );
        if ( const int is = _knows > 2 ? w.outlook( army ) : -1; is >= 0 ) {
            static const char * const KEY[] = { "severe_loss.outcome", "loss.outcome", "even.outcome", "win.outcom" /* so it is in the table */, "easy_win.outcome" };
            w.phrase( KEY[is], _r->outlook_, sizeof _r->outlook_ );
            char name[40];
            w.nameOf( w.army( w.chosen ), name, sizeof name );
            for ( const char * const word : { "%hero_name", "%Hero_name" } )
                replaced( _r->outlook_, sizeof _r->outlook_, word, name );
        }
        if ( Battle * const b = static_cast<Battle *>( bigAlloc( sizeof( Battle ) ) ) ) {
            new ( b ) Battle;
            Battle::Side s = {};
            memcpy( s.stack, a.stack, sizeof s.stack );
            s.luck = w.march( army ).luck;
            s.morale = w.march( army ).morale;
            _ok = b->review( w, s, a.boat != 255, _r->sum ) && _ok;
            b->~Battle();
            bigFree( b );
        }
        _on = -1;
        for ( int i = STACKS; i--; )
            _on = _r->who[i] != NONE ? i : _on;
        _ok = _ok && _on >= 0;
        return finish();
    }

    void Sheet::close()
    {
        if ( !_r )
            return;
        frameDrop( _r->frame );
        for ( Part & a : _r->part )
            bigFree( a.data );
        bigFree( _r );
        _r = nullptr;
        _font.close();
        _small.close();
        _tiny.close();
    }

    /* ---- who is chosen ---- */
    void Sheet::compose()
    {
        if ( _spell >= 0 ) {
            _world->phrase( "cast_spell.misc", _r->head, sizeof _r->head );
            replaced( _r->head, sizeof _r->head, "%spell_name", _world->spell( _spell ).name );
            replaced( _r->head, sizeof _r->head, "%hero_name", _r->label[_on] );
            return;
        }
        const World & w = *_world;
        const uint16_t what = _r->who[_on];
        const bool hero = what & HERO;
        const int who = what & ~HERO;
        if ( hero ) {
            const Hero & h = w.hero( who );
            char key[24], word[32], level[8];
            snprintf( key, sizeof key, "%s", CLASS[std::min<int>( h.trade, CLASSES - 1 )] );
            if ( !w.phrase( key, word, sizeof word ) )
                snprintf( word, sizeof word, "%s", key );
            w.phrase( "class_level.dialog", _r->level_, sizeof _r->level_ );
            snprintf( level, sizeof level, "%d", w.deeds( who ).level );
            replaced( _r->level_, sizeof _r->level_, "%level", level );
            const size_t n = strlen( _r->level_ );
            snprintf( _r->level_ + n, sizeof _r->level_ - n, " %s", word );
        }
        else
            snprintf( _r->level_, sizeof _r->level_, "%s", _knows > 1 && w.army( _army ).stack[_on].many == 1 ? w.creature( who ).one : w.creature( who ).name );
        for ( char * c = _r->level_; *c; ++c ) /* each word begins with a large letter */
            if ( *c >= 'a' && *c <= 'z' && ( c == _r->level_ || c[-1] == ' ' ) )
                *c = static_cast<char>( *c - 32 );
        const int side = hero ? w.schoolOf( who ) : w.creature( who ).alignment;
        snprintf( _r->side_, sizeof _r->side_, "%s", side < TOWNS ? SIDE[side] : "" );
        for ( auto & s : _r->skills )
            s[0] = s[1] = nullptr;
        for ( auto & s : _r->number_ )
            s[0] = 0;
        for ( const Part *& p : _r->sign )
            p = nullptr;
        if ( _r->id[PARTS - MORE] ) /* the icons of those who were looked at before give way */
            for ( int i = KEPT; i < PARTS; ++i ) {
                bigFree( _r->part[i].data );
                _r->part[i] = {};
                _r->id[i] = 0;
            }
        /* its skills, or what it can do */
        int n = 0;
        char group[48];
        for ( int k = 0; k < SKILLS && hero && _knows > 3 && n < SKILLS_; ++k )
            if ( const int well = w.hero( who ).skill[k] ) {
                bool leads = true; /* of a family the first one stands for all; the others follow when there is room */
                for ( int j = 0; j < k; ++j )
                    leads = leads && !( familyOf( j ) == familyOf( k ) && w.hero( who ).skill[j] );
                if ( !leads )
                    continue;
                snprintf( group, sizeof group, "layers.icons.skills.%s.52", FAMILY[familyOf( k )] );
                _r->skills[n][0] = part( group, WORD[k] );
                _r->skills[n++][1] = well > 1 ? part( group, WELL[well - 2] ) : nullptr;
            }
        const uint64_t can = hero ? 0 : abilities( w.creature( who ).word );
        for ( const auto & g : GIFT )
            if ( can >> g.can & 1 && n < SKILLS_ )
                _r->skills[n++][0] = part( GIFTS, g.layer );
        if ( !hero && n < SKILLS_ && w.creature( who ).points )
            _r->skills[n++][0] = part( GIFTS, "Spellcaster" );
        if ( _knows < 4 )
            return;
        const Battle::Sum & s = _r->sum[_on];
        const auto tell = [&]( const int i, const char * const f, const auto... v ) { snprintf( _r->number_[i], sizeof _r->number_[i], f, v... ); };
        tell( DAMAGE_, "%d-%d", static_cast<int>( s.least ), static_cast<int>( s.most ) );
        tell( STRIKES, "%d", s.attack[0] );
        tell( STANDS_, "%d", s.defence[0] );
        tell( SHOTS_STAND, "%d", s.defence[1] );
        tell( HEALTH, "%d", static_cast<int>( s.health - s.hurt ) );
        if ( s.shots >= 0 ) {
            tell( SHOTS_HIT, "%d", s.attack[1] );
            s.shots ? tell( SHOTS, "%d", s.shots ) : tell( SHOTS, "%s", "Inf" );
        }
        tell( SPEED_, "%d", s.speed );
        tell( MOVES, "%d", static_cast<int>( w.army( _army ).left / 100 ) );
        tell( POINTS, "%d", s.points );
        tell( LUCK, "%d", s.luck );
        tell( MORALE, "%d", s.morale );
        if ( hero )
            tell( LEARNT, "%lu", static_cast<unsigned long>( w.deeds( who ).experience ) );
        for ( int i = 0; i < 2; ++i ) {
            char name[16];
            snprintf( name, sizeof name, "%d %s", i ? s.luck : s.morale, i ? "luck" : "morale" );
            _r->sign[i] = part( MOODS, name );
        }
    }
    void Sheet::pick( const int i )
    {
        if ( i < 0 || i >= _seats || i == _on || ( _army >= 0 && _r->who[i] == NONE ) )
            return;
        _on = i;
        compose();
        paint( _r->all );
    }
    Sheet::Did Sheet::click( const int x, const int y )
    {
        if ( in( _r->ok, x, y ) )
            return key( '\n' );
        if ( in( _r->cancel, x, y ) )
            return CLOSES;
        for ( int i = 0; i < _seats; ++i )
            if ( in( _r->seat[i], x, y ) )
                pick( i );
        return STAYS;
    }
    Sheet::Did Sheet::key( const uint8_t k )
    {
        if ( k == '\n' )
            return _spell >= 0 ? CHOSEN : CLOSES;
        if ( k == 27 )
            return CLOSES;
        for ( int i = _on + ( k == '<' ? -1 : 1 ); ( k == '<' || k == '>' ) && i >= 0 && i < _seats; i += k == '<' ? -1 : 1 )
            if ( _spell >= 0 || _r->who[i] != NONE ) {
                pick( i );
                break;
            }
        return STAYS;
    }

    /* ---- the picture ---- */
    void Sheet::draw( const Canvas & c ) const
    {
        memset( c.px, 0, c.w * c.h * sizeof *c.px );
        const Box all_ = c.box();
        const auto at = [&]( const Part * const p, const Box & b ) {
            if ( p && !b.empty() )
                put( c, all_, *p, b.x0 - p->ref.x0, b.y0 - p->ref.y0 );
        };
        if ( _spell >= 0 )
            frameDraw( c, _r->frame, _r->all );
        else
            for ( int i = 0; i < PARTS; ++i )
                if ( const Part & p = _r->part[i]; p.data && &p != _r->okay && i < 14 )
                    put( c, all_, p, _r->all.x0, _r->all.y0 );
        for ( int i = 0; i < _seats; ++i ) {
            const Room::Place & s = _r->place[i];
            at( s.face, _spell >= 0 ? _r->count[i] : _r->seat[i] );
            if ( const Part * const ring = i == _on ? s.lit : s.ring )
                put( c, all_, *ring, s.x, s.y );
        }
        h4::words( c, _font.width( _r->head ) <= _r->title.x1 - _r->title.x0 ? _font : _small, _r->title, _r->head, true, INK, PALE );
        at( _r->okay, _r->ok );
        at( _r->no, _r->cancel );
        if ( _spell >= 0 ) {
            for ( int i = 0; i < _seats; ++i ) {
                h4::words( c, _small, _r->name[i], _r->label[i], false, INK, PALE );
                h4::words( c, _small, _r->state[i], _r->state_[i], false, INK, PALE );
            }
            return;
        }
        for ( int i = 0; i < STACKS; ++i )
            h4::words( c, _knows > 1 ? _small : _tiny, _r->count[i], _r->many[i], true, INK, PALE );
        h4::words( c, _small, _r->level, _r->level_, false, INK, PALE );
        h4::words( c, _small, _r->side, _r->side_, false, INK, PALE );
        h4::words( c, _small.width( _r->outlook_ ) <= _r->outlook.x1 - _r->outlook.x0 ? _small : _tiny, _r->outlook, _r->outlook_, false, INK, PALE );
        for ( int i = 0; i < NUMBERS; ++i )
            h4::words( c, _tiny, _r->number[i], _r->number_[i], true, INK, PALE );
        for ( int i = 0; i < SKILLS_; ++i )
            for ( const Part * const p : _r->skills[i] )
                if ( p )
                    put( c, all_, *p, _r->skill[i].x0, _r->skill[i].y0 );
        for ( int i = 0; i < 2; ++i )
            if ( _r->sign[i] )
                put( c, all_, *_r->sign[i], _r->icon[i].x0, _r->icon[i].y0 );
    }
    void Sheet::paint( const Box & b )
    {
        pieces( b, _screen, _canvas, [this]( const Canvas & c ) { draw( c ); } );
    }
    void Sheet::all()
    {
        paint( { 0, 0, SHOW_W, SHOW_H } );
    }

    const char * Sheet::wrong() const
    {
        if ( strchr( _r->head, '%' ) || !_r->head[0] || strchr( _r->outlook_, '%' ) )
            return "words of a window";
        for ( int i = 0; i < _seats; ++i ) {
            if ( _spell < 0 && _r->who[i] == NONE )
                continue;
            if ( !_r->place[i].face || !_r->place[i].face->data || !_r->place[i].ring->data || !_r->place[i].lit->data )
                return "a face or its ring is missing";
            if ( _spell >= 0 && ( strchr( _r->state_[i], '%' ) || !_r->state_[i][0] ) )
                return "how a hero is";
            if ( _spell < 0 && !( _r->who[i] & HERO ) && !_r->many[i][0] )
                return "how many there are";
        }
        for ( const auto & s : _r->skills )
            if ( ( s[0] && !s[0]->data ) || ( s[1] && !s[1]->data ) )
                return "the picture of a skill is missing";
        for ( const Part * const p : _r->sign )
            if ( p && !p->data )
                return "the picture of luck or morale is missing";
        if ( _r->all.x0 < 0 || _r->all.y0 < 0 || _r->all.x1 > SHOW_W || _r->all.y1 > SHOW_H )
            return "a window does not fit";
        return nullptr;
    }
}
