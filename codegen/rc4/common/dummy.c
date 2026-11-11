/***************************************************
 * FILENAME :		dummy.c
 * 
 * DESCRIPTION :
 * 		Handles logic for the dummys.
 * 		
 * AUTHOR :			Daniel "Dnawrkshp" Gerendasy
 */

#include <float.h>
#include <tamtypes.h>

#include <libdl/dl.h>
#include <libdl/player.h>
#include <libdl/guber.h>
#include <libdl/pad.h>
#include <libdl/time.h>
#include <libdl/net.h>
#include <libdl/game.h>
#include <libdl/hud.h>
#include <libdl/string.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/stdio.h>
#include <libdl/gamesettings.h>
#include <libdl/dialog.h>
#include <libdl/sound.h>
#include <libdl/patch.h>
#include <libdl/ui.h>
#include <libdl/graphics.h>
#include <libdl/collision.h>
#include <libdl/spawnpoint.h>
#include <libdl/color.h>
#include <libdl/utils.h>
#include <libdl/random.h>
#include "maputils.h"
#include "controller.h"
#include "dummy.h"
#include "common.h"

#if SURVIVAL
#include "mobs/mob.h"
#endif

#if RAIDS
#include "mobs/mob.h"
#include "utils.h"
#include "classes/powerups.h"
#endif

#if DEBUG
#define DLOG(moby, format, ...) if (((struct DummyPVar*)moby->PVar)->Config.Log) { DPRINTF("uid:%d " format, (moby)->UID, ##__VA_ARGS__); }
#else
#define DLOG(moby, format, ...) 
#endif

//--------------------------------------------------------------------------
struct DummyDifficultyConfig* dummyGetDifficultyConfig(Moby* moby)
{
  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  return &pvars->Config.DifficultyConfig;
}

//--------------------------------------------------------------------------
void dummyBroadcastState(Moby* moby, enum DummyState state, float health)
{
	// create event
	GuberEvent * guberEvent = guberCreateEvent(moby, DUMMY_EVENT_SET_STATE);
  if (guberEvent) {
    guberEventWrite(guberEvent, &state, 4);
    guberEventWrite(guberEvent, &health, 4);
  }

  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  pvars->TargetVars.hitPoints = health;
  mobySetState(moby, state, -1);
}

//--------------------------------------------------------------------------
void dummyBroadcastHealth(Moby* moby, float newHealth)
{
	// create event
	GuberEvent * guberEvent = guberCreateEvent(moby, DUMMY_EVENT_SET_HEALTH);
  if (guberEvent) {
    guberEventWrite(guberEvent, &newHealth, 4);
  }

  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  pvars->TargetVars.hitPoints = newHealth;
}

//--------------------------------------------------------------------------
void dummyOnStateChanged(Moby* moby)
{
  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  struct DummyDifficultyConfig* difficultyConfig = dummyGetDifficultyConfig(moby);
  Moby* targetMoby = pvars->Config.TargetMoby;

  switch (moby->State)
  {
    case DUMMY_STATE_DEAD:
    {
#if CONTROLLER
      // trigger OnKilled
      Moby* onKilledMoby = pvars->Config.OnKilledControllerMoby;
      if (onKilledMoby && !mobyIsDestroyed(onKilledMoby) && controllerAmIOwner(onKilledMoby)) {
        controllerBroadcastNewState(onKilledMoby, CONTROLLER_STATE_ACTIVATED);
      }
#endif
      
      // handle death event
      if (pvars->Config.OnDeathType != DUMMY_ON_DEATH_NONE) {
        
        // 
        if (targetMoby && !mobyIsDestroyed(targetMoby)) {

          // explode
          if (pvars->Config.OnDeathType >= DUMMY_ON_DEATH_EXPLODE && difficultyConfig->ExplosionRadius > 0) {
            spawnExplosionDamage(targetMoby->Position, difficultyConfig->ExplosionRadius, 0x80004080, moby, difficultyConfig->ExplosionDamage, 0x00081801);
            DPRINTF("damage %f\n", difficultyConfig->ExplosionDamage);
#if SURVIVAL
            mobReactToExplosionAt(moby, targetMoby->Position, difficultyConfig->ExplosionDamage, difficultyConfig->ExplosionRadius, 0);
#endif
          }

          // blow corn
          if (targetMoby->PClass && pvars->Config.OnDeathType == DUMMY_ON_DEATH_EXPLODE_BLOW_CORN) {
            blowCorn(targetMoby);
          }

          guberMobyDestroy(targetMoby);
        }

        // destroy
        guberMobyDestroy(moby);
      }

      // reset on deactivated
      pvars->TargetVars.hitPoints = difficultyConfig->Health;
      pvars->TargetVars.maxHitPoints = difficultyConfig->Health;
      DLOG(moby, "dead %d\n", gameGetTime());
      break;
    }
    case DUMMY_STATE_DEACTIVATED:
    case DUMMY_STATE_RESET:
    {
      // reset on deactivated
      pvars->TargetVars.hitPoints = difficultyConfig->Health;
      pvars->TargetVars.maxHitPoints = difficultyConfig->Health;
      break;
    }
    case DUMMY_STATE_ACTIVATED:
    {
      break;
    }
  }

}

//--------------------------------------------------------------------------
void dummyDrawHealthbar(Moby* moby)
{
  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  struct DummyDifficultyConfig* difficultyConfig = dummyGetDifficultyConfig(moby);
  float scale = pvars->Config.HealthbarScale;
  float hp = clamp(pvars->TargetVars.hitPoints / difficultyConfig->Health, 0, 1);
  u32 bgColor = 0x80000000;
  u32 frColor = 0x80101010;
  u32 fgColor = hudGetTeamColor(pvars->Config.IsOnEnemyTeam ? TEAM_RED : TEAM_BLUE, 1);

  gfxResetGsRegisters();

  VECTOR pos = {0,0,1,0};
  vector_scale(pos, pos, pvars->Config.HealthbarOffset);
  vector_add(pos, pos, moby->Position);
  gfxHelperDrawBox_WS(pos, 50 * scale + 2, 2 + 5 * scale, frColor, TEXT_ALIGN_MIDDLECENTER);
  gfxHelperDrawBox_WS(pos, 50 * scale, 5 * scale, bgColor, TEXT_ALIGN_MIDDLECENTER);
  gfxHelperDrawBox_WS(pos, 50 * scale * hp, 5 * scale, fgColor, TEXT_ALIGN_MIDDLECENTER);
}

//--------------------------------------------------------------------------
void dummyDrawDamageBubble(Moby* moby, float damage, u32 damageFlags, int isLocal)
{
  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  if (!pvars->Config.DamageBubbles) return;

#if SURVIVAL
  VECTOR pos = {0,0,1,0};
  vector_scale(pos, pos, pvars->TargetVars.targetHeight);
  vector_add(pos, pos, moby->Position);

  if (MapConfig.Functions.ModePushBubbleFunc)
    MapConfig.Functions.ModePushBubbleFunc(pos, pvars->Config.TargetRadius, damage, 0, pvars->Config.IsOnEnemyTeam ? TEAM_YELLOW : TEAM_GREEN);
#elif RAIDS
  int isCrit = pvars->Config.IsOnEnemyTeam && (damageFlags & RAIDS_DAMAGE_FLAG_CRITICAL);
  int isSuperCrit = pvars->Config.IsOnEnemyTeam && (damageFlags & RAIDS_DAMAGE_FLAG_SUPER_CRITICAL);
  int team = TEAM_GREEN;
  if (pvars->Config.IsOnEnemyTeam) {
    team = isSuperCrit ? TEAM_RED
      : isCrit ? TEAM_ORANGE : TEAM_YELLOW;
  }
  float popScale = isSuperCrit ? RAIDS_DAMAGE_BUBBLE_SUPER_CRIT_POP_SCALE
    : isCrit ? RAIDS_DAMAGE_BUBBLE_CRIT_POP_SCALE : 0;

  if (MapConfig.Functions.ModePushDamageBubbleFunc)
    MapConfig.Functions.ModePushDamageBubbleFunc(moby->Position, pvars->Config.TargetRadius, damage, isLocal, team,
      popScale, isSuperCrit ? '!' : 0);
#endif
}

//--------------------------------------------------------------------------
void dummyBroadcastDamage(Moby* moby, Moby* source, float damage, u32 damageFlags)
{
  Player* player = guberMobyGetPlayerDamager(source);
  struct DummyDamageEventArgs args = {
    .Damage = damage,
    .DamageFlags = damageFlags,
    .SourceUID = guberGetUID(source),
    .PlayerUID = player ? guberGetUID(player->PlayerMoby) : -1,
    .SourceOClass = source->OClass
  };
  GuberEvent* event = guberCreateEvent(moby, DUMMY_EVENT_DAMAGE);
  if (event) {
    guberEventWrite(event, &args, sizeof(args));
    ((struct DummyPVar*)moby->PVar)->State.TicksSinceLastDamage = 0;
  }
}

//--------------------------------------------------------------------------
void dummyProcessDamage(Moby* moby)
{
  MobyColDamage* colDamage = moby->CollDamage >= 0 ? mobyGetDamage(moby, 0x80481C41, 0) : NULL;
  float damage = colDamage ? colDamage->DamageHp : 0;
  u32 damageFlags = colDamage ? colDamage->DamageFlags : 0;
  mobyProcessDamage(moby, &damage, colDamage);
  if (!colDamage || !colDamage->Damager || !(damage > 0 && damage <= FLT_MAX)) return;

  // only send message if attacker is local player
  // or if attacker is not player, if I'm the host
  Moby* source = colDamage->Damager;
  Player* player = guberMobyGetPlayerDamager(source);
  if (playerIsValid(player) && !player->IsLocal) return;
  else if (!playerIsValid(player) && !gameAmIHost()) return;

  // check if can be damaged
  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  int damageCooldownTicks = (int)(pvars->Config.DamageCooldownSeconds * TPS);
  if (damageCooldownTicks > 0 && pvars->State.TicksSinceLastDamage <= damageCooldownTicks) return;

#if RAIDS
  // let raids adjust damage based on player stats
  if (player && MapConfig.Functions.ModeProcessPlayerDamageFunc)
    MapConfig.Functions.ModeProcessPlayerDamageFunc(moby, source, &damage, &damageFlags);
#endif

  if (damage > 0 && damage <= FLT_MAX)
    dummyBroadcastDamage(moby, source, damage, damageFlags);
}

//--------------------------------------------------------------------------
void dummyUpdate(Moby* moby)
{
  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  struct DummyDifficultyConfig* difficultyConfig = dummyGetDifficultyConfig(moby);

  // detect when state was changed
  if ((moby->Triggers & 1) == 0) {
    dummyOnStateChanged(moby);
    moby->Triggers |= 1;
  }

  // state changes, host only
  if (gameAmIHost()) {

    // check if completed
    if (moby->State == DUMMY_STATE_ACTIVATED && (pvars->TargetVars.hitPoints <= 0 || !pvars->Config.TargetMoby || mobyIsDestroyed(pvars->Config.TargetMoby))) {
      DLOG(moby, "dummy %08X dead hp:%f\n", (u32)moby, pvars->TargetVars.hitPoints);
      dummyBroadcastState(moby, DUMMY_STATE_DEAD, 0);
    }

    if (moby->State == DUMMY_STATE_RESET) {
      if (gameAmIHost()) dummyBroadcastState(moby, DUMMY_STATE_ACTIVATED, difficultyConfig->Health);
      return;
    }
  }

  // if not active, disable
  if (moby->State != DUMMY_STATE_ACTIVATED) {
    moby->ModeBits &= ~(MOBY_MODE_BIT_CAN_BE_AUTO_TARGETED | MOBY_MODE_BIT_CAN_BE_DAMAGED);
    moby->CollActive = -1;
    return;
  }
  
#if RAIDS
  // require active mission or hub world
  if (!missionIsActive() && !isOnHubWorld()) return;
#endif

  // increment ticks since last damage
  ++pvars->State.TicksSinceLastDamage;

  // copy target moby
  Moby* targetMoby = pvars->Config.TargetMoby;
  if (pvars->Config.IsOnEnemyTeam && pvars->Config.Targetable) moby->ModeBits |= MOBY_MODE_BIT_CAN_BE_AUTO_TARGETED;
  moby->ModeBits |= MOBY_MODE_BIT_CAN_BE_DAMAGED;
  moby->ModeBits &= ~MOBY_MODE_BIT_NO_POST_UPDATE;
  vector_copy(moby->Position, targetMoby->Position);
  vector_copy(moby->LSphere, targetMoby->LSphere);
  vector_copy(moby->BSphere, targetMoby->BSphere);
  memcpy(moby->M0_03, targetMoby->M0_03, 0x40);
  moby->Scale = targetMoby->Scale;
  moby->CollData = targetMoby->CollData;
  moby->CollActive = 0;
  moby->PClass = targetMoby->PClass;
  moby->MClass = targetMoby->MClass;
  moby->AnimSeq = targetMoby->AnimSeq;
  moby->AnimSeqId = moby->LSeq = targetMoby->AnimSeqId;
  targetMoby->CollActive = -1;

  // need collision
  if (!moby->CollData) {
    void* collMobyPtr = mobyGetClassPtr(MOBY_ID_HEALTH_BOX_MULT);
    if (collMobyPtr) moby->CollData = *(void**)((u32)collMobyPtr + 0x10);
  }

  // register target if friendly and targetable
#if RAIDS || SURVIVAL
  if (!pvars->Config.IsOnEnemyTeam && pvars->Config.MobTargetType != DUMMY_MOB_AGGRO_IGNORE) {
    mobRegisterTarget(moby);
  }
#endif

  // healthbar
  if (pvars->Config.Healthbar) {
    gfxRegisterDrawFunction((void**)0x0022251C, (gfxDrawFuncDef*)&dummyDrawHealthbar, moby);
  }

  dummyProcessDamage(moby);
  moby->CollDamage = -1;
}

//--------------------------------------------------------------------------
void dummyOnGuberCreated(Moby* moby)
{
  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  struct DummyDifficultyConfig* difficultyConfig = dummyGetDifficultyConfig(moby);

  moby->PUpdate = &dummyUpdate;
  moby->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE | MOBY_MODE_BIT_HAS_SPECIAL_VARS;
  moby->Bolts = -1; // can damage players

  // update moby target ref
  pvars->Config.TargetMoby = mobyGetFromIdxOrNull((int)pvars->Config.TargetMoby);
  pvars->Config.OnHitControllerMoby = mobyGetFromIdxOrNull((int)pvars->Config.OnHitControllerMoby);
  pvars->Config.OnKilledControllerMoby = mobyGetFromIdxOrNull((int)pvars->Config.OnKilledControllerMoby);

  pvars->TargetVarsPtr = &pvars->TargetVars;
  pvars->FlashVarsPtr = &pvars->FlashVars;
  pvars->TargetVars.hitPoints = difficultyConfig->Health;
  pvars->TargetVars.maxHitPoints = difficultyConfig->Health;
  pvars->TargetVars.targetHeight = pvars->Config.TargetHeight;
  pvars->TargetVars.targetRadiusIn8ths = (u8)(pvars->Config.TargetRadius * 8);
  pvars->TargetVars.team = pvars->Config.IsOnEnemyTeam ? TEAM_WHITE : TEAM_BLUE;

  struct Guber* guber = guberGetObjectByMoby(moby);
  ((GuberMoby*)guber)->TeamNum = pvars->TargetVars.team;

  mobySetState(moby, pvars->Config.DefaultState, -1);

  DLOG(moby, "DUMMY %08X found target %08X\n", (u32)moby, (u32)pvars->Config.TargetMoby);
}

//--------------------------------------------------------------------------
int dummyHandleEvent_SetState(Moby* moby, GuberEvent* event)
{
  int state;
  float health;
  if (!moby || !moby->PVar)
    return 0;

  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  
	// read event
	guberEventRead(event, &state, 4);
	guberEventRead(event, &health, 4);
  pvars->TargetVars.hitPoints = health;
  mobySetState(moby, state, -1);
  return 0;
}

//--------------------------------------------------------------------------
int dummyHandleEvent_SetHealth(Moby* moby, GuberEvent* event)
{
  float health;
  if (!moby || !moby->PVar)
    return 0;

  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
  
	// read event
	guberEventRead(event, &health, 4);

  // float dh = health - pvars->TargetVars.hitPoints;
  pvars->TargetVars.hitPoints = health;
  return 0;
}

//--------------------------------------------------------------------------
int dummyHandleEvent_Damage(Moby* moby, GuberEvent* event)
{
  struct DummyDamageEventArgs args;
  guberEventRead(event, &args, sizeof(args));
  if (moby->State != DUMMY_STATE_ACTIVATED || !(args.Damage > 0 && args.Damage <= FLT_MAX)) return 0;

  // get damager moby
  Player* player = playerGetFromUID(args.PlayerUID);
  Moby* source = player ? player->PlayerMoby : NULL;
  Guber* sourceGuber = guberGetObjectByUID(args.SourceUID);
  if (sourceGuber && sourceGuber->VTable && sourceGuber->VTable->GetMoby) {
    Moby* sourceMoby = sourceGuber->VTable->GetMoby(sourceGuber);
    if (sourceMoby && !mobyIsDestroyed(sourceMoby)) source = sourceMoby;
  }

  // apply damage and check for death
  struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
#if RAIDS
  float appliedDamage = minf(maxf(0, pvars->TargetVars.hitPoints), args.Damage);
#endif
  pvars->TargetVars.hitPoints = maxf(0, pvars->TargetVars.hitPoints - args.Damage);
#if RAIDS
  if (pvars->Config.IsOnEnemyTeam) {
    int weaponId = getWeaponIdFromDamageSource(getDamageSourceFromOClass(args.SourceOClass));
    powerupsOnTargetDamaged(player, moby, weaponId, appliedDamage);
  }
#endif
  pvars->State.TicksSinceLastDamage = 0;
  if (pvars->TargetVars.hitPoints == 0) {
    mobySetState(moby, DUMMY_STATE_DEAD, -1);
#if CONTROLLER
    Moby* onKilledMoby = pvars->Config.OnKilledControllerMoby;
    if (onKilledMoby && !mobyIsDestroyed(onKilledMoby) && controllerAmIOwner(onKilledMoby))
      controllerSetTriggerMoby(onKilledMoby, source);
#endif
  }

#if CONTROLLER
  Moby* onHitMoby = pvars->Config.OnHitControllerMoby;
  if (onHitMoby && !mobyIsDestroyed(onHitMoby) && controllerAmIOwner(onHitMoby)) {
    controllerSetTriggerMoby(onHitMoby, source);
    controllerBroadcastNewState(onHitMoby, CONTROLLER_STATE_ACTIVATED);
  }
#endif
  
  dummyDrawDamageBubble(moby, args.Damage, args.DamageFlags, player && player->IsLocal);
  return 0;
}

//--------------------------------------------------------------------------
struct Guber* dummyGetGuber(Moby* moby)
{
	if (moby->OClass == DUMMY_OCLASS && moby->PVar)
		return moby->Guber;
	
	return 0;
}

//--------------------------------------------------------------------------
int dummyHandleEvent(Moby* moby, GuberEvent* event)
{
	if (!moby || !event)
		return 0;

	if (isInGame() && !mobyIsDestroyed(moby) && moby->OClass == DUMMY_OCLASS && moby->PVar) {
		u32 eventId = event->NetEvent.EventID;

		switch (eventId)
		{
      case DUMMY_EVENT_DAMAGE: { return dummyHandleEvent_Damage(moby, event); }
      case DUMMY_EVENT_SET_STATE: { return dummyHandleEvent_SetState(moby, event); }
      case DUMMY_EVENT_SET_HEALTH: { return dummyHandleEvent_SetHealth(moby, event); }
			default:
			{
				DLOG(moby, "unhandle dummy event %d\n", eventId);
				break;
			}
		}
	}

	return 0;
}

//--------------------------------------------------------------------------
int dummyMineCanAcquireTarget(Moby* moby)
{
  if (!moby || !moby->Guber) return 0;

  // Dummies inherit their visible object's PClass, which can be scenery.
  if (moby->OClass == DUMMY_OCLASS) {
    struct DummyPVar* pvars = (struct DummyPVar*)moby->PVar;
    return pvars && moby->State == DUMMY_STATE_ACTIVATED
        && pvars->Config.IsOnEnemyTeam && pvars->Config.Targetable
        && pvars->TargetVars.hitPoints > 0 && pvars->Config.TargetMoby
        && !mobyIsDestroyed(pvars->Config.TargetMoby);
  }

  // Preserve the native category filter for every other target.
  if (!moby->PClass) return 0;
  int category = *(u8*)((u32)moby->PClass + 0x46);
  return category == 5 || category == 0xD || category == 1 || category == 0x10;
}

//--------------------------------------------------------------------------
void dummyStart(void)
{

}

//--------------------------------------------------------------------------
void dummyInit(void)
{
  Moby* temp = mobySpawn(DUMMY_OCLASS, 0);
  if (!temp)
    return;

  // set vtable callbacks
  MobyFunctions* mobyFunctionsPtr = mobyGetFunctions(temp);
  if (mobyFunctionsPtr) {
    mapInstallMobyFunctions(mobyFunctionsPtr);
    DPRINTF("DUMMY oClass:%04X mClass:%02X func:%08X getGuber:%08X handleEvent:%08X\n", temp->OClass, temp->MClass, (u32)mobyFunctionsPtr, (u32)mobyFunctionsPtr->GetGuberObject, (u32)mobyFunctionsPtr->MobyEventHandler);
  }
  mobyDestroy(temp);
  
  // create gubers for dummys
  Moby* moby = mobyListGetStart();
	while ((moby = mobyFindNextByOClass(moby, DUMMY_OCLASS)))
	{
		if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct Guber* guber = guberGetOrCreateObjectByMoby(moby, -1, 1);
      DLOG(moby, "found dummy %08X %08X\n", (u32)moby, (u32)guber);
      if (guber) {
        dummyOnGuberCreated(moby);
      }
    }

		++moby;
	}

  // Mine acquisition's Guber/category gate, including its loop back-edge.
  // Keep the native exclusion at 0x003CCEF8 and subsequent team/range/LOS checks.
  // These sites are in code.0006 and reload with the map.
  HOOK_JAL_OP(0x003CCEC8, &dummyMineCanAcquireTarget, 0x0200202D); // move a0, s0
  POKE_U32(0x003CCED0, 0x104000AA); // beq v0, zero, 0x003CD17C (next target)
  POKE_U32(0x003CCED4, 0); // branch delay slot
  POKE_U32(0x003CCED8, 0x10000007); // b 0x003CCEF8 (eligible target)
  POKE_U32(0x003CCEDC, 0); // branch delay slot

  DPRINTF("dummy pvar size %d\n", sizeof(struct DummyPVar));
}
