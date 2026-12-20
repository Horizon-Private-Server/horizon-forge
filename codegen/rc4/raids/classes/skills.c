/***************************************************
 * FILENAME :    skills.c
 *
 * DESCRIPTION :
 *      Shared skill definitions, bank access and runtime coordination.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <float.h>

#include <libdl/game.h>
#include <libdl/graphics.h>
#include <libdl/hud.h>
#include <libdl/math.h>
#include <libdl/player.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/weapon.h>
#include <libdl/utils.h>

#include "classes/skills.h"
#include "classes/internal.h"
#include "classes/powerups.h"
#include "classes/visibomb.h"
#include "classes/wallwalk.h"
#include "bank/bank.h"
#include "common.h"
#include "game.h"
#include "menus/menu.h"
#include "utils.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define SKILLS_SUPPLIES_AMMO_BONUS        (0.05f)

//--------------------------------------------------------------------------
// skill ranks and display
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
float skillsGetFactor(enum RaidsClassSkillId skillId, int skillPoints, float multiplier)
{
  if (skillPoints <= 0 || !(multiplier > 0 && multiplier <= FLT_MAX)) return 1.0f;
  switch (skillId)
  {
    case RAIDS_CLASS_SKILL_DAMAGE:
      return 1.0f + 0.25f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_MOVEMENT_SPEED:
      return 1.0f + 0.10f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_HACKING_SPEED:
      return 1.0f + 0.10f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE:
      return 1.0f + 0.5f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE:
      return 1.0f + 0.5f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_VEHICLE_DAMAGE:
      return 1.0f + 0.5f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_VEHICLE_HEALTH:
      return 1.0f + 0.25f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_MAX_HEALTH:
      return 1.0f + 0.25f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED:
      return 1.0f + 2.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_AIR_SUPERIORITY:
      return 1.0f + 0.50f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES:
      return 1.0f + SKILLS_SUPPLIES_AMMO_BONUS * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED:
      return 1.0f + 0.5f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH:
      return 1.0f + 0.25f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_WRENCH_DAMAGE:
      return 1.0f + 0.10f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_BLAST_REACH:
      return maxf(0.0f, 1.0f - 0.25f * skillPoints * multiplier);
    case RAIDS_CLASS_SKILL_STEALTH:
      // reduce vision and proximity detection; retain existing targets and forced aggro
      return maxf(0.5f, 1.0f - 0.20f * skillPoints * multiplier);
    default:
      return 1.0f;
  }
}

//--------------------------------------------------------------------------
float skillsGetHealthPickupFraction(float suppliesFactor)
{
  // keep health scaling independent of the ammo bonus
  float strength = (suppliesFactor - 1.0f) / SKILLS_SUPPLIES_AMMO_BONUS;
  // three ranks heal 50%, 75%, or 100% with tier 1, 2, or 3 supplies
  return minf(1.0f, 0.25f + strength / 12.0f);
}

//--------------------------------------------------------------------------
float skillsGetBonus(enum RaidsClassSkillId skillId, int skillPoints, float multiplier)
{
  if (skillPoints <= 0 || !(multiplier > 0 && multiplier <= FLT_MAX)) return 0.0f;
  switch (skillId)
  {
    case RAIDS_CLASS_SKILL_EXTRA_JUMPS:
    case RAIDS_CLASS_SKILL_ALPHA_AREA:
    case RAIDS_CLASS_SKILL_ALPHA_SPEED:
    case RAIDS_CLASS_SKILL_ALPHA_NANOLEECH:
    case RAIDS_CLASS_SKILL_ALPHA_AMMO:
    case RAIDS_CLASS_SKILL_ALPHA_IMPACT:
    case RAIDS_CLASS_SKILL_ALPHA_JACKPOT:
      return floorf(skillPoints * multiplier);
    case RAIDS_CLASS_SKILL_VIPER_MAX_RARITY:
    case RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY:
    case RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY:
    case RAIDS_CLASS_SKILL_FUSION_MAX_RARITY:
    case RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY:
    case RAIDS_CLASS_SKILL_B6_MAX_RARITY:
    case RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY:
    case RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY:
      return skillPoints;
    case RAIDS_CLASS_SKILL_HEALING_FIELD:
      return 10.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_AMMO_FIELD:
      // fraction of maximum ammo restored per pulse
      return 0.05f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_SHIELD_FIELD:
      // fraction of the recipient's maximum shield restored per pulse
      return 0.05f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_DAMAGE_FIELD:
      return 0.25f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_HACKING_FIELD:
      return 0.10f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE:
      return 2.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_CRITICAL_CHANCE:
      return 5.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_DEADEYE:
      // chance to upgrade a normal crit while stationary with fusion
      return 10.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY:
      return floorf(15.0f * skillPoints * multiplier);
    case RAIDS_CLASS_SKILL_HOVERBOOTS:
      return 1.5f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_WALL_WALKING:
      return 1.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_SECOND_WIND:
      return 15.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_BLOOD_FRENZY:
      return 3.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_IRONCLAD:
      return 3.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_COMBAT_MEDIC:
      return 50.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_CLUSTER_BOMBS:
      // limit clusters to primary b6 explosions
      return minf(2.0f, floorf(skillPoints * multiplier));
    case RAIDS_CLASS_SKILL_FLINCH_IMMUNITY:
    case RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH:
      return minf(100.0f, 25.0f * skillPoints * multiplier);
    case RAIDS_CLASS_SKILL_VISIBOMB:
    case RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR:
    case RAIDS_CLASS_SKILL_HOLOSHIELD_SLOWDOWN:
      return 1.0f;
    case RAIDS_CLASS_SKILL_ENERGY_SHIELD:
    case RAIDS_CLASS_SKILL_FIELD_RADIUS:
      return 10.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_SHIELD_RECHARGE:
      return 25.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_SHIELD_RECOVERY:
      return 1.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_FIELD_RECHARGE:
      return 5.0f * skillPoints * multiplier;
    case RAIDS_CLASS_SKILL_FIELD_DURATION:
      return 1.0f * skillPoints * multiplier;
    default:
      return 0.0f;
  }
}

//--------------------------------------------------------------------------
int skillsIsValid(enum RaidsClassSkillId skillId)
{
  return skillId >= RAIDS_CLASS_SKILL_DAMAGE && skillId < RAIDS_CLASS_SKILL_COUNT;
}

//--------------------------------------------------------------------------
int skillsIsUnlock(enum RaidsClassSkillId skillId)
{
  return skillId == RAIDS_CLASS_SKILL_VISIBOMB
    || skillId == RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR
    || skillId == RAIDS_CLASS_SKILL_HOLOSHIELD_SLOWDOWN;
}

//--------------------------------------------------------------------------
enum RaidsClassSkillId skillsGetWeaponRaritySkillId(int weaponSlot)
{
  const enum RaidsClassSkillId skills[] = {
    RAIDS_CLASS_SKILL_VIPER_MAX_RARITY,
    RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY,
    RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY,
    RAIDS_CLASS_SKILL_FUSION_MAX_RARITY,
    RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY,
    RAIDS_CLASS_SKILL_B6_MAX_RARITY,
    RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY,
    RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY,
  };
  if (weaponSlot < 0 || weaponSlot >= COUNT_OF(skills)) return RAIDS_CLASS_SKILL_NONE;
  return skills[weaponSlot];
}

//--------------------------------------------------------------------------
void skillsFormatRank(enum RaidsClassSkillId skillId, int skillPoints, float multiplier, char* buf, int bufSize)
{
  if (!buf || bufSize <= 0) return;
  if (skillPoints < 0)
    skillPoints = 0;

  float bonus = skillsGetBonus(skillId, skillPoints, multiplier);

  switch (skillId)
  {
    case RAIDS_CLASS_SKILL_EXTRA_JUMPS:
      snprintf(buf, bufSize, "+%d jump%s", (int)bonus, bonus == 1 ? "" : "s");
      break;
    case RAIDS_CLASS_SKILL_VIPER_MAX_RARITY:
    case RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY:
    case RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY:
    case RAIDS_CLASS_SKILL_FUSION_MAX_RARITY:
    case RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY:
    case RAIDS_CLASS_SKILL_B6_MAX_RARITY:
    case RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY:
    case RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY:
      snprintf(buf, bufSize, "+%d rarity step%s", (int)bonus, bonus == 1 ? "" : "s");
      break;
    case RAIDS_CLASS_SKILL_ALPHA_AREA:
    case RAIDS_CLASS_SKILL_ALPHA_SPEED:
    case RAIDS_CLASS_SKILL_ALPHA_NANOLEECH:
    case RAIDS_CLASS_SKILL_ALPHA_AMMO:
    case RAIDS_CLASS_SKILL_ALPHA_IMPACT:
    case RAIDS_CLASS_SKILL_ALPHA_JACKPOT:
      snprintf(buf, bufSize, "+%d mod%s", (int)bonus, bonus == 1 ? "" : "s");
      break;
    case RAIDS_CLASS_SKILL_ENERGY_SHIELD:
      snprintf(buf, bufSize, "+%.4g%% max HP shield", bonus);
      break;
    case RAIDS_CLASS_SKILL_SHIELD_RECHARGE:
      snprintf(buf, bufSize, "+%.4g%% recharge speed", bonus);
      break;
    case RAIDS_CLASS_SKILL_SHIELD_RECOVERY:
      snprintf(buf, bufSize, "-%.4g sec recharge delay", bonus);
      break;
    case RAIDS_CLASS_SKILL_FIELD_RADIUS:
      snprintf(buf, bufSize, "+%.4g%% field radius", bonus);
      break;
    case RAIDS_CLASS_SKILL_FIELD_RECHARGE:
      snprintf(buf, bufSize, "-%.4g%% field cooldown", bonus);
      break;
    case RAIDS_CLASS_SKILL_FIELD_DURATION:
      snprintf(buf, bufSize, "+%.4g sec field duration", bonus);
      break;
    case RAIDS_CLASS_SKILL_HEALING_FIELD:
      snprintf(buf, bufSize, "+%.0f HP/pulse", bonus);
      break;
    case RAIDS_CLASS_SKILL_AMMO_FIELD:
      snprintf(buf, bufSize, "%.1f%% ammo/pulse", 100.0f * bonus);
      break;
    case RAIDS_CLASS_SKILL_SHIELD_FIELD:
      snprintf(buf, bufSize, "%.4g%% shield/pulse", 100.0f * bonus);
      break;
    case RAIDS_CLASS_SKILL_DAMAGE_FIELD:
      snprintf(buf, bufSize, "+%.4g%% team damage", 100.0f * bonus);
      break;
    case RAIDS_CLASS_SKILL_HACKING_FIELD:
      snprintf(buf, bufSize, "+%.4g%% hacking speed", 100.0f * bonus);
      break;
    case RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE:
      snprintf(buf, bufSize, "+%.0f%% drop rate", bonus);
      break;
    case RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES:
    {
      float factor = skillsGetFactor(skillId, skillPoints, multiplier);
      snprintf(buf, bufSize, "%.1f%% HP / +%.4g%% ammo", skillsGetHealthPickupFraction(factor) * 100, (factor - 1) * 100);
      break;
    }
    case RAIDS_CLASS_SKILL_CRITICAL_CHANCE:
      snprintf(buf, bufSize, "+%.0f%% crit", bonus);
      break;
    case RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH:
      snprintf(buf, bufSize, "+%.1f sec",
        floorf(TPS * (skillsGetFactor(skillId, skillPoints, multiplier) - 1.0f) + 0.5f) / TPS);
      break;
    case RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY:
      snprintf(buf, bufSize, "+%.1f sec", bonus / TPS);
      break;
    case RAIDS_CLASS_SKILL_HOVERBOOTS:
    case RAIDS_CLASS_SKILL_WALL_WALKING:
    case RAIDS_CLASS_SKILL_BLOOD_FRENZY:
    case RAIDS_CLASS_SKILL_IRONCLAD:
      snprintf(buf, bufSize, "+%.1f sec", bonus);
      break;
    case RAIDS_CLASS_SKILL_SECOND_WIND:
      snprintf(buf, bufSize, "+%.0f HP/kill", bonus);
      break;
    case RAIDS_CLASS_SKILL_DEADEYE:
      snprintf(buf, bufSize, "%.0f%% super crit", bonus);
      break;
    case RAIDS_CLASS_SKILL_COMBAT_MEDIC:
      snprintf(buf, bufSize, "+%.0f HP/hit", bonus);
      break;
    case RAIDS_CLASS_SKILL_CLUSTER_BOMBS:
      snprintf(buf, bufSize, "+%d B6 bomb%s", (int)bonus, bonus == 1 ? "" : "s");
      break;
    case RAIDS_CLASS_SKILL_FLINCH_IMMUNITY:
    case RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH:
      snprintf(buf, bufSize, "<%.0f%% max HP", bonus);
      break;
    case RAIDS_CLASS_SKILL_VISIBOMB:
    case RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR:
    case RAIDS_CLASS_SKILL_HOLOSHIELD_SLOWDOWN:
      snprintf(buf, bufSize, "%s", skillPoints > 0 ? "Unlocked" : "Not learned");
      break;
    case RAIDS_CLASS_SKILL_BLAST_REACH:
      snprintf(buf, bufSize, "%.4g%% less falloff", (1 - skillsGetFactor(skillId, skillPoints, multiplier)) * 100);
      break;
    case RAIDS_CLASS_SKILL_STEALTH:
      snprintf(buf, bufSize, "%.0f%% less detection", (1 - skillsGetFactor(skillId, skillPoints, multiplier)) * 100);
      break;
    default:
      if (skillsIsValid(skillId))
        snprintf(buf, bufSize, "+%.4g%%", (skillsGetFactor(skillId, skillPoints, multiplier) - 1) * 100);
      else
        snprintf(buf, bufSize, "--");
      break;
  }
}

//--------------------------------------------------------------------------
char* skillsGetName(enum RaidsClassSkillId skillId)
{
  switch (skillId)
  {
    case RAIDS_CLASS_SKILL_DAMAGE: return "Damage";
    case RAIDS_CLASS_SKILL_MOVEMENT_SPEED: return "Movement Speed";
    case RAIDS_CLASS_SKILL_HACKING_SPEED: return "Hacking Speed";
    case RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE: return "Close-range Damage";
    case RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE: return "Long-range Damage";
    case RAIDS_CLASS_SKILL_EXTRA_JUMPS: return "Extra Jumps";
    case RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH: return "Chargeboot Length";
    case RAIDS_CLASS_SKILL_WRENCH_DAMAGE: return "Wrench Damage";
    case RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE: return "Ammo Drop Rate";
    case RAIDS_CLASS_SKILL_HEALING_FIELD: return "Healing Field";
    case RAIDS_CLASS_SKILL_AMMO_FIELD: return "Ammo Field";
    case RAIDS_CLASS_SKILL_CRITICAL_CHANCE: return "Critical Chance";
    case RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY: return "Damage Immunity";
    case RAIDS_CLASS_SKILL_ALPHA_AREA: return "Area Mods";
    case RAIDS_CLASS_SKILL_ALPHA_SPEED: return "Speed Mods";
    case RAIDS_CLASS_SKILL_ALPHA_NANOLEECH: return "Nanoleech Mods";
    case RAIDS_CLASS_SKILL_FLINCH_IMMUNITY: return "Flinch Immunity";
    case RAIDS_CLASS_SKILL_HOVERBOOTS: return "Hoverboots";
    case RAIDS_CLASS_SKILL_VISIBOMB: return "Visibomb";
    case RAIDS_CLASS_SKILL_WALL_WALKING: return "Wall Walking";
    case RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR: return "Gold Bolt Indicator";
    case RAIDS_CLASS_SKILL_VEHICLE_DAMAGE: return "Vehicle Damage";
    case RAIDS_CLASS_SKILL_VEHICLE_HEALTH: return "Vehicle Health";
    case RAIDS_CLASS_SKILL_MAX_HEALTH: return "Maximum Health";
    case RAIDS_CLASS_SKILL_ALPHA_AMMO: return "Ammo Mods";
    case RAIDS_CLASS_SKILL_ALPHA_IMPACT: return "Impact Mods";
    case RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED: return "Viper Projectile Distance";
    case RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED: return "B6 Projectile Speed";
    case RAIDS_CLASS_SKILL_BLAST_REACH: return "Blast Reach";
    case RAIDS_CLASS_SKILL_SECOND_WIND: return "Second Wind";
    case RAIDS_CLASS_SKILL_BLOOD_FRENZY: return "Blood Frenzy";
    case RAIDS_CLASS_SKILL_IRONCLAD: return "Ironclad";
    case RAIDS_CLASS_SKILL_AIR_SUPERIORITY: return "Air Superiority";
    case RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES: return "Efficient Supplies";
    case RAIDS_CLASS_SKILL_STEALTH: return "Stealth";
    case RAIDS_CLASS_SKILL_DEADEYE: return "Deadeye";
    case RAIDS_CLASS_SKILL_COMBAT_MEDIC: return "Combat Medic";
    case RAIDS_CLASS_SKILL_CLUSTER_BOMBS: return "Cluster Bombs";
    case RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH: return "Unstoppable Smash";
    case RAIDS_CLASS_SKILL_VIPER_MAX_RARITY: return "Dual Vipers Max Rarity";
    case RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY: return "Magma Cannon Max Rarity";
    case RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY: return "Arbiter Max Rarity";
    case RAIDS_CLASS_SKILL_FUSION_MAX_RARITY: return "Fusion Max Rarity";
    case RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY: return "Mine Launcher Max Rarity";
    case RAIDS_CLASS_SKILL_B6_MAX_RARITY: return "B6 Max Rarity";
    case RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY: return "Flail Max Rarity";
    case RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY: return "Holoshield Max Rarity";
    case RAIDS_CLASS_SKILL_ALPHA_JACKPOT: return "Jackpot Mods";
    case RAIDS_CLASS_SKILL_ENERGY_SHIELD: return "Energy Shield";
    case RAIDS_CLASS_SKILL_SHIELD_RECHARGE: return "Shield Recharge Speed";
    case RAIDS_CLASS_SKILL_SHIELD_RECOVERY: return "Shield Recovery Delay";
    case RAIDS_CLASS_SKILL_SHIELD_FIELD: return "Shield Recharge Field";
    case RAIDS_CLASS_SKILL_DAMAGE_FIELD: return "Damage Field";
    case RAIDS_CLASS_SKILL_HACKING_FIELD: return "Hacking Field";
    case RAIDS_CLASS_SKILL_HOLOSHIELD_SLOWDOWN: return "Holoshield Slowdown";
    case RAIDS_CLASS_SKILL_FIELD_RADIUS: return "Field Radius";
    case RAIDS_CLASS_SKILL_FIELD_RECHARGE: return "Field Recharge";
    case RAIDS_CLASS_SKILL_FIELD_DURATION: return "Field Duration";
    default: return "Unknown skill";
  }
}

//--------------------------------------------------------------------------
char* skillsGetDescription(enum RaidsClassSkillId skillId)
{
  switch (skillId)
  {
    case RAIDS_CLASS_SKILL_DAMAGE: return "Increase damage.";
    case RAIDS_CLASS_SKILL_MOVEMENT_SPEED: return "Increase movement speed by 10% per strength. Learned cells stack.";
    case RAIDS_CLASS_SKILL_HACKING_SPEED: return "Hack security orbs and capture boltcranks faster.";
    case RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE: return "Increase damage against nearby mobs.";
    case RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE: return "Increase damage against distant mobs.";
    case RAIDS_CLASS_SKILL_EXTRA_JUMPS: return "Add extra jumps before landing.";
    case RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH: return "Extend chargeboot travel duration.";
    case RAIDS_CLASS_SKILL_WRENCH_DAMAGE: return "Increase wrench damage.";
    case RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE: return "Earn personal ammo drops more often from your kills and nearby teammates' kills.";
    case RAIDS_CLASS_SKILL_HEALING_FIELD: return "Wrench hyperstrike creates a healing field. Has cooldown.";
    case RAIDS_CLASS_SKILL_AMMO_FIELD: return "Wrench hyperstrike creates an ammo field. Has cooldown.";
    case RAIDS_CLASS_SKILL_CRITICAL_CHANCE: return "Add percentage points to critical hit chance.";
    case RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY: return "Extend the damage immunity after getting hit.";
    case RAIDS_CLASS_SKILL_ALPHA_AREA: return "Add Area alpha mods to your equipped weapon.";
    case RAIDS_CLASS_SKILL_ALPHA_SPEED: return "Add Speed alpha mods to your equipped weapon.";
    case RAIDS_CLASS_SKILL_ALPHA_NANOLEECH: return "Add Nanoleech alpha mods to your equipped weapon.";
    case RAIDS_CLASS_SKILL_FLINCH_IMMUNITY: return "Prevent flinching from hits dealing less than 25% of max HP per rank. Damage still applies.";
    case RAIDS_CLASS_SKILL_HOVERBOOTS: return "Walk off ledges and hover briefly before falling.";
    case RAIDS_CLASS_SKILL_VISIBOMB: return "Fire the Arbiter while standing still on the ground to guide its rocket. Moving or jumping stops guidance.";
    case RAIDS_CLASS_SKILL_WALL_WALKING: return "Hold jump into a wall to walk on it. Release to drop. Land on a floor to recharge.";
    case RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR: return "Show an indicator near uncollected gold bolts.";
    case RAIDS_CLASS_SKILL_VEHICLE_DAMAGE: return "Increase damage from vehicles you operate.";
    case RAIDS_CLASS_SKILL_VEHICLE_HEALTH: return "Increase vehicle maximum health while driving.";
    case RAIDS_CLASS_SKILL_MAX_HEALTH: return "Increase hero maximum health.";
    case RAIDS_CLASS_SKILL_ALPHA_AMMO: return "Add Ammo alpha mods to your equipped weapon.";
    case RAIDS_CLASS_SKILL_ALPHA_IMPACT: return "Add Impact alpha mods to your equipped weapon.";
    case RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED: return "Increase how far Dual Vipers projectiles travel.";
    case RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED: return "Increase B6 projectile speed.";
    case RAIDS_CLASS_SKILL_BLAST_REACH: return "Retain more damage at the edges of explosions.";
    case RAIDS_CLASS_SKILL_SECOND_WIND: return "Kills heal you below 25% maximum health.";
    case RAIDS_CLASS_SKILL_BLOOD_FRENZY: return "Deal 10 normal hits worth of actual close-range damage within 6 seconds to gain Quad. Weapons share progress. 20 second cooldown after Quad ends.";
    case RAIDS_CLASS_SKILL_IRONCLAD: return "Lose 30% maximum health to enemies within 3 seconds to gain Shield. You must survive the hit. 30 second cooldown after Shield ends.";
    case RAIDS_CLASS_SKILL_AIR_SUPERIORITY: return "Increase damage while airborne.";
    case RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES: return "Health orbs and ammo pickups restore more.";
    case RAIDS_CLASS_SKILL_STEALTH: return "Reduce detection ranges. Mobs can still retaliate.";
    case RAIDS_CLASS_SKILL_DEADEYE: return "While standing still with Fusion, critical hits can become red super crits for 6x damage instead of 3x.";
    case RAIDS_CLASS_SKILL_COMBAT_MEDIC: return "Direct Fusion hits heal living teammates up to max HP. Uses normal ammo.";
    case RAIDS_CLASS_SKILL_CLUSTER_BOMBS: return "Primary B6 blasts spawn extra B6 bombs. Secondary bombs cannot cluster.";
    case RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH: return "During hyperstrike or flail aerial smash, prevent flinching from hits under 25% of max HP per rank. Damage still applies.";
    case RAIDS_CLASS_SKILL_ALPHA_JACKPOT: return "Add Jackpot alpha mods to your equipped weapon.";
    case RAIDS_CLASS_SKILL_ENERGY_SHIELD: return "Add shield capacity based on max HP. A breaking hit blocks all damage. After 6s without damage, recharge 10% of maximum shield per second. Partial recharge protects immediately.";
    case RAIDS_CLASS_SKILL_SHIELD_RECHARGE: return "Increase Energy Shield recharge speed.";
    case RAIDS_CLASS_SKILL_SHIELD_RECOVERY: return "Shorten the damage-free wait before Energy Shield recharges.";
    case RAIDS_CLASS_SKILL_SHIELD_FIELD: return "Hyperstrike creates a field restoring a percentage of nearby players' maximum shield per pulse, even during the recharge delay. Learned cells stack.";
    case RAIDS_CLASS_SKILL_DAMAGE_FIELD: return "Hyperstrike creates a damage-boosting field for you and teammates. Enter for 0.5s of carryover; each pulse adds 1s, up to 3s. Time pauses in matching fields. Stronger fields replace your boost and restart stored time.";
    case RAIDS_CLASS_SKILL_HACKING_FIELD: return "Hyperstrike creates a field that speeds up orb hacking and boltcranks for you and teammates. The bonus lasts 1s after leaving. Overlapping fields use the strongest bonus.";
    case RAIDS_CLASS_SKILL_HOLOSHIELD_SLOWDOWN: return "Your Holoshields slow enemies passing through. One-time unlock.";
    case RAIDS_CLASS_SKILL_FIELD_RADIUS: return "Increase healing, ammo, shield, damage and hacking field radius.";
    case RAIDS_CLASS_SKILL_FIELD_RECHARGE: return "Shorten healing, ammo, shield, damage and hacking field cooldowns, to a minimum of 1 second.";
    case RAIDS_CLASS_SKILL_FIELD_DURATION: return "Extend healing, ammo, shield, damage and hacking field duration.";
    case RAIDS_CLASS_SKILL_VIPER_MAX_RARITY:
    case RAIDS_CLASS_SKILL_MAGMA_CANNON_MAX_RARITY:
    case RAIDS_CLASS_SKILL_ARBITER_MAX_RARITY:
    case RAIDS_CLASS_SKILL_FUSION_MAX_RARITY:
    case RAIDS_CLASS_SKILL_MINE_LAUNCHER_MAX_RARITY:
    case RAIDS_CLASS_SKILL_B6_MAX_RARITY:
    case RAIDS_CLASS_SKILL_FLAIL_MAX_RARITY:
    case RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY:
      return "Increase this weapon's maximum rarity in this class by one step per rank, up to Mythic. If locked, the first rank unlocks Common.";
    default: return "No description available.";
  }
}

//--------------------------------------------------------------------------
// player skill access
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
// use confirmed bank ranks, including mastery
int skillsPlayerIsReady(Player* player)
{
  if (!MapConfig.State || !playerIsValid(player) || !playerIsConnected(player)) return 0;
  if (player->PlayerId < 0 || player->PlayerId >= GAME_MAX_PLAYERS) return 0;

  if (player->IsLocal) {
    if (!bankGetHasAccount() || bankHasPendingAccountRequest()
        || !bankGetHasEquippedClassProgress() || bankHasPendingEquippedClassProgressRequest())
      return 0;

    RaidsPlayerBank_t* bank = bankGetLocalBank();
    if (!bank || bank->Account.EquippedClass != bank->EquippedClassProgress.ClassType) return 0;
  }
  return bankGetPlayerEquippedClass(player->PlayerId) != NULL;
}

//--------------------------------------------------------------------------
float skillsGetPlayerFactor(Player* player, enum RaidsClassSkillId skillId)
{
  if (!skillsPlayerIsReady(player)) return 1.0f;

  return skillsGetFactor(skillId, 1, bankGetPlayerClassSkillStrength(player->PlayerId, skillId));
}

//--------------------------------------------------------------------------
float skillsGetPlayerBonus(Player* player, enum RaidsClassSkillId skillId)
{
  if (!skillsPlayerIsReady(player)) return 0;

  // rarity steps use raw ranks; other bonuses use the combined effect strength
  if (skillId >= RAIDS_CLASS_SKILL_VIPER_MAX_RARITY && skillId <= RAIDS_CLASS_SKILL_HOLOSHIELD_MAX_RARITY)
    return skillsGetBonus(skillId, bankGetPlayerClassSkillRank(player->PlayerId, skillId), 1.0f);

  return skillsGetBonus(skillId, 1, bankGetPlayerClassSkillStrength(player->PlayerId, skillId));
}

//--------------------------------------------------------------------------
int skillsPlayerHasMovementInput(Player* player)
{
  return skillsPlayerIsReady(player) && player->IsLocal && !playerIsDead(player)
    && player->Health > 0 && !player->InVehicle && !player->timers.noInput
    && MapConfig.State->MenuOpen == RAIDS_CUSTOM_MENU_NONE && !shouldCloseMenu();
}

//--------------------------------------------------------------------------
// player updates and map lifecycle
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillsResetPlayer(Player* player)
{
  if (!player || player->PlayerId < 0 || player->PlayerId >= GAME_MAX_PLAYERS) return;

  wallwalkResetPlayer(player);
  visibombResetPlayer(player);
  powerupsResetPlayer(player);
  skillsCombatResetPlayer(player->PlayerId);
  skillsSuppliesResetPlayer(player->PlayerId);
  skillsShieldResetPlayer(player->PlayerId);
  skillsMovementResetPlayer(player->PlayerId);
  skillsHackingResetPlayer(player->PlayerId);
}

//--------------------------------------------------------------------------
void skillsTick(void)
{
  // rebuild cooldown registrations each tick
  skillsHudBeginTick();

  // iterate each player
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!playerIsValid(player) || !playerIsConnected(player)) {
      skillsFieldsResetPlayer(i);
    }
    if (!skillsPlayerIsReady(player) || playerIsDead(player)) {
      wallwalkResetPlayer(player);
      skillsMovementResetPlayer(i);
      skillsCombatResetPlayer(i);
      skillsSuppliesResetPlayer(i);
      skillsShieldResetPlayer(i);
      skillsHackingResetPlayer(i);
      continue;
    }

    skillsMovementTick(player);
  }

  // handle local player
  Player* localPlayer = playerGetFromSlot(0);
  if (skillsPlayerIsReady(localPlayer) && localPlayer->IsLocal && !playerIsDead(localPlayer) && localPlayer->Health > 0) {
    skillsFieldsActivate(localPlayer);
    skillsFieldsRegisterCooldowns(localPlayer);
    skillsDamageFieldBoostRegisterHud(localPlayer);
    skillsHackingFieldBoostRegisterHud(localPlayer);
    skillsShieldRegisterHud(localPlayer);
    skillsGoldIndicatorTick(localPlayer);
  }

  // update shared skill systems
  skillsShieldFxTick();
  powerupsTick();
  visibombTick();
  skillsVehiclesTick();
}

//--------------------------------------------------------------------------
void skillsDraw(void)
{
  skillsShieldFxDraw();

  Player* player = playerGetFromSlot(0);
  PlayerHUDFlags* hudFlags = hudGetPlayerFlags(0);
  if (!skillsPlayerIsReady(player) || !player->IsLocal || playerIsDead(player) || player->Health <= 0
      || !hudFlags || !hudFlags->Flags.Raw || MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE || shouldCloseMenu())
    return;

  gfxSetupGifPaging(0);
  skillsDrawCooldowns();
  gfxDoGifPaging();
}

//--------------------------------------------------------------------------
void skillsInit(void)
{
  wallwalkInit();
  visibombInit();
  powerupsInit();
  skillsCombatInit();
  skillsSuppliesInit();
  skillsShieldInit();
  skillsMovementInit();
  skillsHackingInit();
  skillsProjectilesInit();
  skillsVehiclesInit();
  skillsFieldsInit();
  skillsHudInit();
}

//--------------------------------------------------------------------------
void skillsCleanup(void)
{
  wallwalkCleanup();
  powerupsCleanup();
  skillsShieldCleanup();
}
