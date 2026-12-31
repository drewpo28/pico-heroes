/*
 * pico-heroes - see h4.h: two of the game's windows (sheet.cpp): on whom a spell is cast that heals, and what is known of an army
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "battle.h"
#include "skills.h"

namespace h4
{
    inline const char * const SCHOOL[TOWNS] = { "life", "order", "death", "chaos", "nature", "might" }; /* of the heroes' faces */
    inline const char * const FAMILY[skill::FAMILIES] = { "tactics", "combat", "scouting", "nobility", "life", "order", "death", "chaos", "nature" };
    inline const char * const WELL[] = { "Advanced", "Expert", "Master", "Grandmaster" };
    /* what a creature can do, and how its picture is called */
    inline constexpr struct
    {
        Can can;
        const char * layer;
    } GIFT[] = { { SHOOTS, "Ranged" },         { FAR_SHOT, "Long_Range" },      { SHORT_SHOT, "Short_Range" },      { ENDLESS, "Unlimited_Shots" }, { TWO_SHOTS, "Shoots_Twice" },   { SHOT_FIRST, "Ranged_First_Strike" }, { AREA, "Area_Effect" },
                 { GREAT_AREA, "large_area_effect" }, { HAND_TO_HAND, "Normal_Melee" }, { FLIES, "Flying" },         { JUMPS, "Teleport" },          { RETURNS, "Strike_And_Return" }, { CHARGES, "Charging" },          { STRIKES_FIRST, "First_Strike" },
                 { NEVER_SECOND, "First_Strike_Immunity" }, { TWO_BLOWS, "Strikes_Twice" }, { NO_ANSWER, "No_Retaliation" }, { ALWAYS_ANSWERS, "Unlimited_Retaliation" }, { LONG_WEAPON, "Long_Weapon" }, { THREE_HEADS, "3_Headed_Attack" }, { ALL_AROUND, "Hydra_Strike" },
                 { BREATH, "Breath_Attack" },  { WIDE_BREATH, "arc_breath_attack" }, { GHOSTLY, "Insubstantial" }, { BONES, "Skeletal" },         { UNDEAD, "Undead" },            { MACHINE, "Mechanical" },         { ELEMENTAL, "Elemental" },
                 { STONE_SKIN, "Stone_skin" }, { BLOCKS, "Block" },             { MENDS, "Regeneration" },       { DRINKS, "Vampire" },          { AT_SEA, "Sea_Bonus" },         { AGES, "Aging" },                 { CURSES, "Curse" },
                 { WEAKENS, "Weakness" },      { POISONS, "Poison" },           { FREEZES, "Freeze" },  { STUNS, "Stunning" },          { BLINDS, "Blinding" },          { STONES, "Stone_Gaze" },          { BINDS, "Binding" },
                 { FRIGHTENS, "Terror" },      { DEVOURS, "Devouring" },        { LIGHTNING, "Lightning" },      { FIRE_SHIELD, "Fire_Shield" }, { SLAYS_GIANTS, "Giantslayer" }, { HYPNOTIZES, "Hypnotize" },       { RAGES, "Berserk" },
                 { FIRE, "Fire_Attack" },      { COLD, "Cold_Attack" },         { NO_FIRE, "Fire_Resistance" },  { NO_COLD, "Cold_Resistance" }, { LIFE_WARD, "Life_Protection" }, { DEATH_WARD, "Death_Protection" }, { CHAOS_WARD, "Chaos_Protection" },
                 { NO_MAGIC, "Magic_Immunity" }, { HALF_MAGIC, "Magic_Resistance" }, { MOST_MAGIC, "Magic_Resistance" }, { REBORN, "Rebirth" }, { SEES_NOT, "Blind" },
                 { OVER_ALL, "no_ranged_penalties" } };
    /* the hashes of the pictures of all that is peculiar to a creature, in every language the same; how many */
    int giftsOf( const Creature & c, uint32_t * to, int room );
    class Sheet
    {
    public:
        enum Did : uint8_t { STAYS, CLOSES, CHOSEN, OPENS }; /* CHOSEN: whom(); OPENS: about() is to be looked at */
        bool open( Pack & p, World & w, int spell, uint8_t * screen, uint16_t * canvas ); /* one of World::needy(); false: lastError */
        bool look( Pack & p, World & w, int of /* World::Force */, uint8_t * screen, uint16_t * canvas );
        void close();
        bool is() const
        {
            return _r != nullptr;
        }
        void all();
        void ( *under )( const Canvas & c ) = nullptr; /* what stands around it, as the game shows it over the map; nullptr: black */
        Did click( int x, int y );
        Did key( uint8_t k ); /* '<', '>' the next one; '\n'; 27 */
        int whom() const
        {
            return _r->who[_on];
        }
        int about() const
        {
            return _army;
        }
        void hint( int x, int y, bool held, char * to, uint32_t room ) const; /* World::advice() */
        bool holds( int x, int y ) const;                                     /* it stands there */
        static bool prepare( Pack & p );
        static const char * sizeOf( int many ); /* what is told of them from far: a few, some */
        const char * wrong() const; /* for tests */
        int seats() const
        {
            return _seats;
        }
        Box seat( const int i ) const
        {
            return _r->seat[i];
        }

    private:
        static constexpr int PARTS = 50, KEPT = 30 /* the frame, the rings and the faces */, MORE = 12 /* of one creature */, SKILLS_ = 5, NUMBERS = 13;
        struct Room
        {
            uint32_t id[PARTS];
            Part part[PARTS];
            Frame frame;
            Box all, ok, cancel, open, title, seat[STACKS] /* what is clicked */, name[STACKS], state[STACKS], count[STACKS], level, side, outlook, number[NUMBERS], skill[SKILLS_], icon[2];
            struct Place
            {
                int16_t x, y;
                const Part *ring, *lit, *face;
            } place[STACKS];
            const Part *back, *okay, *no, *open_, *sign[2], *skills[SKILLS_][2];
            uint32_t gift[SKILLS_];                  /* the hash of what a creature can do */
            uint8_t skillOf[SKILLS_], well[SKILLS_]; /* a hero's */
            uint16_t who[STACKS]; /* heroes, or what there is in the army */
            char head[96], label[STACKS][40], state_[STACKS][48], many[STACKS][16], outlook_[96], level_[64], side_[24], number_[NUMBERS][16];
            Battle::Sum sum[STACKS];
        };
        bool begin( Pack & p, World & w, uint8_t * screen, uint16_t * canvas );
        bool finish();
        const Part * part( const char * group, uint32_t name );
        const Part * part( const char * group, const char * layer );
        const Part * faceOf( int hero );
        void compose(); /* what the chosen one changes */
        void pick( int i );
        void draw( const Canvas & c ) const;
        void paint( const Box & b );
        Room * _r = nullptr;
        Pack * _pack = nullptr;
        World * _world = nullptr;
        uint8_t * _screen = nullptr;
        uint16_t * _canvas = nullptr;
        Font _font, _small, _tiny;
        int _seats = 0, _on = 0, _spell = -1, _army = -1, _knows = 0;
        bool _ok = false;
    };
}
