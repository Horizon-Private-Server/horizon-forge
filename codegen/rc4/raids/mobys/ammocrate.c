/***************************************************
 * FILENAME :		ammocrate.c
 *
 * DESCRIPTION :
 * 		Handles logic for the ammo crates.
 */

#include <tamtypes.h>

#include <libdl/player.h>
#include <libdl/time.h>
#include <libdl/game.h>
#include <libdl/guber.h>
#include <libdl/moby.h>
#include <libdl/math3d.h>
#include <libdl/utils.h>
#include "mobys/ammocrate.h"
#include "mobys/ammodrop.h"
#include "game.h"
#include "maputils.h"
#include "utils.h"

//--------------------------------------------------------------------------
void ammocrateGetDamageTarget(Moby* moby, VECTOR position, void* targetVars)
{
  // aim blast visibility checks inside the crate instead of at its floor-level pivot
  if (moby->OClass == AMMOCRATE_OCLASS) {
    vector_scale(position, moby->BSphere, 1.0f / 1024);
    position[3] = 0;
    return;
  }

  ((void (*)(Moby*, VECTOR, void*))0x00510FB0)(moby, position, targetVars);
}

//--------------------------------------------------------------------------
int ammocrateFlailDamageLine(VECTOR from, VECTOR to, u64 flags, Moby* flail, Moby* target)
{
  if (target->OClass == AMMOCRATE_OCLASS)
    ammocrateGetDamageTarget(target, to, NULL);

  return ((int (*)(VECTOR, VECTOR, u64, Moby*, MobyColDamageIn*))0x005033A0)(from, to, flags, flail, NULL);
}

//--------------------------------------------------------------------------
void ammocrateUpdateVisibility(Moby* moby)
{
  struct AmmoCratePVar* pvars = (struct AmmoCratePVar*)moby->PVar;

  // hide inactive and broken crates and disable collision
  if (moby->State == AMMOCRATE_STATE_ON && !pvars->Broken) {
    moby->ModeBits &= ~MOBY_MODE_BIT_HIDDEN;
    moby->ModeBits |= MOBY_MODE_BIT_CAN_BE_DAMAGED;
    moby->CollActive = 0;
  } else {
    moby->ModeBits |= MOBY_MODE_BIT_HIDDEN;
    moby->ModeBits &= ~MOBY_MODE_BIT_CAN_BE_DAMAGED;
    moby->CollActive = -1;
  }
}

//--------------------------------------------------------------------------
void ammocrateSetState(Moby* moby, enum AmmoCrateState state)
{
  struct AmmoCratePVar* pvars = (struct AmmoCratePVar*)moby->PVar;

  // reset crate and invalidate hits from the previous cycle
  if (state == AMMOCRATE_STATE_RESET) {
    pvars->Broken = 0;
    pvars->BreakTime = 0;
    ++pvars->Cycle;
    state = AMMOCRATE_STATE_ON;
  }

  // clear pending damage before applying state
  pvars->BreakPending = 0;
  moby->CollDamage = -1;
  mobySetState(moby, state, -1);
  ammocrateUpdateVisibility(moby);
}

//--------------------------------------------------------------------------
void ammocrateBroadcastNewState(Moby* moby, enum AmmoCrateState state)
{
  // create event
  GuberEvent* event = guberCreateEvent(moby, AMMOCRATE_EVENT_SET_STATE);
  if (event) {
    guberEventWrite(event, &state, sizeof(state));

    // wait for the reset event before requesting another respawn
    if (state == AMMOCRATE_STATE_RESET)
      ((struct AmmoCratePVar*)moby->PVar)->BreakPending = 1;
  }
}

//--------------------------------------------------------------------------
void ammocrateUpdate(Moby* moby)
{
  struct AmmoCratePVar* pvars = (struct AmmoCratePVar*)moby->PVar;
  if (!pvars) return;

  // handle reset state set directly by scripts
  if (moby->State == AMMOCRATE_STATE_RESET)
    ammocrateSetState(moby, AMMOCRATE_STATE_RESET);

  // disable damage while inactive
  ammocrateUpdateVisibility(moby);
  if (!MapConfig.State || moby->State != AMMOCRATE_STATE_ON) {
    pvars->BreakPending = 0;
    moby->CollDamage = -1;
    return;
  }

  // handle respawn
  if (pvars->Broken) {
    float elapsed = (u32)((u32)gameGetTime() - (u32)pvars->BreakTime) / (float)TIME_SECOND;
    if (gameAmIHost() && !pvars->BreakPending && pvars->RespawnSeconds > 0 && elapsed >= pvars->RespawnSeconds)
      ammocrateBroadcastNewState(moby, AMMOCRATE_STATE_RESET);

    moby->CollDamage = -1;
    return;
  }

  // only the attacking player's client reports a hit
  MobyColDamage* damage = moby->CollDamage >= 0 ? mobyGetDamage(moby, 0x80481C41, 0) : NULL;
  if (damage && damage->Damager && damage->DamageHp > 0 && !pvars->BreakPending) {
    Player* player = guberMobyGetPlayerDamager(damage->Damager);
    if (playerIsValid(player) && player->IsLocal) {
      GuberEvent* event = guberCreateEvent(moby, AMMOCRATE_EVENT_BREAK);
      if (event) {
        int time = gameGetTime();
        guberEventWrite(event, &pvars->Cycle, sizeof(pvars->Cycle));
        guberEventWrite(event, &time, sizeof(time));
        guberEventWrite(event, &player->PlayerId, sizeof(player->PlayerId));
        pvars->BreakPending = 1;
      }
    }
  }

  moby->CollDamage = -1;
}

//--------------------------------------------------------------------------
struct Guber* ammocrateGetGuber(Moby* moby)
{
  if (moby && moby->OClass == AMMOCRATE_OCLASS && moby->PVar)
    return (Guber*)moby->GuberMoby;

  return NULL;
}

//--------------------------------------------------------------------------
int ammocrateHandleEvent_Break(Moby* moby, GuberEvent* event)
{
  struct AmmoCratePVar* pvars = (struct AmmoCratePVar*)moby->PVar;

  // read event
  int cycle, time, playerId;
  guberEventRead(event, &cycle, sizeof(cycle));
  guberEventRead(event, &time, sizeof(time));
  guberEventRead(event, &playerId, sizeof(playerId));

  // ignore duplicate hits and hits from before a reset
  if (moby->State != AMMOCRATE_STATE_ON || pvars->Broken || cycle != pvars->Cycle) return 0;

  // break crate
  pvars->Broken = 1;
  pvars->BreakTime = time;
  pvars->BreakPending = 0;
  moby->CollDamage = -1;
  mobyPlaySoundByClass(1, 0, moby, AMMOCRATE_OCLASS);
  blowCorn(moby);
  ammocrateUpdateVisibility(moby);

  // spawn ammo drops only for the player who broke the crate
  Player* player = playerGetFromSlot(0);
  if (!playerIsValid(player) || !player->IsLocal || player->PlayerId != playerId) return 0;

  int i;
  for (i = 0; i < pvars->AmmoDropCount && i < MAX_MOB_AMMO_DROPS; ++i) {
    if (!ammodropTryCreateAt(moby)) break;
  }
  return 0;
}

//--------------------------------------------------------------------------
int ammocrateHandleEvent_SetState(Moby* moby, GuberEvent* event)
{
  // read event
  enum AmmoCrateState state;
  guberEventRead(event, &state, sizeof(state));

  if (state >= AMMOCRATE_STATE_OFF && state <= AMMOCRATE_STATE_RESET)
    ammocrateSetState(moby, state);
  return 0;
}

//--------------------------------------------------------------------------
int ammocrateHandleEvent(Moby* moby, GuberEvent* event)
{
  if (!moby || !event || !isInGame() || mobyIsDestroyed(moby)
      || moby->OClass != AMMOCRATE_OCLASS || !moby->PVar)
    return 0;

  switch (event->NetEvent.EventID)
  {
    case AMMOCRATE_EVENT_BREAK: return ammocrateHandleEvent_Break(moby, event);
    case AMMOCRATE_EVENT_SET_STATE: return ammocrateHandleEvent_SetState(moby, event);
  }

  return 0;
}

//--------------------------------------------------------------------------
void ammocrateInit(void)
{
  // use the crate center for native b6 blast occlusion and falloff
  HOOK_JAL(0x003B547C, &ammocrateGetDamageTarget);

  // pass the flail's damage target in t0 instead of the unused null damage input
  // move t0, s1
  HOOK_JAL_OP(0x00434D1C, &ammocrateFlailDamageLine, 0x0220402D);

  // set update function for ammo crates
  Moby* moby = mobyListGetStart();
  while ((moby = mobyFindNextByOClass(moby, AMMOCRATE_OCLASS))) {
    if (!mobyIsDestroyed(moby) && moby->PVar) {

      // set vtable callbacks
      MobyFunctions* functions = mobyGetFunctions(moby);
      if (functions)
        mapInstallMobyFunctions(functions);

      // create guber object
      if (guberGetOrCreateObjectByMoby(moby, -1, 1)) {
        struct AmmoCratePVar* pvars = (struct AmmoCratePVar*)moby->PVar;

        // reset runtime state
        pvars->Broken = 0;
        pvars->BreakTime = 0;
        pvars->BreakPending = 0;
        pvars->Cycle = 0;

        // set update and default state
        moby->PUpdate = &ammocrateUpdate;
        moby->UpdateDist = -1;
        moby->ModeBits &= ~(MOBY_MODE_BIT_DISABLED | MOBY_MODE_BIT_NO_UPDATE | MOBY_MODE_BIT_CAN_BE_AUTO_TARGETED);
        ammocrateSetState(moby, pvars->DefaultState == AMMOCRATE_STATE_OFF
          ? AMMOCRATE_STATE_OFF : AMMOCRATE_STATE_ON);
      }
    }

    ++moby;
  }
}
