/***************************************************
 * FILENAME :		ammodrop.c
 * 
 * DESCRIPTION :
 * 		Handles logic for the ammo drops.
 * 		
 * AUTHOR :			Daniel "Dnawrkshp" Gerendasy
 */

#include <tamtypes.h>

#include <libdl/dl.h>
#include <libdl/player.h>
#include <libdl/pad.h>
#include <libdl/time.h>
#include <libdl/net.h>
#include <libdl/game.h>
#include <libdl/string.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/stdio.h>
#include <libdl/gamesettings.h>
#include <libdl/dialog.h>
#include <libdl/sound.h>
#include <libdl/patch.h>
#include <libdl/ui.h>
#include <libdl/moby.h>
#include <libdl/graphics.h>
#include <libdl/color.h>
#include <libdl/utils.h>
#include <libdl/collision.h>
#include <libdl/random.h>
#include <libdl/weapon.h>
#include "utils.h"
#include "shared.h"
#include "mobys/ammodrop.h"
#include "game.h"
#include "classes/skills.h"
#include "mobs/mob.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define AMMODROP_BASE_PVAR_SIZE (0x100)
#define AMMODROP_HELD_WEAPON_PRIORITY_ROLL (4)
#define AMMODROP_MIN_AWARD_FRACTION (0.5f)
#define AMMODROP_SMALL_REFILL_WAIT (2 * TIME_SECOND)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
// stored after the engine's ammo-drop pvars
struct AmmoDropState
{
  u32 SmallRefillWaitStart;
  u8 WaitingForSmallRefill;
  u8 PreferHeldWeapon;
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
Moby* ammoDropMobyList[MAX_MOB_AMMO_DROPS];
int ammoDropMobyListRollingIndex = 0;
Moby* ammodropCurrentMobyInUpdate = NULL;
u32 ammoDropProgress = 0;
int ammoDropProgressInitialized = 0;

//--------------------------------------------------------------------------
int ammodropTargetGetGadgetMaxAmmo(GadgetBox* gbox, int gadgetId)
{
  int playerIdx = bankGetPlayerIdxFromGadgetBox(gbox);
  if (playerIdx < 0) return 0;

  Player* player = playerGetAll()[playerIdx];
  if (!playerIsValid(player)) return 0;
  if (!player->IsLocal) return 0; // local only

  return playerGetWeaponMaxAmmo(gbox, gadgetId);
}

//--------------------------------------------------------------------------
float ammodropGetAmmoFraction(int weaponId)
{
  switch (weaponId)
  {
    case WEAPON_ID_VIPERS: return 0.15f;
    case WEAPON_ID_MAGMA_CANNON: return 0.15f;
    case WEAPON_ID_ARBITER: return 0.2f;
    case WEAPON_ID_FUSION_RIFLE: return 0.25f;
    case WEAPON_ID_MINE_LAUNCHER: return 0.25f;
    case WEAPON_ID_B6: return 0.25f;
    case WEAPON_ID_OMNI_SHIELD: return 0.25f;
    case WEAPON_ID_FLAIL: return 0.2f;
    default: return 0.15f;
  }
}

//--------------------------------------------------------------------------
float ammodropGetAmmoAmount(Player* player, int weaponId, int maxAmmo)
{
  float factor = skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_EFFICIENT_SUPPLIES);
  return maxf(1, maxAmmo * ammodropGetAmmoFraction(weaponId) * factor);
}

//--------------------------------------------------------------------------
int ammodropGetTargetWeapon(Player* player, int preferHeldWeapon, int allowSmallRefill)
{
  int i;
  int bestWeaponId = 0;
  int bestAmmo = 0;
  int bestMaxAmmo = 1;
  if (!skillsPlayerIsReady(player) || !player->IsLocal || playerIsDead(player)
      || player->Health <= 0 || !player->GadgetBox) return 0;

  // prefer the held weapon on winning drops, otherwise use least ammo percentage
  for (i = 1; i < WEAPON_SLOT_COUNT; ++i) {
    int weaponId = weaponSlotToId(i);
    if (player->GadgetBox->Gadgets[weaponId].Level < 0) continue;

    int maxAmmo = playerGetWeaponMaxAmmo(player->GadgetBox, weaponId);
    int ammo = player->GadgetBox->Gadgets[weaponId].Ammo;
    if (maxAmmo <= 0 || ammo >= maxAmmo) continue;
    if (!allowSmallRefill) {
      float award = ammodropGetAmmoAmount(player, weaponId, maxAmmo);
      if (maxAmmo - ammo < award * AMMODROP_MIN_AWARD_FRACTION) continue;
    }
    if (preferHeldWeapon && weaponId == player->WeaponHeldId) return weaponId;

    if (!bestWeaponId || ammo * bestMaxAmmo < bestAmmo * maxAmmo) {
      bestWeaponId = weaponId;
      bestAmmo = ammo;
      bestMaxAmmo = maxAmmo;
    }
  }

  return bestWeaponId;
}

//--------------------------------------------------------------------------
int ammodropSelectWeapon(int arg, int* weaponId)
{
  // check if called within our custom update loop
  if (!ammodropCurrentMobyInUpdate)
    return ((int (*)(int, int*))0x00500b20)(arg, weaponId);

  // keep the selection made by our pickup check throughout the engine check
  *weaponId = *(int*)(ammodropCurrentMobyInUpdate->PVar + 0x70);
  return *weaponId != 0;
}

//--------------------------------------------------------------------------
int ammodropCheckPickup(Moby* moby, int arg)
{
  if (!ammodropCurrentMobyInUpdate)
    return ((int (*)(Moby*, int))0x003ac938)(moby, arg);
  if (!moby->PVar) return 0;

  struct AmmoDropState* state = (struct AmmoDropState*)(moby->PVar + AMMODROP_BASE_PVAR_SIZE);
  Player* player = playerGetFromSlot(0);
  int weaponId = ammodropGetTargetWeapon(player, state->PreferHeldWeapon, 0);
  int needsWait = !weaponId;

  // still check proximity when only small refills are available
  if (needsWait) weaponId = ammodropGetTargetWeapon(player, state->PreferHeldWeapon, 1);
  if (!weaponId) {
    state->WaitingForSmallRefill = 0;
    return 0;
  }

  // game can skip weapon selection when the drop is below ground
  *(int*)(moby->PVar + 0x70) = weaponId;
  int canPickup = ((int (*)(Moby*, int))0x003ac938)(moby, arg);
  if (!canPickup || !needsWait) {
    state->WaitingForSmallRefill = 0;
    return canPickup;
  }

  // require continuous pickup-range proximity before accepting a small refill
  u32 now = (u32)gameGetTime();
  if (!state->WaitingForSmallRefill) {
    state->SmallRefillWaitStart = now;
    state->WaitingForSmallRefill = 1;
  }
  return (u32)(now - state->SmallRefillWaitStart) >= AMMODROP_SMALL_REFILL_WAIT;
}

//--------------------------------------------------------------------------
int ammodropGiveAmmo(GadgetBox* gbox, int weaponId, int amount)
{
  // check if called within our custom update loop
  if (!ammodropCurrentMobyInUpdate)
    return ((int (*)(GadgetBox*, int, int))0x006270e0)(gbox, weaponId, amount);

  Player* player = playerGetFromSlot(0);
  if (!skillsPlayerIsReady(player) || !player->IsLocal || player->GadgetBox != gbox) return 0;

  int maxAmmo = playerGetWeaponMaxAmmo(gbox, weaponId);
  if (maxAmmo <= 0) return 0;

  skillsGiveAmmo(player, weaponId, ammodropGetAmmoAmount(player, weaponId, maxAmmo));
  return 0;
}

//--------------------------------------------------------------------------
void ammodropUpdate(Moby* moby)
{
  // use custom pickup logic during this moby's update
  Moby* previous = ammodropCurrentMobyInUpdate;
  ammodropCurrentMobyInUpdate = moby;

  // keep spawned drops pickup-able
  if (moby->PVar) *(char*)(moby->PVar + 0x5C) = 1;

  // base update function
  ((void (*)(Moby*))0x003ac050)(moby);
  ammodropCurrentMobyInUpdate = previous;
}

//--------------------------------------------------------------------------
Moby* ammodropTryCreateAt(Moby* moby)
{
  if (!moby) return NULL;

  // find free slot
  int i;
  for (i = 0; i < MAX_MOB_AMMO_DROPS; ++i) {
    if (!ammoDropMobyList[i] || mobyIsDestroyed(ammoDropMobyList[i]) || ammoDropMobyList[i]->OClass != MOBY_ID_AMMO) break;
  }

  // use rolling index
  if (i >= MAX_MOB_AMMO_DROPS) {
    i = ammoDropMobyListRollingIndex;
  }

  // check old drop before spawning
  // spawn can reuse a destroyed moby's address
  Moby* previous = ammoDropMobyList[i];
  if (previous && (mobyIsDestroyed(previous) || previous->OClass != MOBY_ID_AMMO))
    previous = NULL;

  // spawn new drop before destroying old one
  // keep old drop if spawn fails
  Moby* ammoMoby = mobySpawn(MOBY_ID_AMMO, AMMODROP_BASE_PVAR_SIZE + sizeof(struct AmmoDropState));
  if (!ammoMoby) return NULL;
  if (!ammoMoby->PVar) {
    mobyDestroy(ammoMoby);
    return NULL;
  }

  // roll once per drop so repeated pickup checks keep the same preference
  struct AmmoDropState* state = (struct AmmoDropState*)(ammoMoby->PVar + AMMODROP_BASE_PVAR_SIZE);
  memset(state, 0, sizeof(*state));
  state->PreferHeldWeapon = rand(AMMODROP_HELD_WEAPON_PRIORITY_ROLL) == 0;

  // destroy old ammo drop
  if (previous)
    mobyDestroy(previous);

  ammoDropMobyList[i] = ammoMoby;
  ammoDropMobyListRollingIndex = (i + 1) % MAX_MOB_AMMO_DROPS;

  // randomize spawn position
  vector_copy(ammoMoby->Position, moby->Position);
  ammoMoby->Position[0] += randRange(-AMMODROP_SPAWN_OFFSET, AMMODROP_SPAWN_OFFSET);
  ammoMoby->Position[1] += randRange(-AMMODROP_SPAWN_OFFSET, AMMODROP_SPAWN_OFFSET);

  // snap to ground
  VECTOR from = {0,0,1,0};
  VECTOR to = {0,0,-10,0};
  vector_add(from, ammoMoby->Position, from);
  vector_add(to, ammoMoby->Position, to);
  if (CollLine_Fix(from, to, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, moby, NULL)) {
    vector_copy(ammoMoby->Position, CollLine_Fix_GetHitPosition());
  } else {
    // keep drop at source if the offset has no ground
    vector_copy(ammoMoby->Position, moby->Position);
  }

  // update draw
  ammoMoby->Bangles |= 1;
  ammoMoby->DrawDist = 255;
  ammoMoby->UpdateDist = 255;
  ammoMoby->PUpdate = &ammodropUpdate;

  // configure it to be pickup-able
  *(float*)(ammoMoby->PVar + 0x2C) = 2; // radius?
  *(char*)(ammoMoby->PVar + 0x5C) = 1; // state
  return ammoMoby;
}

//--------------------------------------------------------------------------
void ammodropOnMobKilled(Moby* moby, int killedByPlayerId)
{
  if (!MapConfig.State || !moby || !moby->PVar
      || killedByPlayerId < 0 || killedByPlayerId >= GAME_MAX_PLAYERS)
    return;

  Player* recipient = playerGetFromSlot(0);
  Player* killedByPlayer = playerGetAll()[killedByPlayerId];
  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;

  // allow local kills and nearby teammate kills
  if (!killedByPlayer || !(killedByPlayer->IsLocal || pvars->MobVars.ClosestDistToLocal < (25*25)))
    return;
  
  if (!skillsPlayerIsReady(recipient) || !recipient->IsLocal
      || playerIsDead(recipient) || recipient->Health <= 0)
    return;

  float baseChance = MapConfig.State->AmmoDropChance;
  int spawnParamsIdx = pvars->MobVars.SpawnParamsIdx;
  if (MapConfig.MobSpawnParams && spawnParamsIdx >= 0 && spawnParamsIdx < MapConfig.MobSpawnParamsCount)
    baseChance = MapConfig.MobSpawnParams[spawnParamsIdx].AmmoDropChance;
  float frequency = skillsGetAmmoDropChance(recipient, baseChance);
  
  // randomize starting progress once per map
  if (!ammoDropProgressInitialized) {
    ammoDropProgress = rand(AMMODROP_PROGRESS_PER_DROP);
    ammoDropProgressInitialized = 1;
  }

  // use integer progress to avoid float rounding
  u32 credit = (u32)(frequency * AMMODROP_PROGRESS_PER_DROP + 0.5f);
  ammoDropProgress = safeAddU32(ammoDropProgress, credit);

  // create one drop and carry over remaining progress
  // only spend progress if spawn succeeds
  if (ammoDropProgress >= AMMODROP_PROGRESS_PER_DROP && ammodropTryCreateAt(moby))
    ammoDropProgress -= AMMODROP_PROGRESS_PER_DROP;
}

//--------------------------------------------------------------------------
void ammodropStart(void)
{
}

//--------------------------------------------------------------------------
void ammodropInit(void)
{
  memset(ammoDropMobyList, 0, sizeof(ammoDropMobyList));
  ammoDropMobyListRollingIndex = 0;
  ammodropCurrentMobyInUpdate = NULL;
  ammoDropProgress = 0;
  ammoDropProgressInitialized = 0;

  // force ammo drops to local players only
  POKE_U32(0x003acc24, 0x8E351A9C);
  HOOK_JAL(0x003aca8c, &ammodropTargetGetGadgetMaxAmmo);
  HOOK_JAL(0x003aca80, &ammodropSelectWeapon);
  HOOK_JAL(0x003ac250, &ammodropCheckPickup);
  HOOK_JAL(0x003ac378, &ammodropGiveAmmo);

  // set ammo amount for map pickups
  POKE_F32(0x003978C0, AMMODROP_AUTHORED_AMMO_FRACTION);

  // disable b6 halving of ammo amount
  POKE_U16(0x003ac2c4, 0x0);
}
