/***************************************************
 * FILENAME :    supplies.c
 *
 * DESCRIPTION :
 *      Ammo and health pickups, including fractional ammo bonuses.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <float.h>
#include <libdl/game.h>
#include <libdl/math.h>
#include <libdl/player.h>
#include <libdl/string.h>
#include <libdl/weapon.h>

#include "classes/skills.h"
#include "classes/internal.h"
#include "bank/bank.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define SKILLS_HEALTH_PICKUP_MIN          (50.0f)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct SkillsAmmoState
{
  Player* Player;
  GadgetBox* GadgetBox;
  int ClassType;
  float SuppliesFactor;
  float Remainder[WEAPON_SLOT_COUNT];
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct SkillsAmmoState skillsAmmoStates[GAME_MAX_PLAYERS];

//--------------------------------------------------------------------------
// ammo and health pickups
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
// add percentage points to personal ammo-drop progress
float skillsGetAmmoDropChance(Player* player, float baseChance)
{
  if (!(baseChance >= 0 && baseChance <= FLT_MAX)) baseChance = 0;
  return clamp(minf(baseChance, 1.0f)
    + skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_AMMO_DROP_CHANCE) / 100.0f, 0, 1);
}

//--------------------------------------------------------------------------
struct SkillsAmmoState* skillsSyncAmmoState(Player* player)
{
  struct SkillsAmmoState* state = &skillsAmmoStates[player->PlayerId];
  RaidsPlayerClassProgress_t* playerClass = bankGetPlayerEquippedClass(player->PlayerId);
  int classType = playerClass ? playerClass->ClassType : -1;
  float suppliesFactor = skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES);
  if (state->Player != player || state->GadgetBox != player->GadgetBox
      || state->ClassType != classType || state->SuppliesFactor != suppliesFactor) {
    memset(state, 0, sizeof(*state));
    state->Player = player;
    state->GadgetBox = player->GadgetBox;
    state->ClassType = classType;
    state->SuppliesFactor = suppliesFactor;
  }
  return state;
}

//--------------------------------------------------------------------------
void skillsGiveAmmo(Player* player, int weaponId, float amount)
{
  if (!playerIsValid(player) || !player->IsLocal || playerIsDead(player) || player->Health <= 0
      || !player->GadgetBox || player->PlayerId < 0 || player->PlayerId >= GAME_MAX_PLAYERS
      || !(amount > 0 && amount <= FLT_MAX))
    return;

  int slot = weaponIdToSlot(weaponId);
  if (slot <= 0 || slot >= WEAPON_SLOT_COUNT || player->GadgetBox->Gadgets[weaponId].Level < 0) return;

  struct SkillsAmmoState* state = skillsSyncAmmoState(player);

  int maxAmmo = playerGetWeaponMaxAmmo(player->GadgetBox, weaponId);
  int ammo = player->GadgetBox->Gadgets[weaponId].Ammo;
  if (maxAmmo <= 0 || ammo >= maxAmmo) {
    state->Remainder[slot] = 0;
    return;
  }

  amount = minf(maxAmmo - ammo, amount + state->Remainder[slot]);
  // retain fractional ammo until a later pulse or pickup
  int whole = (int)amount;
  player->GadgetBox->Gadgets[weaponId].Ammo = ammo + whole;
  state->Remainder[slot] = ammo + whole >= maxAmmo ? 0 : amount - whole;
}

//--------------------------------------------------------------------------
void skillsOnAmmoPickup(Player* player, int weaponId, int amount)
{
  float factor = skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES);
  if (amount > 0 && factor > 1)
    skillsGiveAmmo(player, weaponId, amount * (factor - 1));
}

//--------------------------------------------------------------------------
void skillsOnHealthboxHeal(Player* player, float amount)
{
  if (!playerIsValid(player) || !player->IsLocal || playerIsDead(player) || player->Health <= 0) return;
  if (!(player->MaxHealth > 0 && player->MaxHealth <= FLT_MAX)) return;

  float fraction = skillsGetHealthPickupFraction(skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES));
  amount = maxf(SKILLS_HEALTH_PICKUP_MIN, player->MaxHealth * fraction);
  playerSetHealth(player, minf(player->MaxHealth, player->Health + amount));
}

//--------------------------------------------------------------------------
void skillsSuppliesResetPlayer(int playerId)
{
  memset(&skillsAmmoStates[playerId], 0, sizeof(skillsAmmoStates[0]));
}

//--------------------------------------------------------------------------
void skillsSuppliesUpdate(Player* player)
{
  if (player->IsLocal)
    skillsSyncAmmoState(player);
}

//--------------------------------------------------------------------------
void skillsSuppliesInit(void)
{
  memset(skillsAmmoStates, 0, sizeof(skillsAmmoStates));
}
