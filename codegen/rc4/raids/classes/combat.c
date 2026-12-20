/***************************************************
 * FILENAME :    combat.c
 *
 * DESCRIPTION :
 *      Class combat bonuses, hit immunity and player stat modifiers.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <float.h>

#include <libdl/game.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/random.h>
#include <libdl/string.h>
#include <libdl/weapon.h>
#include <libdl/utils.h>

#include "classes/skills.h"
#include "classes/internal.h"
#include "classes/powerups.h"
#include "bank/bank.h"
#include "game.h"
#include "mobys/skillfield.h"
#include "utils.h"

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct SkillsImmunityState
{
  Player* Player;
  int ClassType;
  int LastTimer;
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct SkillsImmunityState skillsImmunityStates[GAME_MAX_PLAYERS];

//--------------------------------------------------------------------------
// player stats and combat
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillsModifyPlayerStats(Player* player, struct RaidsPlayerStats* stats)
{
  if (!stats) return;

  stats->Speed *= skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_MOVEMENT_SPEED);
  stats->MaxHealth *= skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_MAX_HEALTH);
}

//--------------------------------------------------------------------------
// add class damage bonuses before applying the combined factor
void skillsFinalizePlayerDamage(struct RaidsPlayerDamageContext* context)
{
  if (!context) return;

  Player* player = context->Attacker;
  if (!skillsPlayerIsReady(player)) return;
  float damageFactor = skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_DAMAGE);

  // reuse the short-freeze flag so existing hit handlers refresh the slowdown and movement step
  if (context->DamageSource == MOB_DAMAGE_SOURCE_HOLOSHIELD
      && skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_HOLOSHIELD_SLOWDOWN) > 0)
    context->DamageFlags |= RAIDS_DAMAGE_FLAG_SHORT_FREEZE;

  if (context->Target) {
    float distance = sqrtf(vector_sqrdistance(player->PlayerPosition, context->Target->Position));
    if (distance >= 0 && distance <= FLT_MAX) {
      float closeWeight = clamp(1 - distance / 15.0f, 0, 1);
      float longWeight = clamp((distance - 25.0f) / 25.0f, 0, 1);
      damageFactor += (skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_CLOSE_RANGE_DAMAGE) - 1) * closeWeight;
      damageFactor += (skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_LONG_RANGE_DAMAGE) - 1) * longWeight;
    }
  }

  if (context->WeaponId == WEAPON_ID_WRENCH)
    damageFactor += skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_WRENCH_DAMAGE) - 1;

  if (!player->InVehicle && !player->Ground.onGood)
    damageFactor += skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_AIR_SUPERIORITY) - 1;

  context->Damage *= damageFactor * skillfieldGetDamageFactor(player);
}

//--------------------------------------------------------------------------
// critical chance bonuses use percentage points
void skillsModifyPlayerCritChance(struct RaidsPlayerDamageContext* context)
{
  if (!context) return;

  context->CritChance += skillsGetPlayerBonus(context->Attacker, RAIDS_CLASS_SKILL_CRITICAL_CHANCE) / 100.0f;
}

//--------------------------------------------------------------------------
void skillsModifyPlayerCritDamage(struct RaidsPlayerDamageContext* context)
{
  if (!context || !context->IsCritical) return;

  Player* player = context->Attacker;
  if (skillsPlayerIsReady(player) && !player->InVehicle && player->Ground.onGood
      && player->WeaponHeldId == WEAPON_ID_FUSION_RIFLE && context->WeaponId == WEAPON_ID_FUSION_RIFLE
      && player->Velocity[0] * player->Velocity[0] + player->Velocity[1] * player->Velocity[1] < 0.0001f) {
    float chance = clamp(skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_DEADEYE) / 100.0f, 0, 1);
    if (rollChance(chance)) {
      context->CritMultiplier = 6;
      context->DamageFlags |= RAIDS_DAMAGE_FLAG_SUPER_CRITICAL;
    }
  }
}

//--------------------------------------------------------------------------
int skillsGetAlphaModBonus(Player* player, int alphaModId)
{
  enum RaidsClassSkillId skillId;

  switch (alphaModId)
  {
    case ALPHA_MOD_AMMO:
      skillId = RAIDS_CLASS_SKILL_ALPHA_AMMO;
      break;
    case ALPHA_MOD_AREA:
      skillId = RAIDS_CLASS_SKILL_ALPHA_AREA;
      break;
    case ALPHA_MOD_SPEED:
      skillId = RAIDS_CLASS_SKILL_ALPHA_SPEED;
      break;
    case ALPHA_MOD_NANOLEECH:
      skillId = RAIDS_CLASS_SKILL_ALPHA_NANOLEECH;
      break;
    case ALPHA_MOD_IMPACT:
      skillId = RAIDS_CLASS_SKILL_ALPHA_IMPACT;
      break;
    case ALPHA_MOD_JACKPOT:
      skillId = RAIDS_CLASS_SKILL_ALPHA_JACKPOT;
      break;
    default:
      return 0;
  }
  return (int)skillsGetPlayerBonus(player, skillId);
}

//--------------------------------------------------------------------------
float skillsGetDetectionFactor(Player* player)
{
  return skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_STEALTH);
}

//--------------------------------------------------------------------------
void skillsOnMobKilled(Moby* moby, int killedByPlayerId)
{
  if (killedByPlayerId < 0 || killedByPlayerId >= GAME_MAX_PLAYERS) return;

  Player* player = playerGetAll()[killedByPlayerId];
  if (!playerIsValid(player) || !player->IsLocal || playerIsDead(player)
      || player->Health <= 0 || player->MaxHealth <= 0 || player->Health >= player->MaxHealth * 0.25f)
    return;

  float heal = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_SECOND_WIND);
  if (heal > 0)
    playerSetHealth(player, minf(player->MaxHealth, player->Health + heal));
}

//--------------------------------------------------------------------------
void skillsOnPlayerGetHit(Player* player, int stateId, int a2, int a3, int t0)
{
  PlayerVTable* vtable = playerGetVTable(player);
  if (!vtable || !vtable->UpdateState) return;

  float health = player->Health;
  float maxHealth = player->MaxHealth;
  int enemyDamage = 0;

  // measure health loss on the owner; remote players follow its state updates
  if (stateId == PLAYER_STATE_GET_HIT && player->IsLocal && !playerIsDead(player)
      && player->PlayerMoby && (u8)player->PlayerMoby->CollDamage != 0xFF) {
    float threshold = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_FLINCH_IMMUNITY);
    if (player->PlayerState == PLAYER_STATE_JUMP_ATTACK)
      threshold = maxf(threshold, skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_UNSTOPPABLE_SMASH));
    threshold = player->MaxHealth * threshold / 100.0f;
    int hasIronclad = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_IRONCLAD) > 0;
    MobyColDamage* damage = threshold > 0 || hasIronclad ? mobyGetDamage(player->PlayerMoby, 1, 0) : NULL;
    enemyDamage = damage && hasIronclad && powerupsIsEnemyDamage(damage->Damager);
    if (damage && threshold > 0) {
      // native GET_HIT (0x00605724) applies damage when entering the state
      // apply it first to measure final health loss before deciding whether to flinch
      skillsOnPlayerDecHealth(player, damage->DamageHp);
      player->PlayerMoby->CollDamage = -1;

      // notify before healing can hide the health loss
      if (health > player->Health && MapConfig.Functions.OnPlayerDamagedFunc)
        MapConfig.Functions.OnPlayerDamagedFunc(player, health - player->Health);

      // count the loss even when flinch immunity skips the native transition
      if (enemyDamage) powerupsOnPlayerDamaged(player, health - player->Health, maxHealth);
      enemyDamage = 0;
      if (player->Health > 0 && health - player->Health < threshold) {
        player->timers.postHitInvinc = 47;
        return;
      }

      // continue native flinch or death handling with the damage already consumed
    }
  }

  float healthBeforeUpdate = player->Health;
  vtable->UpdateState(player, stateId, a2, a3, t0);
  if (player->IsLocal && healthBeforeUpdate > player->Health && MapConfig.Functions.OnPlayerDamagedFunc)
    MapConfig.Functions.OnPlayerDamagedFunc(player, healthBeforeUpdate - player->Health);
  if (enemyDamage) powerupsOnPlayerDamaged(player, health - player->Health, maxHealth);
}

//--------------------------------------------------------------------------
void skillsDamageImmunityUpdate(Player* player)
{
  if (!player->IsLocal) return;

  struct SkillsImmunityState* state = &skillsImmunityStates[player->PlayerId];
  int classType = bankGetPlayerEquippedClass(player->PlayerId)->ClassType;
  int timer = player->timers.postHitInvinc;

  // extend new hit timers without extending an existing countdown again
  if (state->Player != player || state->ClassType != classType) {
    state->Player = player;
    state->ClassType = classType;
  } else if (timer > 0 && (state->LastTimer <= 0 || timer > state->LastTimer)) {
    float bonus = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_DAMAGE_IMMUNITY);
    timer += (int)minf(32767 - timer, bonus);
    player->timers.postHitInvinc = timer;
  }
  state->LastTimer = timer;
}

//--------------------------------------------------------------------------
void skillsCombatResetPlayer(int playerId)
{
  memset(&skillsImmunityStates[playerId], 0, sizeof(skillsImmunityStates[0]));
}

//--------------------------------------------------------------------------
void skillsCombatInit(void)
{
  memset(skillsImmunityStates, 0, sizeof(skillsImmunityStates));
  HOOK_JAL(0x005E1DEC, &skillsOnPlayerGetHit);
}
