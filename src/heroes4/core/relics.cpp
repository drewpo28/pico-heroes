/*
 * pico-heroes - see h4.h: artifacts that are worn. Whose they are, where each is put on, and what it does for a hero, for those who march with it and for
 * the player. What it does is told by the game's own help texts (table.artifacts); potions, scrolls, parchments and wands bring a spell.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "battle.h"
#include "h4.h"
#include "magic.h"
#include "skills.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace h4
{
    namespace
    {
        bool within( const char * s, const char * const word ) /* large letters or small ones */
        {
            const size_t n = strlen( word );
            for ( ; *s; ++s )
                if ( !strncasecmp( s, word, n ) )
                    return true;
            return false;
        }
        /* attack and defence in tenths of what the screens show as ten; 0 for all spells where a word is missing */
        const struct
        {
            const char * word;
            Boon does[8];
        } BOONS[] = {
            { "binding_liquid", { { B_BOTTLE, 1, "bind flyer" } } },
            { "cloud_of_despair", { { B_BOTTLE, 1, "despair" } } },
            { "holy_water", { { B_BOTTLE, 1, "holy water" } } },
            { "kreegan_fire", { { B_BOTTLE, 1, "fireball" } } },
            { "potion_of_cold", { { B_BOTTLE, 1, "freeze" } } },
            { "potion_of_endurance", { { B_BOTTLE, 1, "endurance" } } },
            { "potion_of_fire_resistance", { { B_BOTTLE, 1, "fire resistance" } } },
            { "potion_of_healing", { { B_BOTTLE, 1, "simple healing" } } },
            { "potion_of_health", { { B_BOTTLE, 1, "health boost" } } },
            { "potion_of_luck", { { B_BOTTLE, 1, "fortune" } } },
            { "potion_of_mana", { { B_BOTTLE, 1, "mana" } } },
            { "potion_of_mirth", { { B_BOTTLE, 1, "spiritual fervor" } } },
            { "potion_of_precognition", { { B_BOTTLE, 1, "immortality" } } },
            { "potion_of_quickness", { { B_BOTTLE, 1, "quickness" } } },
            { "potion_of_resistance", { { B_BOTTLE, 1, "magic resistance" } } },
            { "potion_of_restoration", { { B_BOTTLE, 1, "exorcism" } } },
            { "potion_of_speed", { { B_BOTTLE, 1, "speed" } } },
            { "potion_of_strength", { { B_BOTTLE, 1, "strength" } } },
            { "vial_of_acid", { { B_BOTTLE, 1, "acid" } } },
            { "vial_of_blinding_smoke", { { B_BOTTLE, 1, "smoke" } } },
            { "vial_of_choking_gas", { { B_BOTTLE, 1, "choking gas" } } },
            { "vial_of_poison", { { B_BOTTLE, 1, "poison attack" } } },
            /* in both hands */
            { "greatsword", { { B_STRIKE, 13 } } },
            { "mages_staff", { { B_DEARER, -1 } } },
            { "caduceus", { { B_TRAINS, 20, "resurrection" }, { B_POWER, 100, "healing" } } },
            { "staff_of_death", { { B_POWER, 50, "death" } } },
            { "staff_of_enchantment", { { B_CUT, 50, "order" } } },
            { "staff_of_power", { { B_CUT, 33 } } },
            { "staff_of_summoning", { { B_CUT, 50, "summoning" } } },
            { "staff_of_the_witch_king", { { B_POWER, 50, "harm" } } },
            { "halberd_of_speed", { { B_STRIKE, 25 }, { B_SPEED, 2 }, { B_CAN, NEVER_SECOND }, { B_CAN, LONG_WEAPON } } },
            { "thunder_hammer", { { B_STRIKE, 8 }, { B_BOLT, 70 }, { B_BOLT_MORE, 7 } } },
            /* bows */
            { "crossbow", { { B_SHOT, 3 }, { B_CAN, FAR_SHOT }, { B_CAN, SHOOTS } } },
            { "longbow", { { B_SHOT, 5 }, { B_CAN, SHOOTS } } },
            { "centaurs_spear", { { B_STRIKE, 8 }, { B_SHOT, 8 }, { B_CAN, SHOOTS }, { B_ALL_CAN, HAND_TO_HAND } } },
            { "barbarian_throwing_club", { { B_STRIKE, 5 }, { B_SHOT, 5 }, { B_CAN, SHOOTS }, { B_CAN, STUNS }, { B_SHOT_PUTS, STUNNED } } },
            { "snipers_crossbow", { { B_SHOT, 3 }, { B_CAN, SHOOTS }, { B_CAN, FAR_SHOT }, { B_ALL_CAN, FAR_SHOT } } },
            { "throwing_spear", { { B_STRIKE, 8 }, { B_SHOT, 8 }, { B_CAN, SHOOTS } } },
            { "valders_bow_of_sloth", { { B_SHOT, 5 }, { B_CAN, SHOOTS }, { B_SHOT_PUTS, SLOWED } } },
            { "hawkins_bow_of_speed", { { B_SHOT, 5 }, { B_CAN, SHOOTS }, { B_ALL_CAN, TWO_SHOTS } } },
            { "davids_sling", { { B_CAN, SHOOTS }, { B_ALL_CAN, SLAYS_GIANTS } } },
            { "tavins_sling", { { B_SHOT, 10 }, { B_CAN, SHOOTS } } },
            { "nomad_blackbow", { { B_SHOT, 20 }, { B_CAN, SHOOTS } } },
            { "emerald_longbow", { { B_SHOT, 30 }, { B_CAN, SHOOTS } } },
            { "bow_of_the_white_stag", { { B_SHOT, 50 }, { B_CAN, SHOOTS } } },
            /* on the shoulders */
            { "mantle_of_spell_turning", { { B_WARD, 70 } } },
            { "robe_of_the_guardian", { { B_ROBE, 3 } } },
            { "cape_of_protection", { { B_ALL_WARD, 30 } } },
            { "cloak_of_confusion", { { B_SLIPS, 1 } } },
            { "cowl_of_resistance", { { B_WARD, 50 } } },
            { "mages_robe", { { B_DEARER, -1 } } },
            { "neeners_invulnerable_cloak", { { B_WARD, 100 } } },
            { "warding_robe", { { B_WARD, 30 } } },
            /* on the feet */
            { "boots_of_speed", { { B_WALKS, 50 } } },
            { "surefooted_boots", { { B_GROUND, 4 }, { B_GROUND, 3 }, { B_GROUND, 2 }, { B_GROUND, 1 }, { B_GROUND, 0 } } },
            { "winged_sandals", { { B_ALL_MOVE, 2 } } },
            { "fireproof_boots", { { B_GROUND, 0 } } },
            { "ogs_sandals", { { B_GROUND, 3 } } },
            { "sandwalker_sandals", { { B_GROUND, 2 } } },
            { "snowshoes", { { B_GROUND, 1 } } },
            { "swamp_boots", { { B_GROUND, 4 } } },
            /* on the head */
            { "helm_of_command", { { B_ALL_HARM, 20 }, { B_ALL_GUARD, 20 }, { B_ALL_SPEED, 1 } } },
            { "helm_of_power", { { B_WELL, 20 }, { B_SPRING, 4 } } },
            { "seamans_hat", { { B_HAT, 1 } } },
            { "circlet_of_wisdom", { { B_WELL, 10 }, { B_SPRING, 2 } } },
            { "crown_of_the_mind", { { B_READS_MINDS, 1 } } },
            { "hideous_mask", { { B_CAN, FRIGHTENS } } },
            { "magic_amplifier", { { B_ALL_CUT, 33 } } },
            { "mind_shield", { { B_SAFE, SAFE_MIND } } },
            { "mullichs_helm_of_leadership", { { B_MORALE, 2 }, { B_ALL_SPEED, 1 } } },
            { "supreme_crown_of_the_magi", { { B_WELL, 50 }, { B_SPRING, 10 } } },
            { "cap_of_knowledge", { { B_WELL, 5 }, { B_SPRING, 1 } } },
            { "helm_of_vision", { { B_SAFE, SAFE_BLIND } } },
            { "padded_helm", { { B_SAFE, SAFE_STUN } } },
            /* in the left hand */
            { "shield", { { B_GUARD, 3 } } },
            { "guildmasters_compendium", { { B_BOOK, 4 } } },
            { "lions_shield_of_courage", { { B_ALL_GUARD, 40 }, { B_GUARD, 3 } } },
            { "masters_journal", { { B_BOOK, 3 } } },
            { "shield_of_chaos", { { B_ALL_GUARD, 30 }, { B_GUARD, 3 }, { B_ALL_CAN, ORDER_WARD } } },
            { "shield_of_darkness", { { B_ALL_GUARD, 30 }, { B_GUARD, 3 }, { B_ALL_CAN, LIFE_WARD } } },
            { "shield_of_light", { { B_ALL_GUARD, 30 }, { B_GUARD, 3 }, { B_ALL_CAN, DEATH_WARD } } },
            { "shield_of_order", { { B_ALL_GUARD, 30 }, { B_GUARD, 3 }, { B_ALL_CAN, CHAOS_WARD } } },
            { "unnatural_shield", { { B_ALL_GUARD, 30 }, { B_GUARD, 3 }, { B_ALL_CAN, NATURE_WARD } } },
            { "tome_of_life", { { B_TOME, 0 } } },
            { "tome_of_order", { { B_TOME, 1 } } },
            { "tome_of_death", { { B_TOME, 2 } } },
            { "tome_of_chaos", { { B_TOME, 3 } } },
            { "tome_of_nature", { { B_TOME, 4 } } },
            { "demonary", { { B_POWER, 100, "demon" } } },
            { "dragon_scale_shield", { { B_ALL_GUARD, 30 }, { B_GUARD, 3 }, { B_ALL_CAN, NO_FIRE } } },
            { "journeymans_notebook", { { B_BOOK, 2 } } },
            { "logbook_of_the_master_sailor", { { B_SAILS, 25 } } },
            { "steadfast_shield", { { B_ALL_GUARD, 30 }, { B_GUARD, 3 } } },
            { "adamantine_shield", { { B_ALL_GUARD, 50 }, { B_GUARD, 3 } } },
            { "archmages_spellbook", { { B_BOOK, 5 } } },
            { "apprentices_handbook", { { B_BOOK, 1 } } },
            { "dwarven_shield", { { B_ALL_GUARD, 20 }, { B_GUARD, 3 } } },
            /* carried */
            { "telescope", { { B_SEES, 1 } } },
            { "breeze_the_falcon", { { B_SEES, 2 } } },
            { "marantheas_mug", { { B_MORALE, 3 } } },
            { "shackles_of_war", { { B_CHAINS, 1 } } },
            { "arrow_of_slaying", { { B_CAN, SLAYS_GIANTS } } },
            { "brazier_of_sulfur", { { B_PAYS + 4, 1 } } },
            { "cube_of_crystals", { { B_PAYS + 3, 1 } } },
            { "flask_of_mercury", { { B_PAYS + 5, 1 } } },
            { "gias_gems", { { B_PAYS + 6, 1 } } },
            { "poison_arrow", { { B_SHOT_PUTS, POISONED } } },
            { "purse_of_pennypinching", { { B_THRIFT, 10 } } },
            { "sack_of_gold", { { B_PAYS, 750 } } },
            { "bag_of_gold", { { B_PAYS, 500 } } },
            { "purse_of_gold", { { B_PAYS, 250 } } },
            { "cart_of_lumber", { { B_PAYS + 1, 2 } } },
            { "cart_of_ore", { { B_PAYS + 2, 2 } } },
            { "flaming_arrow", { { B_CAN, AREA } } },
            { "arrow_of_stunning", { { B_SHOT_PUTS, STUNNED } } },
            { "badge_of_courage", { { B_SAFE, SAFE_FEAR } } },
            { "compass", { { B_SAILS, 50 } } },
            { "crest_of_valor", { { B_MORALE, 1 } } },
            { "victory_banner", { { B_MORALE, 1 } } },
            { "crystal_of_light", { { B_SEES, 2 } } },
            { "crystal_of_memory", { { B_SAFE, SAFE_FORGET } } },
            { "four_leaf_clover", { { B_LUCK, 1 } } },
            { "gamblers_deck", { { B_LUCK, 1 } } },
            { "horseshoe", { { B_LUCK, 1 } } },
            { "spiders_silk_arrow", { { B_SHOT_PUTS, BOUND } } },
            { "legs_of_legion", { { B_GROWS, 50 } } },
            { "torso_of_legion", { { B_GROWS + 1, 50 } } },
            { "arms_of_legion", { { B_GROWS + 2, 50 } } },
            { "head_of_legion", { { B_GROWS + 3, 50 } } },
            { "statue_of_legion", { { B_GROWS, 100 }, { B_GROWS + 1, 100 }, { B_GROWS + 2, 100 }, { B_GROWS + 3, 100 } } },
            /* round the neck */
            { "fizbin_of_misfortune", { { B_FOES_HAVE, UNLUCKY } } },
            { "mirror_of_spell_turning", { { B_HAS, MIRRORED } } },
            { "amulet_of_fear", { { B_HAS, DREADED } } },
            { "amulet_of_the_undertaker", { { B_TRAINS, 10, "necromancy" } } },
            { "ankh_of_life", { { B_TRAINS, 5, "resurrection" } } },
            { "druids_chain", { { B_TRAINS, 1, "summoning" } } },
            { "medal_of_honor", { { B_MORALE, 2 } } },
            { "necklace_of_charm", { { B_TRAINS, 5, "charm" } } },
            { "statesmans_medal", { { B_TRAINS, 10, "diplomacy" } } },
            { "staads_scarab_of_summoning", { { B_POWER, 100, "summoning" } } },
            /* in the right hand */
            { "axe", { { B_STRIKE, 8 }, { B_SPEED, -1 } } },
            { "longsword", { { B_STRIKE, 3 }, { B_GUARD_NEAR, 3 } } },
            { "axe_of_legends", { { B_STRIKE, 8 }, { B_ALL_HARM, 40 } } },
            { "flaming_sword", { { B_STRIKE, 3 }, { B_GUARD_NEAR, 3 }, { B_FIRE, 30 }, { B_FIRE_MORE, 3 } } },
            { "soul_stealer", { { B_STRIKE, 4 }, { B_GUARD_NEAR, 4 }, { B_CAN, DRINKS } } },
            { "sword_of_swiftness", { { B_STRIKE, 6 }, { B_GUARD_NEAR, 6 }, { B_CAN, TWO_BLOWS } } },
            { "tynans_dagger_of_despair", { { B_BLOW_PUTS, SAD } } },
            { "demon_slayer", { { B_STRIKE, 3 }, { B_GUARD_NEAR, 3 }, { B_FEARS_NO_DEATH, 50 } } },
            { "giant_slayer", { { B_STRIKE, 3 }, { B_GUARD_NEAR, 3 }, { B_CAN, SLAYS_GIANTS } } },
            { "monks_mace", { { B_ALL_HARM, 30 } } },
            { "wand_of_animate_dead", { { B_WAND, 2, "animate dead" } } },
            { "wand_of_bless", { { B_WAND, 2, "bless" } } },
            { "wand_of_curse", { { B_WAND, 2, "curse" } } },
            { "wand_of_fire", { { B_WAND, 2, "fire bolt" } } },
            { "wand_of_fireball", { { B_WAND, 2, "fireball" } } },
            { "wand_of_haste", { { B_WAND, 2, "haste" } } },
            { "wand_of_healing", { { B_WAND, 2, "heal" } } },
            { "wand_of_ice", { { B_WAND, 2, "ice bolt" } } },
            { "wand_of_illusion", { { B_WAND, 2, "illusionary ally" } } },
            { "wand_of_weakness", { { B_WAND, 2, "weakness" } } },
            { "minotaurs_battleax", { { B_STRIKE, 50 } } },
            { "sword_of_the_gods", { { B_STRIKE, 3 }, { B_GUARD_NEAR, 3 }, { B_ALL_HARM, 50 } } },
            { "dwarven_hammer", { { B_STRIKE, 10 } } },
            /* rings */
            { "ring_of_regeneration", { { B_CAN, MENDS } } },
            { "equestrians_gloves", { { B_WALKS, 25 } } },
            { "leprechauns_ring", { { B_LUCK, 2 } } },
            { "lesser_ring_of_vulnerability", { { B_PIERCES, 1 } } },
            { "poison_ring", { { B_BLOW_PUTS, POISONED } } },
            { "ring_of_elementals", { { B_POWER, 100, "elemental" } } },
            { "ring_of_permanency", { { B_SAFE, SAFE_ENDS } } },
            { "ring_of_speed", { { B_ALL_SPEED, 2 }, { B_SPEED, 2 } } },
            { "greater_ring_of_vulnerability", { { B_BARES, 1 } } },
            { "ring_of_health", { { B_HEALTH, 50 } } },
            { "ring_of_protection", { { B_ALL_GUARD, 20 } } },
            { "ring_of_strength", { { B_STRIKE, 5 }, { B_SHOT, 5 } } },
            { "warlords_ring", { { B_ALL_HARM, 20 } } },
            { "wizards_ring", { { B_WELL, 5 }, { B_SPRING, 1 } } },
            /* on the body */
            { "chainmail", { { B_GUARD, 8 }, { B_MOVE, -1 }, { B_DEARER, 1 } } },
            { "leather_armor", { { B_GUARD, 5 } } },
            { "plate_mail", { { B_GUARD, 10 }, { B_MOVE, -2 }, { B_DEARER, 2 } } },
            { "armor_of_chaos", { { B_GUARD, 20 }, { B_CAN, ORDER_WARD } } },
            { "armor_of_darkness", { { B_GUARD, 20 }, { B_CAN, LIFE_WARD } } },
            { "armor_of_light", { { B_GUARD, 20 }, { B_CAN, DEATH_WARD } } },
            { "armor_of_order", { { B_GUARD, 20 }, { B_CAN, CHAOS_WARD } } },
            { "unnatural_armor", { { B_GUARD, 20 }, { B_CAN, NATURE_WARD } } },
            { "breastplate_of_regeneration", { { B_GUARD, 20 }, { B_CAN, MENDS } } },
            { "brimstone_breastplate", { { B_GUARD, 20 }, { B_CAN, FIRE_SHIELD } } },
            { "dragon_scale_armor", { { B_GUARD, 25 }, { B_CAN, NO_FIRE } } },
            { "gryphonhearts_plate_mail", { { B_GUARD, 30 } } },
            { "scale_mail_of_strength", { { B_GUARD, 10 }, { B_STRIKE, 10 }, { B_SHOT, 10 } } },
            { "adamantine_armor", { { B_GUARD, 50 } } },
            { "elven_chainmail", { { B_GUARD, 10 } } },
            { "golden_plate_mail", { { B_GUARD, 25 }, { B_DEARER, 1 } } },
            /* those that only a map or a script brings */
            { "true_gryphonheart_blade", { { B_STRIKE, 8 }, { B_GUARD_NEAR, 8 }, { B_ALL_HARM, 40 } } },
            { "false_gryphonheart_blade", { { B_STRIKE, 8 }, { B_GUARD_NEAR, 8 } } },
            { "deadwood_staff", { { B_WAND, 4, "hand of death" } } },
            { "cloak_of_darkness", { { B_GUARD, 10 }, { B_POWER, 25, "death" }, { B_CAN, LIFE_WARD } } },
            { "ring_of_light", { { B_STRIKE, 10 }, { B_SHOT, 10 }, { B_POWER, 25, "life" }, { B_CAN, DEATH_WARD } } },
            { "tiger_armor", { { B_GUARD, 25 }, { B_SPEED, 2 }, { B_MOVE, 2 } } },
            { "tiger_helm", { { B_GUARD, 5 }, { B_STRIKE, 5 }, { B_SHOT, 5 }, { B_CAN, NEVER_SECOND } } },
            { "frost_hammer", { { B_STRIKE, 25 }, { B_CAN, FREEZES } } },
            { "harmonic_chainmail", { { B_GUARD, 15 }, { B_HAS, GLAD } } },
            { "necklace_of_muses", { { B_WELL, 15 }, { B_SPRING, 5 } } },
            { "aiffes_mandolin", { { B_SONG, 1, "song of peace" }, { B_SONG, 1, "evil hour" }, { B_SONG, 1, "mass spiritual fervor" } } },
            { "necklace_of_balance", { { B_POWER, 25, "order" }, { B_POWER, 25, "chaos" } } },
            { "flame_of_chaos", { { B_CAN, ORDER_WARD }, { B_CAN, NO_COLD }, { B_DEARER, -2, "chaos" } } },
            { "ice_scales", { { B_CAN, CHAOS_WARD }, { B_CAN, NO_FIRE }, { B_DEARER, -2, "order" } } },
            { "archmages_hat", { { B_WELL, 10 }, { B_SPRING, 2 }, { B_HAS, BLURRED } } },
            { "staff_of_disruption", { { B_WELL, 10 }, { B_PIERCES, 1 } } },
            { "wayfaring_boots", { { B_WELL, 10 }, { B_WALKS, 25 }, { B_GROUND, 4 }, { B_GROUND, 3 }, { B_GROUND, 2 }, { B_GROUND, 1 }, { B_GROUND, 0 } } },
            { "ring_of_flares", { { B_WELL, 10 }, { B_DEARER, -2 } } },
            { "angelfeather_cloak", { { B_WELL, 10 }, { B_CAN, FLIES }, { B_HAS, SHIELDED, "celestial armor" } } },
        };
        const struct
        {
            const char * word[5];
            Boon does[3];
        } SETS[] = { { { "cloak_of_darkness", "ring_of_light" }, { { B_HAS, GUARDED, "guardian angel" } } },
                     { { "necklace_of_balance", "flame_of_chaos", "ice_scales" }, { { B_HAS, MIRRORED } } },
                     { { "tiger_armor", "tiger_helm", "frost_hammer" }, { { B_CAN, MENDS }, { B_HAS, DRAGON } } },
                     { { "harmonic_chainmail", "necklace_of_muses", "aiffes_mandolin" }, { { B_BLOW_PUTS, PEACEFUL }, { B_SHOT_PUTS, PEACEFUL } } },
                     { { "archmages_hat", "staff_of_disruption", "wayfaring_boots", "ring_of_flares", "angelfeather_cloak" }, { { B_BARES, 1 } } } };
        static_assert( sizeof SETS / sizeof *SETS == 5, "World::worn() goes through them" );
        /* what a hero of a higher class has of it, as the class's own text says; its word is that of skill::CLASS */
        const struct
        {
            const char * word;
            Boon does[4];
        } GIFTS[] = {
            { "general", { { B_MORALE, 1 } } },
            { "field_marshal", { { B_ALL_HARM, 10 } } },
            { "lord_commander", { { B_MORALE, 2 } } },
            { "ranger", { { B_SHOT, 5 }, { B_CAN, SHOOTS } } },
            { "warlord", { { B_STRIKE, 5 } } },
            { "guildmaster", { { B_CAN, STUNS } } },
            { "crusader", { { B_HAS, GLAD } } },
            { "paladin", { { B_CAN, DEATH_WARD } } },
            { "prophet", { { B_HAS, ARMOURED } } },
            { "cardinal", { { B_TRAINS, 5, "resurrection" } } },
            { "monk", { { B_CAN, CHAOS_WARD } } },
            { "illusionist", { { B_POWER, 20, "copies" } } },
            { "battle_mage", { { B_POWER, 20, "magic fist" }, { B_POWER, 20, "ice bolt" }, { B_KNOWS, 1, "magic fist" } } },
            { "seer", { { B_SEES, 2 } } },
            { "wizard_king", { { B_BLOW_PUTS, UNLUCKY }, { B_SHOT_PUTS, UNLUCKY } } },
            { "wizard", { { B_DEARER, -2 } } },
            { "enchanter", { { B_POWER, 20, "summoning" }, { B_POWER, 20, "copies" } } },
            { "reaver", { { B_HAS, LUSTY } } },
            { "assassin", { { B_HAS, HASTED } } },
            { "ninja", { { B_CAN, POISONS } } },
            { "dark_lord", { { B_BLOW_PUTS, SAD }, { B_SHOT_PUTS, SAD } } },
            { "dark_priest", { { B_CAN, DRINKS } } },
            { "shadow_mage", { { B_HAS, BLURRED } } },
            { "demonologist", { { B_POWER, 50, "demonic" } } },
            { "pyromancer", { { B_CAN, FIRE_SHIELD } } },
            { "fireguard", { { B_CAN, NO_FIRE } } },
            { "fire_diviner", { { B_POWER, 20, "fire" } } },
            { "witch_king", { { B_CAN, FRIGHTENS } } },
            { "heretic", { { B_PIERCES, 1 } } },
            { "lich", { { B_CAN, AGES } } },
            { "warlock", { { B_WELL, 10 }, { B_SPRING, 1 } } },
            { "warden", { { B_ALL_GUARD, 10 } } },
            { "green_knight", { { B_POWER, 20, "summon wolf" }, { B_KNOWS, 1, "summon wolf" } } },
            { "bard", { { B_HAS, LUCKY } } },
            { "beast_lord", { { B_POWER, 20, "summon wolf" }, { B_POWER, 20, "summon tiger" }, { B_KNOWS, 1, "summon wolf" } } },
            { "summoner", { { B_TRAINS, 1, "summoning" } } },
            { "archmage", { { B_POWER, 20 } } },
        };
        constexpr int KNOWN = sizeof BOONS / sizeof *BOONS;

        /* the words of the table, and which places on the body they are */
        const struct
        {
            const char * word;
            uint8_t first, last;
        } FITS[] = { { "bow", ON_BOW, ON_BOW },          { "feet", ON_FEET, ON_FEET },     { "head", ON_HEAD, ON_HEAD },   { "miscellaneous", ON_BELT, ON_BELT + 3 },    { "neck", ON_NECK, ON_NECK },
                     { "left hand", ON_LEFT, ON_LEFT }, { "torso", ON_BODY, ON_BODY },   { "ring", ON_RING, ON_RING + 1 }, { "shoulders", ON_BACK, ON_BACK }, { "right hand", ON_RIGHT, ON_RIGHT } };
        constexpr int BOTH = sizeof FITS / sizeof *FITS;

        bool among( const Spell & s, const char * const word, const Creature * const list )
        {
            static const char * const SCHOOLS[] = { "life", "order", "death", "chaos", "nature" };
            if ( !word )
                return true;
            for ( int i = 0; i < 5; ++i )
                if ( !strcmp( word, SCHOOLS[i] ) )
                    return s.school == i;
            if ( !strcmp( word, "copies" ) )
                return s.does == COPIES;
            if ( !strcmp( word, "fire" ) )
                return s.is( FIRE_ONE );
            if ( !strcmp( word, s.word ) )
                return true;
            const char * const called = s.summons >= 0 && s.is( SUMMONING ) ? list[s.summons].word : "";
            if ( !strcmp( word, "summoning" ) )
                return s.is( SUMMONING );
            if ( !strcmp( word, "healing" ) )
                return s.is( HEALING ) && !s.is( DAMAGE );
            if ( !strcmp( word, "harm" ) )
                return s.school == 3 && s.is( DAMAGE );
            if ( !strcmp( word, "elemental" ) )
                return within( called, "elemental" );
            for ( const char * const c : { "imp", "cerberus", "venom", "devil", "demon" } )
                if ( within( called, c ) )
                    return true;
            return false;
        }
    }

    /* the row of the table above and the places it fits: once, when the artifacts are read */
    void World::fitted( Relic & r, const Word & word, const Word & slot )
    {
        r.boon = 255;
        r.fits = 255;
        for ( int i = 0; i < KNOWN; ++i )
            if ( word.is( BOONS[i].word ) )
                r.boon = static_cast<uint8_t>( i );
        for ( int i = 0; i < BOTH; ++i )
            if ( slot.is( FITS[i].word ) )
                r.fits = static_cast<uint8_t>( i );
        if ( slot.is( "both hands" ) )
            r.fits = BOTH;
        static_assert( KNOWN < 255 );
    }
    const Boon * World::boons( const int relic ) const
    {
        return relic >= 0 && relic < _relics && _relic[relic].boon != 255 ? BOONS[_relic[relic].boon].does : nullptr;
    }
    const Boon * World::gifted( const int hero ) const
    {
        const int trade = _map->hero[hero].trade;
        for ( const auto & g : GIFTS )
            if ( trade < skill::CLASSES && trade > 10 /* those one begins with have none */ && !strcmp( g.word, skill::CLASS[trade] ) )
                return g.does;
        return nullptr;
    }
    const Boon * World::whole( const int hero, const int set ) const
    {
        for ( const char * const word : SETS[set].word ) {
            bool has = !word;
            for ( uint32_t i = 0; !has && i < _gifts; ++i )
                has = _gift[i].of == ( OF_HERO | hero ) && _gift[i].at != SACK && _gift[i].relic < _relics && _relic[_gift[i].relic].boon != 255 && !strcmp( BOONS[_relic[_gift[i].relic].boon].word, word );
            if ( !has )
                return nullptr;
        }
        return SETS[set].does;
    }
    int World::boon( const int hero, const int what ) const
    {
        int is = 0;
        worn( hero, [&]( const Boon & b ) { is += b.what == what ? b.n : 0; } );
        return is;
    }
    int World::boonOf( const Stack ( &s )[STACKS], const int what ) const
    {
        int is = 0;
        for ( const Stack & k : s )
            if ( k.what != NONE && k.what & HERO && !_deeds[k.what & ~HERO].dead )
                is = std::max( is, boon( k.what & ~HERO, what ) );
        return is;
    }
    int World::trained( const int hero, const char * const skill ) const
    {
        int is = 0;
        worn( hero, [&]( const Boon & b ) { is += b.what == B_TRAINS && !strcmp( b.word, skill ) ? b.n : 0; } );
        return is;
    }
    /* so many of the grounds that boots know */
    uint32_t World::boots( const Stack ( &s )[STACKS] ) const
    {
        uint32_t is = 0;
        for ( const Stack & k : s )
            if ( k.what != NONE && k.what & HERO && !_deeds[k.what & ~HERO].dead )
                worn( k.what & ~HERO, [&]( const Boon & b ) { is |= b.what == B_GROUND ? 1u << EASIER[b.n] : 0; } );
        return is;
    }

    /* ---- spells ---- */
    int World::asks( const int hero, const int spell ) const
    {
        const Spell & s = _spell[spell];
        int is = s.cost, cut = 0;
        worn( hero, [&]( const Boon & b ) {
            is += b.what == B_DEARER && among( s, b.word, _creature ) ? b.n : 0;
            cut = b.what == B_CUT && among( s, b.word, _creature ) ? std::max<int>( cut, b.n ) : cut;
        } );
        if ( scrolled( hero, spell ) )
            cut = std::max( cut, 50 );
        return std::max( 1, is - is * cut / 100 );
    }
    int World::mightOf( const int hero, const int spell ) const
    {
        int is = 0;
        worn( hero, [&]( const Boon & b ) { is += b.what == B_POWER && among( _spell[spell], b.word, _creature ) ? b.n : 0; } );
        return is;
    }
    bool World::scrolled( const int hero, const int spell ) const
    {
        for ( uint32_t i = 0; _deeds[hero].worn && i < _gifts; ++i )
            if ( _gift[i].of == ( OF_HERO | hero ) && _gift[i].at != SACK && _gift[i].relic == ( A_SCROLL | spell ) )
                return true;
        bool is = false;
        if ( _deeds[hero].worn )
            worn( hero, [&]( const Boon & b ) { is = is || ( b.what == B_SONG && !strcmp( b.word, _spell[spell].word ) ); } );
        return is;
    }
    /* the books that hold it: the hero must have the skill all the same */
    bool World::booked( const int hero, const int spell ) const
    {
        const Spell & s = _spell[spell];
        bool is = false;
        if ( s.is( TEACHABLE ) )
            worn( hero, [&]( const Boon & b ) { is = is || ( b.what == B_BOOK && b.n == s.level ) || ( b.what == B_TOME && b.n == s.school ) || ( b.what == B_KNOWS && !strcmp( b.word, s.word ) ); } );
        return is;
    }
    int World::bottles( const int hero, const int spell ) const
    {
        int n = 0;
        for ( uint32_t i = 0; i < _gifts; ++i )
            if ( const Boon * const b = _gift[i].of == ( OF_HERO | hero ) ? boons( _gift[i].relic ) : nullptr; b && b->what == B_BOTTLE && !strcmp( b->word, _spell[spell].word ) )
                ++n;
        return n;
    }
    int World::holds( const int hero, const int spell, const bool wand ) const
    {
        for ( uint32_t i = 0; i < _gifts; ++i )
            if ( const Boon * const b = _gift[i].of == ( OF_HERO | hero ) && ( !wand || _gift[i].at != SACK ) ? boons( _gift[i].relic ) : nullptr )
                for ( const Boon * k = b; k->what; ++k )
                    if ( k->what == ( wand ? B_WAND : B_BOTTLE ) && k->word && !strcmp( k->word, _spell[spell].word ) )
                        return static_cast<int>( i );
        return -1;
    }
    void World::drink( const int hero, const int spell )
    {
        for ( uint32_t i = 0; i < _gifts; ++i )
            if ( const Boon * const b = _gift[i].of == ( OF_HERO | hero ) ? boons( _gift[i].relic ) : nullptr; b && b->what == B_BOTTLE && !strcmp( b->word, _spell[spell].word ) ) {
                _gift[i] = _gift[--_gifts];
                ++changes;
                return;
            }
    }

    /* ---- whose they are ---- */
    bool World::places( const int relic, uint8_t & first, uint8_t & last ) const
    {
        if ( relic & ( A_SCROLL | A_PARCHMENT ) )
            first = last = ON_LEFT;
        else if ( relic >= _relics || _relic[relic].fits == 255 )
            return false;
        else if ( _relic[relic].fits == BOTH )
            first = last = ON_RIGHT;
        else {
            first = FITS[_relic[relic].fits].first;
            last = FITS[_relic[relic].fits].last;
        }
        return true;
    }
    bool World::twoHanded( const int relic ) const
    {
        return relic < _relics && _relic[relic].fits == BOTH;
    }
    Gift * World::wornAt( const int hero, const int at )
    {
        for ( uint32_t i = 0; i < _gifts; ++i )
            if ( _gift[i].of == ( OF_HERO | hero ) && _gift[i].at == at )
                return _gift + i;
        return nullptr;
    }
    bool World::wears( const int hero, const int relic, const int at )
    {
        uint8_t first, last;
        if ( !places( relic, first, last ) || at < first || at > last || wornAt( hero, at ) )
            return false;
        if ( twoHanded( relic ) && wornAt( hero, ON_LEFT ) )
            return false;
        const Gift * const right = at == ON_LEFT ? wornAt( hero, ON_RIGHT ) : nullptr;
        return !right || !twoHanded( right->relic );
    }
    /* put on, or into the sack: 255. False: it does not fit, or there is no room */
    bool World::puts( const uint32_t gift, const uint16_t of, const uint8_t at )
    {
        if ( gift >= _gifts )
            return false;
        Gift & g = _gift[gift];
        const Gift was = g;
        g.of = NONE; /* so that it is not in its own way */
        if ( at != SACK && ( ( of & OF_ALL ) != OF_HERO || !wears( of & OF_WHO, g.relic, at ) ) ) {
            g = was;
            return false;
        }
        g.of = of;
        g.at = at;
        for ( const uint16_t who : { was.of, of } )
            if ( who != NONE && ( who & OF_ALL ) == OF_HERO )
                counts( who & OF_WHO );
        if ( at != SACK && g.relic & A_PARCHMENT ) /* read once, and it is gone */
            if ( const int hero = of & OF_WHO, spell = g.relic & 0xFF; learnSpell( hero, spell ) ) {
                _gift[gift] = _gift[--_gifts];
                counts( hero );
            }
        ++changes;
        return true;
    }
    /* what a hero wears is counted, so that who has nothing costs no time */
    void World::counts( const int hero )
    {
        uint8_t n = 0;
        for ( uint32_t i = 0; i < _gifts; ++i )
            n = static_cast<uint8_t>( n + ( _gift[i].of == ( OF_HERO | hero ) && _gift[i].at != SACK ) );
        _deeds[hero].worn = n;
    }
    /* to a stack's hero who can put it on, or the first one's sack, or the army's */
    void World::hand( const int relic, const uint16_t to )
    {
        const Stack * s = nullptr;
        if ( ( to & OF_ALL ) == OF_TOWN )
            s = _town[to & OF_WHO].stack;
        else if ( ( to & OF_ALL ) == OF_BAND )
            s = _map->band[to & OF_WHO].stack;
        else if ( !( to & OF_ALL ) )
            s = _army[to].stack;
        if ( !more( _gift, _gifts, Gift{ to, static_cast<uint16_t>( relic ), SACK, 0 } ) )
            return;
        const uint32_t is = _gifts - 1;
        int first = -1;
        uint8_t from, last;
        const bool fits = places( relic, from, last );
        for ( int i = 0; s && i < STACKS; ++i ) {
            if ( s[i].what == NONE || !( s[i].what & HERO ) || _deeds[s[i].what & ~HERO].dead )
                continue;
            const int hero = s[i].what & ~HERO;
            first = first < 0 ? hero : first;
            for ( int at = from; fits && !( relic & A_PARCHMENT && ( _deeds[hero].known[( relic & 0xFF ) >> 3] >> ( relic & 7 ) & 1 ) ) && at <= last; ++at )
                if ( puts( is, static_cast<uint16_t>( OF_HERO | hero ), static_cast<uint8_t>( at ) ) )
                    return;
        }
        if ( first >= 0 )
            puts( is, static_cast<uint16_t>( OF_HERO | first ), SACK );
    }
    /* an army's own and those of its heroes */
    bool World::carries( const uint16_t whose, const Stack * const s, const Gift & g ) const
    {
        if ( g.of == whose )
            return true;
        for ( int i = 0; s && i < STACKS && ( g.of & OF_ALL ) == OF_HERO; ++i )
            if ( s[i].what != NONE && s[i].what & HERO && ( s[i].what & ~HERO ) == ( g.of & OF_WHO ) )
                return true;
        return false;
    }
    /* who is beaten leaves them to the army that won; heir -1: they are lost */
    void World::spoils( const uint16_t whose, const Stack * const s, const int heir )
    {
        uint32_t left = _gifts;
        Tiding told = { Tiding::SPOILS, 0, 0, 0, {} }; /* the person is shown what was won, five at a time */
        std::fill( told.what, told.what + STACKS, Stack{ NONE, 0 } );
        int many = 0, per = 5; /* a window has eight pictures: the heroes who may have them are there too */
        for ( int i = 0; heir >= 0 && i < STACKS; ++i )
            if ( const Stack & k = _army[heir].stack[i]; k.what != NONE && k.what & HERO && !_deeds[k.what & ~HERO].dead )
                per = std::max( 1, per - ( ++many > 3 ) );
        many = 0;
        told.hero = static_cast<uint16_t>( std::max( heir, 0 ) );
        const auto tells = [&]() {
            if ( many && heir >= 0 )
                tide( told, _army[heir].owner );
            std::fill( told.what, told.what + STACKS, Stack{ NONE, 0 } );
            many = 0;
        };
        for ( uint32_t i = 0; i < left; ) {
            if ( !carries( whose, s, _gift[i] ) ) {
                ++i;
                continue;
            }
            const Gift g = _gift[i];
            _gift[i] = _gift[--left];
            _gift[left] = _gift[--_gifts]; /* those that were handed over are behind */
            if ( ( g.of & OF_ALL ) == OF_HERO )
                counts( g.of & OF_WHO );
            if ( heir >= 0 ) {
                hand( g.relic, static_cast<uint16_t>( heir ) );
                told.what[many++] = { g.relic, 1 };
                if ( many == per )
                    tells();
            }
        }
        tells();
    }

    void World::allots( const Say & s, const int answer )
    {
        const int n = s.layout == Say::BOOTY ? std::clamp<int>( s.of[Say::ALLOTTED], 0, 5 ) : 0;
        for ( int i = 0; i < n && answer > 0; ++i ) {
            const int which = ( answer - 1 ) >> ( 3 * i ) & 7;
            if ( !which || n + which > s.icons )
                continue;
            const uint16_t to = static_cast<uint16_t>( OF_HERO | s.of[n + which - 1] ), relic = static_cast<uint16_t>( s.of[i] );
            for ( uint32_t g = 0; g < _gifts; ++g ) { /* it is with one of the others now */
                bool theirs = false;
                for ( int k = n; k < s.icons; ++k )
                    theirs = theirs || _gift[g].of == static_cast<uint16_t>( OF_HERO | s.of[k] );
                if ( _gift[g].relic != relic || !theirs || _gift[g].of == to )
                    continue;
                uint8_t from = 1, last = 0;
                bool worn = false;
                if ( places( relic, from, last ) )
                    for ( int at = from; at <= last && !worn; ++at )
                        worn = puts( g, to, static_cast<uint8_t>( at ) );
                if ( !worn )
                    puts( g, to, SACK );
                break;
            }
        }
    }

    /* ---- at the start ---- */
    bool World::laden()
    {
        for ( uint32_t i = 0; i < _map->loads; ++i ) {
            const Gift & l = _map->load[i];
            const int is = l.relic & ( A_SCROLL | A_PARCHMENT ) ? l.relic : relicNumbered( l.relic, 0 );
            if ( is < 0 || ( is & 0xFF ) >= ( l.relic & ( A_SCROLL | A_PARCHMENT ) ? _spells : 256 ) || l.of == OF_HERO )
                continue;
            if ( !more( _gift, _gifts, Gift{ l.of, static_cast<uint16_t>( is ), SACK, 0 } ) ) {
                lastError = "no memory for the artifacts";
                return false;
            }
            if ( ( l.of & OF_ALL ) == OF_HERO && l.at != SACK )
                puts( _gifts - 1, l.of, l.at );
        }
        for ( uint32_t i = 0; i < _map->heroes; ++i )
            if ( _deeds[i].worn )
                _deeds[i].points = static_cast<int16_t>( mostPoints( static_cast<int>( i ) ) );
        return true;
    }

    /* the grail comes to the town: it is housed there */
    int World::brings( const int town ) const
    {
        const Town & t = _town[town];
        const int gate = guests( town ) ? -1 : gateOf( town );
        const uint32_t word = Store::hash( "grail", 5 );
        for ( uint32_t i = 0; i < _gifts; ++i )
            if ( const Gift & g = _gift[i]; g.relic < _relics && _relic[g.relic].word == word && ( carries( static_cast<uint16_t>( OF_TOWN | town ), t.stack, g ) || ( gate >= 0 && carries( static_cast<uint16_t>( gate ), _army[gate].stack, g ) ) ) )
                return static_cast<int>( i );
        return -1;
    }
    void World::houses( const int town )
    {
        const int i = brings( town );
        if ( i < 0 || _town[town].built >> GRAIL & 1 )
            return;
        const uint16_t of = _gift[i].of;
        _town[town].built |= uint64_t{ 1 } << GRAIL;
        _gift[i] = _gift[--_gifts];
        if ( ( of & OF_ALL ) == OF_HERO )
            counts( of & OF_WHO );
        ++changes;
    }
}
