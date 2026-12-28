/*
 * pico-heroes - see h4.h: the scripts of the maps. A map has them as words; map.cpp makes bytes of them (Map::code), events.cpp runs those.
 *
 * What the arguments of a word are, a letter each, and how they lie in the bytes behind the word's number (all low byte first):
 *   1 2 4  bytes                 the same
 *   k z    a creature, a spell   2: its place in the tables, NONE
 *   p      a player              a byte: 0 the owner, 1 whose turn it is, 2 the opposing one, 3.. a colour
 *   s      a name                4: the hash of its small letters
 *   t      a text                2: its length; the letters; 0
 *   m      seven amounts         28
 *   a      an artifact           2, 2: which one; its spell, NONE
 *   A      artifacts             2: how many; each as a
 *   h      who has an artifact   1, 1: whether it is a player; who
 *   c      seven stacks          2: of Map::band
 *   B N    a condition, a number their own bytes
 *   X      an action             4: how many bytes; the bytes
 *   L      actions               4: how many bytes; 2: how many actions; each its own bytes
 *   l      the same, but the maps have it from version 1 on
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h4.h"

namespace h4::script
{
    struct Grammar
    {
        const char *word, *has;
    };
    enum Act : uint8_t
    {
        SEQ, IF, TEXT, ASK, SKIRMISH, NO_OP, REM_EVENT, REM_THIS, DETONATE, GOSUB, SET_NUM, SET_BOOL, WIN, LOSE, SWITCH_OFF, SWITCH_ON, VC_TEXT, LC_TEXT, V_MSG, L_MSG, NO_VC_TEXT, NO_LC_TEXT, NO_V_MSG, NO_L_MSG,
        GIVE_CREATURE, TAKE_CREATURE, GIVE_MATERIAL, TAKE_MATERIAL, GIVE_ARTIFACT, TAKE_ARTIFACT, CHANGE_OWNER, BUILD, MORE_MORALE, LESS_MORALE, MORE_LUCK, LESS_LUCK, GIVE_SKILL, INC_SKILL, GIVE_SPELL, INC_EXP, INC_LEVEL,
        MORE_DAMAGE, LESS_DAMAGE, MORE_HEALTH, LESS_HEALTH, MORE_POINTS, LESS_POINTS, MORE_SPEED, LESS_SPEED, FILL_POINTS, DRAIN_POINTS, INC_MOVE, MORE_PEOPLE, LESS_PEOPLE,
        ACTS
    };
    inline constexpr Grammar ACTIONS[] = {
        { "seq", "L" }, { "if", "BXX" }, { "text", "tl" }, { "ask", "tXX" }, { "combat", "1cXX" }, { "no_op", "" }, { "rem_event", "" }, { "rem_this", "" }, { "detonate", "s" }, { "gosub", "s" },
        { "set_num", "sN" }, { "set_bool", "sB" }, { "win", "p" }, { "lose", "p" }, { "disable_vc", "p" }, { "enable_vc", "p" }, { "set_vc_text", "pt" }, { "set_lc_text", "pt" }, { "set_v_msg", "pt" }, { "set_l_msg", "pt" },
        { "clear_vc_text", "p" }, { "clear_lc_text", "p" }, { "clear_v_msg", "p" }, { "clear_l_msg", "p" }, { "give_creature", "1k2" }, { "take_creature", "1k2" }, { "give_material", "pm" }, { "take_material", "pm" },
        { "give_artifact", "1A" }, { "rem_artifact", "1A" }, { "change_owner", "1" }, { "build", "1" }, { "inc_morale", "11" }, { "dec_morale", "11" }, { "inc_luck", "11" }, { "dec_luck", "11" }, { "give_skill", "111" },
        { "inc_skill", "111" }, { "give_spell", "1z" }, { "inc_exp", "14" }, { "inc_level", "11" }, { "inc_damage", "121" }, { "dec_damage", "121" }, { "inc_max_hp", "121" }, { "dec_max_hp", "121" },
        { "inc_max_mana", "121" }, { "dec_max_mana", "121" }, { "inc_speed", "121" }, { "dec_speed", "121" }, { "inc_mana", "12" }, { "dec_mana", "12" }, { "inc_move", "11" }, { "inc_pop", "12" }, { "dec_pop", "12" } };
    static_assert( sizeof ACTIONS / sizeof *ACTIONS == ACTS );

    enum If : uint8_t
    {
        TRUE_, FALSE_, IS_SET, NOT, AND_, OR_, EQUAL, MORE, NOT_LESS, LESS, NOT_MORE, HAS_ALIGNMENT, HAS_HERO, GAVE_SKILL, HAS_ARTIFACT, IS_DEAD, IS_IMPRISONED, PLAYS_ALIGNMENT, PLAYS_COLOUR, IS_COMPUTER, IS_OUT, IS_HUMAN,
        OWNS_HERO, OWNS_TOWN, IFS
    };
    inline constexpr Grammar CONDITIONS[] = {
        { "true", "" }, { "false", "" }, { "var", "s" }, { "not", "B" }, { "and", "BB" }, { "or", "BB" }, { "==", "NN" }, { ">", "NN" }, { ">=", "NN" }, { "<", "NN" }, { "<=", "NN" }, { "has_alignment", "11" }, { "has_hero", "1s" },
        { "give_skill?", "111" }, { "has_artifact", "ha" }, { "is_dead", "s" }, { "is_imprisoned", "s" }, { "is_alignment", "p1" }, { "is_color", "p1" }, { "is_computer", "p" }, { "is_eliminated", "p" }, { "is_human", "p" },
        { "owns_hero", "ps" }, { "owns_town", "ps" } };
    static_assert( sizeof CONDITIONS / sizeof *CONDITIONS == IFS );

    enum Number : uint8_t
    {
        LITERAL, VALUE, NEGATIVE, PLUS, MINUS, TIMES, DIVIDED, REST, RANDOM, DAY_, DAY_OF_WEEK, WEEK_, WEEK_OF_MONTH, MONTH_, CREATURES_, ALL_CREATURES, ALL_HEROES, LEVEL, MASTERY, HAS_MATERIAL, PLAYER, NUMBERS_
    };
    inline constexpr Grammar NUMBERS[] = { { "lit", "4" }, { "var", "s" }, { "neg", "N" }, { "+", "NN" }, { "-", "NN" }, { "*", "NN" }, { "/", "NN" }, { "%", "NN" }, { "rand", "44" }, { "day", "" }, { "dow", "" },
                                           { "week", "" }, { "wom", "" }, { "month", "" }, { "creatures", "1k" }, { "total_creatures", "1" }, { "total_heroes", "1" }, { "exp_level", "1" }, { "mastery", "11" },
                                           { "materials", "p1" }, { "player", "p" } };
    static_assert( sizeof NUMBERS / sizeof *NUMBERS == NUMBERS_ );

    /* names of events, of variables, of heroes and towns: large and small letters are the same */
    inline uint32_t named( const char * const s, const uint32_t n )
    {
        uint32_t h = 2166136261u;
        for ( uint32_t i = 0; i < n; ++i )
            h = ( h ^ static_cast<uint8_t>( s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i] ) ) * 16777619u;
        return h;
    }
}
