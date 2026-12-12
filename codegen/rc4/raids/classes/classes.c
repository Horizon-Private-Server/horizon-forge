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

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
// offsets from the free center; positive y points down
#define CLASS_DEF_IDX(x, y) (RAIDS_CLASS_GRID_CENTER_INDEX + (y) * RAIDS_CLASS_GRID_SIZE + (x))

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
int classesDefinitionsValid = 0;

//--------------------------------------------------------------------------
// class catalog
//--------------------------------------------------------------------------
// preserve progression order for class selection; entries carry their stable class ids
static const RaidsClassDef_t classDefinitions[] = {
  {
    .ClassType = RAIDS_CLASS_GUNNER,
    .Tier = 1,
    .Name = "Gunner",
    .ExperienceCurveMultiplier = 1.0f,
    .WeaponMaxRarities = { RAIDS_ITEM_RARITY_UNCOMMON, -1, -1, -1, -1, -1, -1, -1 },
    .Skills = {
      // vipers: speed mods, area mods, projectile speed, then rarity
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY, .MultiplierQuarters = 4 },

      // fusion: damage, critical chance, then weapon access and rarity
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY, .MultiplierQuarters = 4 },

      // ammo: drops and capacity branch into pickup efficiency or Holoshield access
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_BOMBER,
    .Tier = 1,
    .Name = "Bomber",
    .ExperienceCurveMultiplier = 1.0f,
    .WeaponMaxRarities = { -1, -1, -1, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1, -1 },
    .Skills = {
      // b6: impact mods, area mods, projectile speed, then rarity
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_B6_MAX_RARITY, .MultiplierQuarters = 4 },

      // arbiter: damage, blast reach, then weapon access and rarity
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = 4 },

      // ammo: drops, capacity, then pickup efficiency
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_BRAWLER,
    .Tier = 1,
    .Name = "Brawler",
    .ExperienceCurveMultiplier = 1.0f,
    .WeaponMaxRarities = { -1, -1, -1, -1, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1 },
    .Skills = {
      // flail: damage, area mods, critical chance, then rarity
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = 4 },

      // wrench: nanoleech mods, movement, then wrench damage
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = 4 },

      // ammo: drops and capacity branch into Magma Cannon, pickup efficiency, or Holoshield access
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(3, 0)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_MARKSMAN,
    .Tier = 2,
    .Name = "Marksman",
    .ExperienceCurveMultiplier = 2.0f,
    .WeaponMaxRarities = { RAIDS_ITEM_RARITY_RARE, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1, -1, -1, -1 },
    .UnlockRulesCount = 1,
    .UnlockRules = { { RAIDS_CLASS_GUNNER, 10 } },
    .Skills = {
      // vipers: speed mods, area mods, projectile speed, then rarity
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY, .MultiplierQuarters = 4 },

      // fusion: damage, range, critical chance, then rarity
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-2, -2)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY, .MultiplierQuarters = 4 },

      // ammo: drops, capacity, then pickup efficiency
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_GRENADIER,
    .Tier = 2,
    .Name = "Grenadier",
    .ExperienceCurveMultiplier = 2.0f,
    .WeaponMaxRarities = { -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1, -1, RAIDS_ITEM_RARITY_RARE, -1, -1 },
    .UnlockRulesCount = 1,
    .UnlockRules = { { RAIDS_CLASS_BOMBER, 10 } },
    .Skills = {
      // b6: impact mods, area mods, projectile speed, rarity, then cluster bombs
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_B6_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_CLUSTER_BOMBS, .MultiplierQuarters = 4 },

      // arbiter: damage and blast reach branch into rocket guidance or vehicles
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, -2)] = { .SkillId = RAIDS_CLASS_SKILL_VISIBOMB, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, -2)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = 4 },

      // ammo: drops, capacity, then pickup efficiency
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_MELEE,
    .Tier = 2,
    .Name = "Berserker",
    .ExperienceCurveMultiplier = 2.0f,
    .WeaponMaxRarities = { -1, RAIDS_ITEM_RARITY_UNCOMMON, -1, -1, -1, -1, RAIDS_ITEM_RARITY_RARE, -1 },
    .UnlockRulesCount = 1,
    .UnlockRules = { { RAIDS_CLASS_BRAWLER, 10 } },
    .Skills = {
      // flail: damage and close-range damage branch into rarity or smash protection
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH, .MultiplierQuarters = 4 },

      // wrench: health, nanoleech mods, movement, then wrench damage
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, -2)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = 8 },

      // ammo: drops, capacity, then branch into Magma Cannon or pickup efficiency
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_BLOOD_FRENZY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_SCOUT,
    .Tier = 2,
    .Name = "Scout",
    .ExperienceCurveMultiplier = 2.0f,
    .WeaponMaxRarities = { RAIDS_ITEM_RARITY_RARE, -1, -1, -1, -1, -1, RAIDS_ITEM_RARITY_UNCOMMON, -1 },
    .UnlockRulesCount = 2,
    .UnlockRules = { { RAIDS_CLASS_GUNNER, 5 }, { RAIDS_CLASS_BRAWLER, 5 } },
    .Skills = {
      // flail: movement and chargeboots branch into rarity or concealment
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = 6 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_STEALTH, .MultiplierQuarters = 4 },

      // vipers: extra jumps, airborne damage, then rarity
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EXTRA_JUMPS, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY, .MultiplierQuarters = 4 },

      // ammo: drops, capacity, then pickup efficiency
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_SUPPORT,
    .Tier = 2,
    .Name = "Support",
    .ExperienceCurveMultiplier = 2.0f,
    .WeaponMaxRarities = { -1, -1, -1, -1, RAIDS_ITEM_RARITY_RARE, -1, -1, RAIDS_ITEM_RARITY_RARE },
    .UnlockRulesCount = 2,
    .UnlockRules = { { RAIDS_CLASS_BOMBER, 5 }, { RAIDS_CLASS_GUNNER, 5 } },
    .Skills = {
      // mines: impact mods, area mods, blast reach, then rarity
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY, .MultiplierQuarters = 4 },

      // shields: health, damage immunity, then Holoshield rarity
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY, .MultiplierQuarters = 4 },

      // ammo: drops and capacity branch into pickup efficiency or team resupply
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_FIELD, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_SHARPSHOOTER,
    .Tier = 3,
    .Name = "Sharpshooter",
    .ExperienceCurveMultiplier = 3.0f,
    .WeaponMaxRarities = { RAIDS_ITEM_RARITY_RARE, -1, RAIDS_ITEM_RARITY_RARE, RAIDS_ITEM_RARITY_LEGENDARY, -1, -1, -1, -1 },
    .UnlockRulesCount = 1,
    .UnlockRules = { { RAIDS_CLASS_MARKSMAN, 10 } },
    .Skills = {
      // vipers: speed mods, area mods, projectile speed, then rarity
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_SPEED, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY, .MultiplierQuarters = 4 },

      // fusion: damage, range, critical chance, rarity, then Deadeye
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = 12 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_CRITICAL_CHANCE, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-2, -2)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_DEADEYE, .MultiplierQuarters = 4 },

      // ammo: drops and capacity branch into pickup efficiency or Arbiter rarity
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = 4 },

      // survival
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = 8 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_DEMOLITIONIST,
    .Tier = 3,
    .Name = "Demolitionist",
    .ExperienceCurveMultiplier = 3.0f,
    .WeaponMaxRarities = { -1, RAIDS_ITEM_RARITY_RARE, RAIDS_ITEM_RARITY_LEGENDARY, -1, -1, RAIDS_ITEM_RARITY_LEGENDARY, -1, -1 },
    .UnlockRulesCount = 1,
    .UnlockRules = { { RAIDS_CLASS_GRENADIER, 10 } },
    .Skills = {
      // b6: impact mods, area mods, projectile speed, rarity, then two cluster bombs
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, -2)] = { .SkillId = RAIDS_CLASS_SKILL_B6_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_CLUSTER_BOMBS, .MultiplierQuarters = 4 },

      // arbiter: damage and blast reach branch into rocket guidance or vehicles
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = 12 },
      [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, -2)] = { .SkillId = RAIDS_CLASS_SKILL_VISIBOMB, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_DAMAGE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_VEHICLE_HEALTH, .MultiplierQuarters = 4 },

      // ammo: capacity branches into Magma rarity or efficient supplies leading to health
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(1, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_JUGGERNAUT,
    .Tier = 3,
    .Name = "Juggernaut",
    .ExperienceCurveMultiplier = 3.0f,
    .WeaponMaxRarities = { -1, RAIDS_ITEM_RARITY_LEGENDARY, -1, -1, -1, -1, RAIDS_ITEM_RARITY_LEGENDARY, -1 },
    .UnlockRulesCount = 1,
    .UnlockRules = { { RAIDS_CLASS_MELEE, 10 } },
    .Skills = {
      // flail: damage and close-range damage branch into rarity or flinch immunity
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_FLINCH_IMMUNITY, .MultiplierQuarters = 4 },

      // wrench: health, nanoleech, movement, wrench damage, then low-health kill healing
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = 12 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, -2)] = { .SkillId = RAIDS_CLASS_SKILL_WRENCH_DAMAGE, .MultiplierQuarters = 12 },
      [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_SECOND_WIND, .MultiplierQuarters = 4 },

      // ammo: drops and capacity branch into Magma rarity or pickup efficiency
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_BLOOD_FRENZY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, -1)] = { .SkillId = RAIDS_CLASS_SKILL_IRONCLAD, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_INFILTRATOR,
    .Tier = 3,
    .Name = "Infiltrator",
    .ExperienceCurveMultiplier = 3.0f,
    .WeaponMaxRarities = { RAIDS_ITEM_RARITY_LEGENDARY, -1, RAIDS_ITEM_RARITY_RARE, -1, -1, -1, RAIDS_ITEM_RARITY_RARE, -1 },
    .UnlockRulesCount = 1,
    .UnlockRules = { { RAIDS_CLASS_SCOUT, 10 } },
    .Skills = {
      // flail: movement, chargeboot length, then rarity
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_MOVEMENT_SPEED, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH, .MultiplierQuarters = 12 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY, .MultiplierQuarters = 4 },

      // vipers: jumps and hovering branch into wall walking and rarity or airborne damage
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EXTRA_JUMPS, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_HOVERBOOTS, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_WALL_WALKING, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_VIPER_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_AIR_SUPERIORITY, .MultiplierQuarters = 8 },

      // ammo: drops and capacity branch into pickup efficiency or Arbiter rarity
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY, .MultiplierQuarters = 4 },

      // recon: health, concealment, then gold bolt detection
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_STEALTH, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR, .MultiplierQuarters = 4 },
    },
  },
  {
    .ClassType = RAIDS_CLASS_FIELD_MEDIC,
    .Tier = 3,
    .Name = "Field Medic",
    .ExperienceCurveMultiplier = 3.0f,
    .WeaponMaxRarities = { -1, -1, -1, RAIDS_ITEM_RARITY_RARE, RAIDS_ITEM_RARITY_LEGENDARY, -1, -1, RAIDS_ITEM_RARITY_LEGENDARY },
    .UnlockRulesCount = 1,
    .UnlockRules = { { RAIDS_CLASS_SUPPORT, 10 } },
    .Skills = {
      // mines: impact mods, area mods, blast reach, then rarity
      [CLASS_DEF_IDX(0, 1)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, 2)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AREA, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-1, 2)] = { .SkillId = RAIDS_CLASS_SKILL_BLAST_REACH, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, 2)] = { .SkillId = RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY, .MultiplierQuarters = 4 },

      // defense: health and immunity branch into Holoshield rarity or team healing
      [CLASS_DEF_IDX(0, -1)] = { .SkillId = RAIDS_CLASS_SKILL_MAX_HEALTH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(0, -2)] = { .SkillId = RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(1, -2)] = { .SkillId = RAIDS_CLASS_SKILL_HEALING_FIELD, .MultiplierQuarters = 12 },

      // fusion: nanoleech, rarity, then direct-hit teammate healing
      [CLASS_DEF_IDX(-1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(-2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_FUSION_MAX_RARITY, .MultiplierQuarters = 4 },
      [CLASS_DEF_IDX(-2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_COMBAT_MEDIC, .MultiplierQuarters = 4 },

      // ammo: drops and capacity branch into pickup efficiency or team resupply
      [CLASS_DEF_IDX(1, 0)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE, .MultiplierQuarters = 12 },
      [CLASS_DEF_IDX(2, 0)] = { .SkillId = RAIDS_CLASS_SKILL_ALPHA_AMMO, .MultiplierQuarters = 8 },
      [CLASS_DEF_IDX(2, 1)] = { .SkillId = RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES, .MultiplierQuarters = 12 },
      [CLASS_DEF_IDX(2, -1)] = { .SkillId = RAIDS_CLASS_SKILL_AMMO_FIELD, .MultiplierQuarters = 8 },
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
  if (count <= 0 || count > RAIDS_MAX_CLASSES) return 0;
  int i, j, k, pass;
  int hasDefault = 0;
  for (i = 0; i < count; ++i) {
    const RaidsClassDef_t* def = &classDefinitions[i];
    if (def->ClassType < 0 || def->ClassType >= RAIDS_MAX_CLASSES) return 0;
    if (def->Tier < 1 || def->Tier > 3) return 0;
    if (!def->Name || !def->Name[0]) return 0;
    if (strlen(def->Name) > 31) return 0;
    if (!(def->ExperienceCurveMultiplier > 0)) return 0;
    if (def->UnlockRulesCount < 0 || def->UnlockRulesCount > RAIDS_MAX_CLASS_UNLOCK_RULES) return 0;
    for (j = 0; j < i; ++j) {
      if (classDefinitions[j].ClassType == def->ClassType || !strcmp(classDefinitions[j].Name, def->Name)) return 0;
    }
    for (j = 0; j < 8; ++j) {
      if (def->WeaponMaxRarities[j] < -1 || def->WeaponMaxRarities[j] >= RAIDS_ITEM_RARITY_COUNT) return 0;
    }
    if (def->ClassType == RAIDS_CLASS_GUNNER) {
      if (def->UnlockRulesCount) return 0;
      hasDefault = 1;
    }
    for (j = 0; j < def->UnlockRulesCount; ++j) {
      const RaidsClassUnlockRule_t* rule = &def->UnlockRules[j];
      if (rule->ClassType == def->ClassType || rule->RequiredLevel < 1 || rule->RequiredLevel > RAIDS_CLASS_MAX_LEVEL) return 0;
      for (k = 0; k < count && classDefinitions[k].ClassType != rule->ClassType; ++k) {}
      if (k == count) return 0;
      for (k = 0; k < j; ++k) if (def->UnlockRules[k].ClassType == rule->ClassType) return 0;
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

  int resolved = 0;
  for (pass = 0; pass < count; ++pass) {
    for (i = 0; i < count; ++i) {
      const RaidsClassDef_t* def = &classDefinitions[i];
      for (j = 0; j < def->UnlockRulesCount; ++j) {
        for (k = 0; k < count; ++k) {
          if (classDefinitions[k].ClassType == def->UnlockRules[j].ClassType) break;
        }
        if (!(resolved & (1 << k))) break;
      }
      if (j == def->UnlockRulesCount) resolved |= 1 << i;
    }
  }
  return hasDefault && resolved == (1 << count) - 1;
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
// lifecycle
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void classesInit(void)
{
  classesDefinitionsValid = classesValidateDefinitions();
  if (!classesDefinitionsValid) DPRINTF("Invalid class definitions\n");
}
