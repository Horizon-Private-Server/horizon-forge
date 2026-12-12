/***************************************************
 * FILENAME :    classes.c
 *
 * DESCRIPTION :
 *      Class definitions, compact grid access and definition validation.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/utils.h>

#include "bank/bank.h"
#include "classes/classes.h"
#include "game.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
// offsets from the free center; positive y points down
#define CLASS_DEF_IDX(x, y) (RAIDS_CLASS_GRID_CENTER_INDEX + (y) * RAIDS_CLASS_GRID_SIZE + (x))

// store multipliers in quarter increments (0.25x)
#define CLASS_DEF_MULT(multiplier) ((u8)((multiplier) * 4))

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
int classesDefinitionsValid = 0;

//--------------------------------------------------------------------------
// class catalog
//--------------------------------------------------------------------------
static char* const classDisplayNames[RAIDS_MAX_CLASSES][RAIDS_CLASS_DISPLAY_TIERS] = {
  [RAIDS_CLASS_SHARPSHOOTER] = { "Gunner", "Marksman", "Sharpshooter" },
  [RAIDS_CLASS_DEMOLITIONIST] = { "Bomber", "Grenadier", "Demolitionist" },
  [RAIDS_CLASS_JUGGERNAUT] = { "Brawler", "Berserker", "Juggernaut" },
  [RAIDS_CLASS_INFILTRATOR] = { "Scout", "Ranger", "Infiltrator" },
  [RAIDS_CLASS_FIELD_MEDIC] = { "Support", "Combat Medic", "Field Medic" },
};

// starter lattice: crossings every five cells allow cardinal routes and loops
// repeat stat cells farther out; weapon rarity and binary unlock cells remain 1x
static const RaidsClassDef_t classDefinitions[RAIDS_MAX_CLASSES] = {
  [RAIDS_CLASS_SHARPSHOOTER] = {
    .ClassType = RAIDS_CLASS_SHARPSHOOTER,
    .Name = "Sharpshooter",
    .WeaponMaxRarities = { RAIDS_ITEM_RARITY_UNCOMMON, -1, RAIDS_ITEM_RARITY_RARE, RAIDS_ITEM_RARITY_UNCOMMON, -1, -1, -1, -1 },
    .RequiredHeroLevel = 0,
    .Skills = {
      // row -10
      [CLASS_DEF_IDX(-10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_DEADEYE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_DEADEYE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_DEADEYE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -9
      [CLASS_DEF_IDX(-10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -9)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row -8
      [CLASS_DEF_IDX(-10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -8)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -7
      [CLASS_DEF_IDX(-10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -6
      [CLASS_DEF_IDX(-10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -5
      [CLASS_DEF_IDX(-10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -4
      [CLASS_DEF_IDX(-10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -3
      [CLASS_DEF_IDX(-10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -2
      [CLASS_DEF_IDX(-10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -1
      [CLASS_DEF_IDX(-10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +0
      [CLASS_DEF_IDX(-10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +1
      [CLASS_DEF_IDX(-10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row +2
      [CLASS_DEF_IDX(-10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +3
      [CLASS_DEF_IDX(-10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +4
      [CLASS_DEF_IDX(-10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +5
      [CLASS_DEF_IDX(-10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +6
      [CLASS_DEF_IDX(-10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +7
      [CLASS_DEF_IDX(-10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +8
      [CLASS_DEF_IDX(-10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 8)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +9
      [CLASS_DEF_IDX(-10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 9)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +10
      [CLASS_DEF_IDX(-10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

    },
  },
  [RAIDS_CLASS_DEMOLITIONIST] = {
    .ClassType = RAIDS_CLASS_DEMOLITIONIST,
    .Name = "Demolitionist",
    .WeaponMaxRarities = { -1, RAIDS_ITEM_RARITY_RARE, RAIDS_ITEM_RARITY_UNCOMMON, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1, -1 },
    .RequiredHeroLevel = 0,
    .Skills = {
      // row -10
      [CLASS_DEF_IDX(-10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_CLUSTER_BOMBS, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_CLUSTER_BOMBS, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_VISIBOMB, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_B6_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -9
      [CLASS_DEF_IDX(-10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -9)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -8
      [CLASS_DEF_IDX(-10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -8)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -7
      [CLASS_DEF_IDX(-10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -6
      [CLASS_DEF_IDX(-10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row -5
      [CLASS_DEF_IDX(-10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_B6_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -4
      [CLASS_DEF_IDX(-10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -3
      [CLASS_DEF_IDX(-10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -2
      [CLASS_DEF_IDX(-10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -1
      [CLASS_DEF_IDX(-10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +0
      [CLASS_DEF_IDX(-10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_B6_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +1
      [CLASS_DEF_IDX(-10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +2
      [CLASS_DEF_IDX(-10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +3
      [CLASS_DEF_IDX(-10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +4
      [CLASS_DEF_IDX(-10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +5
      [CLASS_DEF_IDX(-10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 5)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row +6
      [CLASS_DEF_IDX(-10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +7
      [CLASS_DEF_IDX(-10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +8
      [CLASS_DEF_IDX(-10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 8)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +9
      [CLASS_DEF_IDX(-10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 9)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +10
      [CLASS_DEF_IDX(-10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 10)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

    },
  },
  [RAIDS_CLASS_JUGGERNAUT] = {
    .ClassType = RAIDS_CLASS_JUGGERNAUT,
    .Name = "Juggernaut",
    .WeaponMaxRarities = { -1, RAIDS_ITEM_RARITY_UNCOMMON, -1, -1, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1 },
    .RequiredHeroLevel = 0,
    .Skills = {
      // row -10
      [CLASS_DEF_IDX(-10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -9
      [CLASS_DEF_IDX(-10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -9)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row -8
      [CLASS_DEF_IDX(-10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -8)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_BLOOD_FRENZY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -7
      [CLASS_DEF_IDX(-10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_BLOOD_FRENZY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -6
      [CLASS_DEF_IDX(-10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_BLOOD_FRENZY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -5
      [CLASS_DEF_IDX(-10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_FLINCH_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_FLINCH_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_FLINCH_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_FLINCH_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_SECOND_WIND, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_SECOND_WIND, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_SECOND_WIND, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -4
      [CLASS_DEF_IDX(-10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -3
      [CLASS_DEF_IDX(-10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_IRONCLAD, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -2
      [CLASS_DEF_IDX(-10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_IRONCLAD, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -1
      [CLASS_DEF_IDX(-10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_IRONCLAD, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +0
      [CLASS_DEF_IDX(-10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +1
      [CLASS_DEF_IDX(-10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +2
      [CLASS_DEF_IDX(-10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row +3
      [CLASS_DEF_IDX(-10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +4
      [CLASS_DEF_IDX(-10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +5
      [CLASS_DEF_IDX(-10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +6
      [CLASS_DEF_IDX(-10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +7
      [CLASS_DEF_IDX(-10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +8
      [CLASS_DEF_IDX(-10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 8)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +9
      [CLASS_DEF_IDX(-10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 9)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +10
      [CLASS_DEF_IDX(-10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

    },
  },
  [RAIDS_CLASS_INFILTRATOR] = {
    .ClassType = RAIDS_CLASS_INFILTRATOR,
    .Name = "Infiltrator",
    .WeaponMaxRarities = { RAIDS_ITEM_RARITY_RARE, -1, RAIDS_ITEM_RARITY_RARE, -1, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1 },
    .RequiredHeroLevel = 80,
    .Skills = {
      // row -10
      [CLASS_DEF_IDX(-10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_HOVERBOOTS, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_HOVERBOOTS, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_HOVERBOOTS, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -10)] = { .SkillId = RAIDS_CLASS_SKILL_STEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_STEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_WALL_WALKING, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_WALL_WALKING, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_WALL_WALKING, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row -9
      [CLASS_DEF_IDX(-10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -9)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -8
      [CLASS_DEF_IDX(-10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -8)] = { .SkillId = RAIDS_CLASS_SKILL_STEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -7
      [CLASS_DEF_IDX(-10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -6
      [CLASS_DEF_IDX(-10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -5
      [CLASS_DEF_IDX(-10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EXTRA_JUMPS, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EXTRA_JUMPS, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -4
      [CLASS_DEF_IDX(-10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -3
      [CLASS_DEF_IDX(-10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row -2
      [CLASS_DEF_IDX(-10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -1
      [CLASS_DEF_IDX(-10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +0
      [CLASS_DEF_IDX(-10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +1
      [CLASS_DEF_IDX(-10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +2
      [CLASS_DEF_IDX(-10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +3
      [CLASS_DEF_IDX(-10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +4
      [CLASS_DEF_IDX(-10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row +5
      [CLASS_DEF_IDX(-10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +6
      [CLASS_DEF_IDX(-10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +7
      [CLASS_DEF_IDX(-10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +8
      [CLASS_DEF_IDX(-10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 8)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +9
      [CLASS_DEF_IDX(-10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(0, 9)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +10
      [CLASS_DEF_IDX(-10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(0, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

    },
  },
  [RAIDS_CLASS_FIELD_MEDIC] = {
    .ClassType = RAIDS_CLASS_FIELD_MEDIC,
    .Name = "Field Medic",
    .WeaponMaxRarities = { -1, -1, -1, RAIDS_ITEM_RARITY_RARE, RAIDS_ITEM_RARITY_RARE, -1, -1, RAIDS_ITEM_RARITY_RARE },
    .RequiredHeroLevel = 40,
    .Skills = {
      // row -10
      [CLASS_DEF_IDX(-10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_COMBAT_MEDIC, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_COMBAT_MEDIC, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_COMBAT_MEDIC, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(1, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(2, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(3, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -10)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, -10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, -10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, -10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(9, -10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row -9
      [CLASS_DEF_IDX(-10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -9)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, -9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -8
      [CLASS_DEF_IDX(-10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(0, -8)] = { .SkillId = RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -8)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -7
      [CLASS_DEF_IDX(-10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -7)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row -6
      [CLASS_DEF_IDX(-10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, -6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -5
      [CLASS_DEF_IDX(-10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_FIELD, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(3, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_FIELD, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, -5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_FIELD, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, -5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, -5)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(9, -5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -4
      [CLASS_DEF_IDX(-10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_HEALING_FIELD, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(0, -4)] = { .SkillId = RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -4)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row -3
      [CLASS_DEF_IDX(-10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_HEALING_FIELD, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(0, -3)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row -2
      [CLASS_DEF_IDX(-10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_HEALING_FIELD, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row -1
      [CLASS_DEF_IDX(-10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, -1)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row +0
      [CLASS_DEF_IDX(-10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(4, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 0)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(9, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +1
      [CLASS_DEF_IDX(-10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +2
      [CLASS_DEF_IDX(-10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 2)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row +3
      [CLASS_DEF_IDX(-10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 3)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 3)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +4
      [CLASS_DEF_IDX(-10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 4)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(5, 4)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 4)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +5
      [CLASS_DEF_IDX(-10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(1, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(2, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(3, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 5)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(6, 5)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 5)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(8, 5)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(9, 5)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 5)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row +6
      [CLASS_DEF_IDX(-10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 6)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, 6)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +7
      [CLASS_DEF_IDX(-10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(0, 7)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 7)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 7)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

      // row +8
      [CLASS_DEF_IDX(-10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(0, 8)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 8)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(10, 8)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },

      // row +9
      [CLASS_DEF_IDX(-10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(5, 9)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(10, 9)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },

      // row +10
      [CLASS_DEF_IDX(-10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(-7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(-4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(-1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(0, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(1, 10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(2, 10)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(3, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(4, 10)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = CLASS_DEF_MULT(3.0) },
      [CLASS_DEF_IDX(5, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(6, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(7, 10)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(8, 10)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },
      [CLASS_DEF_IDX(9, 10)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = CLASS_DEF_MULT(2.0) },
      [CLASS_DEF_IDX(10, 10)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = CLASS_DEF_MULT(1.0) },

    },
  },
};

//--------------------------------------------------------------------------
// grid access
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
float classesGetSkillMultiplier(const RaidsClassSkillDef_t* skill)
{
  return skill ? skill->MultiplierQuarters * 0.25f : 0;
}

//--------------------------------------------------------------------------
int classesGridIsAdjacent(int cellIndex, int otherIndex)
{
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  if (otherIndex < 0 || otherIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  int dx = cellIndex % RAIDS_CLASS_GRID_SIZE - otherIndex % RAIDS_CLASS_GRID_SIZE;
  int dy = cellIndex / RAIDS_CLASS_GRID_SIZE - otherIndex / RAIDS_CLASS_GRID_SIZE;
  return dx * dx + dy * dy == 1;
}

//--------------------------------------------------------------------------
int classesGridGetNeighbors(int cellIndex, u16* neighbors)
{
  if (!neighbors) return 0;
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  int count = 0;
  if (cellIndex % RAIDS_CLASS_GRID_SIZE > 0) neighbors[count++] = cellIndex - 1;
  if (cellIndex % RAIDS_CLASS_GRID_SIZE < RAIDS_CLASS_GRID_SIZE - 1) neighbors[count++] = cellIndex + 1;
  if (cellIndex >= RAIDS_CLASS_GRID_SIZE) neighbors[count++] = cellIndex - RAIDS_CLASS_GRID_SIZE;
  if (cellIndex < RAIDS_MAX_CLASS_SKILLS - RAIDS_CLASS_GRID_SIZE) neighbors[count++] = cellIndex + RAIDS_CLASS_GRID_SIZE;
  return count;
}

//--------------------------------------------------------------------------
int classesGridIsPurchased(const u8* purchased, int cellIndex)
{
  if (!purchased) return 0;
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  if (cellIndex == RAIDS_CLASS_GRID_CENTER_INDEX) return 0;
  return (purchased[cellIndex / 8] >> (cellIndex % 8)) & 1;
}

//--------------------------------------------------------------------------
void classesGridSetPurchased(u8* purchased, int cellIndex)
{
  if (!purchased) return;
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return;
  if (cellIndex == RAIDS_CLASS_GRID_CENTER_INDEX) return;
  purchased[cellIndex / 8] |= 1 << (cellIndex % 8);
}

//--------------------------------------------------------------------------
int classesGridCountPurchased(const u8* purchased)
{
  int count = 0;
  int i;
  for (i = 0; i < RAIDS_MAX_CLASS_SKILLS; ++i) count += classesGridIsPurchased(purchased, i);
  return count;
}

//--------------------------------------------------------------------------
void classesGridGetConnected(const RaidsClassDef_t* def, const u8* purchased, u8* connected)
{
  if (!connected) return;
  memset(connected, 0, RAIDS_CLASS_GRID_BYTES);
  if (!def || !purchased) return;

  // seed only from the free center so disconnected islands cannot activate themselves
  u16 queue[RAIDS_MAX_CLASS_SKILLS];
  int first = 0;
  int last = 0;
  queue[last++] = RAIDS_CLASS_GRID_CENTER_INDEX;
  while (first < last) {
    u16 neighbors[4];
    int count = classesGridGetNeighbors(queue[first++], neighbors);
    int i;
    for (i = 0; i < count; ++i) {
      int cellIndex = neighbors[i];
      if (!def->Skills[cellIndex].SkillId || !classesGridIsPurchased(purchased, cellIndex)) continue;
      if (classesGridIsPurchased(connected, cellIndex)) continue;
      classesGridSetPurchased(connected, cellIndex);
      queue[last++] = cellIndex;
    }
  }
}

//--------------------------------------------------------------------------
int classesGridHasAccess(const RaidsClassDef_t* def, const u8* connected, int cellIndex)
{
  if (!def) return 0;
  if (cellIndex < 0 || cellIndex >= RAIDS_MAX_CLASS_SKILLS) return 0;
  if (!def->Skills[cellIndex].SkillId || cellIndex == RAIDS_CLASS_GRID_CENTER_INDEX) return 0;
  u16 neighbors[4];
  int count = classesGridGetNeighbors(cellIndex, neighbors);
  int i;
  for (i = 0; i < count; ++i) {
    if (neighbors[i] == RAIDS_CLASS_GRID_CENTER_INDEX || classesGridIsPurchased(connected, neighbors[i])) return 1;
  }
  return 0;
}

//--------------------------------------------------------------------------
// definition validation
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int classesValidateDefinitions(void)
{
  int count = COUNT_OF(classDefinitions);
  if (count != RAIDS_MAX_CLASSES) return 0;
  int i, j;
  int hasDefault = 0;
  for (i = 0; i < count; ++i) {
    const RaidsClassDef_t* def = &classDefinitions[i];
    if (def->ClassType < 0 || def->ClassType >= RAIDS_MAX_CLASSES) return 0;
    if (!def->Name || !def->Name[0]) return 0;
    if (strlen(def->Name) > 31) return 0;
    for (j = 0; j < RAIDS_CLASS_DISPLAY_TIERS; ++j) {
      char* name = classDisplayNames[i][j];
      if (!name || !name[0] || strlen(name) > 31) return 0;
    }
    if (strcmp(def->Name, classDisplayNames[i][RAIDS_CLASS_DISPLAY_TIERS - 1])) return 0;
    if (def->ClassType != i) return 0;
    if (def->RequiredHeroLevel > LEVELUP_MAX_PLAYER_LEVEL + 1) return 0;
    for (j = 0; j < i; ++j) {
      if (classDefinitions[j].ClassType == def->ClassType || !strcmp(classDefinitions[j].Name, def->Name)) return 0;
    }
    for (j = 0; j < 8; ++j) {
      if (def->WeaponMaxRarities[j] < -1 || def->WeaponMaxRarities[j] >= RAIDS_ITEM_RARITY_COUNT) return 0;
    }
    if (def->ClassType == RAIDS_CLASS_SHARPSHOOTER) {
      if (def->RequiredHeroLevel) return 0;
      hasDefault = 1;
    }

    for (j = 0; j < RAIDS_MAX_CLASS_SKILLS; ++j) {
      const RaidsClassSkillDef_t* skill = &def->Skills[j];
      if (!skill->SkillId) {
        if (skill->MultiplierQuarters) return 0;
        continue;
      }
      if (!skillsIsValid(skill->SkillId) || !skill->MultiplierQuarters || j == RAIDS_CLASS_GRID_CENTER_INDEX) return 0;
      if (skillsIsUnlock(skill->SkillId) && skill->MultiplierQuarters != 4) return 0;
    }

    // validate the shortest cardinal route to every occupied cell
    u16 distances[RAIDS_MAX_CLASS_SKILLS];
    u16 queue[RAIDS_MAX_CLASS_SKILLS];
    memset(distances, 0xFF, sizeof(distances));
    distances[RAIDS_CLASS_GRID_CENTER_INDEX] = 0;
    int first = 0;
    int last = 0;
    queue[last++] = RAIDS_CLASS_GRID_CENTER_INDEX;
    while (first < last) {
      int cellIndex = queue[first++];
      u16 neighbors[4];
      int neighborsCount = classesGridGetNeighbors(cellIndex, neighbors);
      for (j = 0; j < neighborsCount; ++j) {
        int next = neighbors[j];
        if (!def->Skills[next].SkillId || distances[next] != 0xFFFF) continue;
        distances[next] = distances[cellIndex] + 1;
        queue[last++] = next;
      }
    }
    for (j = 0; j < RAIDS_MAX_CLASS_SKILLS; ++j) {
      if (def->Skills[j].SkillId && distances[j] > RAIDS_CLASS_MAX_LEVEL) return 0;
    }
  }

  return hasDefault;
}

//--------------------------------------------------------------------------
// definition lookup
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
const RaidsClassDef_t* classesGetDefinitionByIdx(int idx)
{
  if (!classesDefinitionsValid) return NULL;
  if (idx < 0 || idx >= COUNT_OF(classDefinitions)) return NULL;
  return &classDefinitions[idx];
}

//--------------------------------------------------------------------------
const RaidsClassDef_t* classesGetDefinition(int classType)
{
  if (!classesDefinitionsValid) return NULL;
  int i;
  for (i = 0; i < COUNT_OF(classDefinitions); ++i) {
    if (classDefinitions[i].ClassType == classType) return &classDefinitions[i];
  }
  return NULL;
}

//--------------------------------------------------------------------------
char* classesGetName(int classType, int level)
{
  if (!classesGetDefinition(classType)) return "Unknown";
  if (level < 0 || level > RAIDS_CLASS_MAX_LEVEL) return "Unknown";
  int tier = level > 0 ? (level - 1) / RAIDS_CLASS_LEVELS_PER_TIER : 0;
  return classDisplayNames[classType][tier];
}

//--------------------------------------------------------------------------
// lifecycle
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void classesInit(void)
{
  classesDefinitionsValid = classesValidateDefinitions();
  if (!classesDefinitionsValid) DPRINTF("Invalid class definitions\n");
}
