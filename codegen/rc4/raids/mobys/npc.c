/***************************************************
 * FILENAME :		npc.c
 * 
 * DESCRIPTION :
 * 		Handles logic for the NPC controller.
 * 		
 * AUTHOR :			Daniel "Dnawrkshp" Gerendasy
 */

#include <libdl/stdio.h>
#include <libdl/math.h>
#include <libdl/game.h>
#include <libdl/collision.h>
#include <libdl/graphics.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/random.h>
#include <libdl/sha1.h>
#include <libdl/hud.h>
#include <libdl/radar.h>
#include <libdl/color.h>
#include <libdl/spawnpoint.h>

#include "game.h"
#include "mobs/mob.h"
#include "controller.h"
#include "mobys/npc.h"
#include "voicebox.h"
#include "pathfind.h"
#include "mobys/spawner.h"
#include "utils.h"
#include "common.h"
#include "shared.h"

#if DEBUG
#define DLOG(moby, format, ...) if (npcGetPVars(moby)->Parameters.Log) { DPRINTF("%08X:%d " format, (u32)(moby), (moby)->UID, ##__VA_ARGS__); }
#else
#define DLOG(moby, format, ...) 
#endif

int npcInitialized = 0;

void npcPreUpdate(Moby* moby);
void npcPostUpdate(Moby* moby);
void npcPostDraw(Moby* moby);
void npcMove(Moby* moby);
void npcOnSpawn(Moby* moby, VECTOR position, float yaw, u32 spawnFromUID, char random, struct MobSpawnEventArgs* e);
void npcOnDestroy(Moby* moby, int killedByPlayerId, enum MobDamageSource source);
void npcOnDamage(Moby* moby, struct MobDamageEventArgs* e);
int npcOnLocalDamage(Moby* moby, struct MobLocalDamageEventArgs* e);
void npcOnStateUpdate(Moby* moby, struct MobStateUpdateEventArgs* e);
Moby* npcGetNextTarget(Moby* moby);
int npcGetPreferredAction(Moby* moby, int * delayTicks);
void npcDoAction(Moby* moby);
void npcDoDamage(Moby* moby, float radius, float amount, int damageFlags, int friendlyFire);
void npcForceLocalAction(Moby* moby, int action);
short npcGetArmor(Moby* moby);
int npcIsAttacking(Moby* moby);
int npcCanNonOwnerTransitionToAction(Moby* moby, int action);
int npcShouldForceStateUpdateOnAction(Moby* moby, int action);

int npcIsRoaming(struct NpcPVar* pvars);
int npcIsIdling(struct NpcPVar* pvars);

struct MobVTable NpcVTable = {
  .Create = NULL,
  .PreUpdate = &npcPreUpdate,
  .PostUpdate = &npcPostUpdate,
  .PostDraw = &npcPostDraw,
  .Move = &npcMove,
  .OnSpawn = &npcOnSpawn,
  .OnDestroy = &npcOnDestroy,
  .OnDamage = &npcOnDamage,
  .OnLocalDamage = &npcOnLocalDamage,
  .OnStateUpdate = &npcOnStateUpdate,
  .OnCustomEvent = &dialogSequenceHandleEvent,
  .GetNextTarget = &npcGetNextTarget,
  .GetPreferredAction = &npcGetPreferredAction,
  .ForceLocalAction = &npcForceLocalAction,
  .DoAction = &npcDoAction,
  .DoDamage = &npcDoDamage,
  .GetArmor = &npcGetArmor,
  .IsAttacking = &npcIsAttacking,
  .CanNonOwnerTransitionToAction = &npcCanNonOwnerTransitionToAction,
  .ShouldForceStateUpdateOnAction = &npcShouldForceStateUpdateOnAction,
};

//--------------------------------------------------------------------------
struct NpcPVar* npcGetPVars(Moby* moby)
{
  return (struct NpcPVar*)(moby->PVar - OFFSET_OF(struct NpcPVar, Mob));
}

//--------------------------------------------------------------------------
struct NpcDifficultyConfig* npcGetDifficultyConfig(Moby* moby)
{
  struct NpcPVar* pvars = npcGetPVars(moby);
  int stars = MapConfig.State ? MapConfig.State->DifficultyStars : 0;

  return &pvars->Parameters.DifficultyConfigs[stars];
}

//--------------------------------------------------------------------------
void npcDrawHealthbar(Moby* moby)
{
  struct NpcPVar* pvars = npcGetPVars(moby);
  struct NpcDifficultyConfig* difficultyConfig = npcGetDifficultyConfig(moby);
  float scale = 1;
  float maxHp = difficultyConfig->HealthMult * pvars->Parameters.Health;
  float hp = clamp(pvars->Mob.TargetVars.hitPoints / maxHp, 0, 1);
  u32 bgColor = 0x80000000;
  u32 frColor = 0x80101010;
  u32 fgColor = hudGetTeamColor(pvars->Parameters.IsOnEnemyTeam ? TEAM_RED : TEAM_BLUE, 1);

  gfxResetGsRegisters();

  VECTOR pos = {0,0,1,0};
  vector_scale(pos, pos, pvars->Parameters.HealthbarOffset);
  vector_add(pos, pos, moby->Position);
  gfxHelperDrawBox_WS(pos, 50 * scale + 2, 2 + 5 * scale, frColor, TEXT_ALIGN_MIDDLECENTER);
  gfxHelperDrawBox_WS(pos, 50 * scale, 5 * scale, bgColor, TEXT_ALIGN_MIDDLECENTER);
  gfxHelperDrawBox_WS(pos, 50 * scale * hp, 5 * scale, fgColor, TEXT_ALIGN_MIDDLECENTER);
}

//--------------------------------------------------------------------------
void npcTransAnimLerp(Moby* moby, int animId, int lerpFrames, float startOff)
{
  struct NpcPVar* pvars = npcGetPVars(moby);
  Moby* targetMoby = pvars->Parameters.NpcMoby;
	if (targetMoby->AnimSeqId != animId) {
		mobyAnimTransition(targetMoby, animId, lerpFrames, startOff);

		pvars->Mob.MobVars.AnimationReset = 1;
		pvars->Mob.MobVars.AnimationLooped = 0;
	} else {
		
		// get current t
		// if our stored start is uninitialized, then set current t as start
		float t = targetMoby->AnimSeqT;
		float end = *(u8*)((u32)targetMoby->AnimSeq + 0x10) - (float)(lerpFrames * 0.5);
		if (t >= end && pvars->Mob.MobVars.AnimationReset) {
			pvars->Mob.MobVars.AnimationLooped++;
			pvars->Mob.MobVars.AnimationReset = 0;
		} else if (t < end) {
			pvars->Mob.MobVars.AnimationReset = 1;
		}
	}
}

//--------------------------------------------------------------------------
void npcTransAnim(Moby* moby, int animId, float startOff)
{
  //DLOG(moby, "npc trans anim %08X => %d\n", (u32)moby, animId);
	npcTransAnimLerp(moby, animId, 10, startOff);
}

//--------------------------------------------------------------------------
int npcGetCurrentAnimId(Moby* moby)
{
  struct NpcPVar* pvars = npcGetPVars(moby);
  return pvars->Parameters.NpcMoby->AnimSeqId;
}

//--------------------------------------------------------------------------
#if VOICEBOX
void npcUpdateVoicebox(Moby* moby)
{
  struct NpcPVar* pvars = npcGetPVars(moby);
  Moby* voicebox = pvars->Parameters.VoiceboxMoby;
  if (!voicebox || mobyIsDestroyed(voicebox) || voicebox->OClass != VOICEBOX_OCLASS || !voicebox->PVar)
    return;

  struct VoiceboxPVar* voice = voicebox->PVar;
  if (!voice->LocalOnly || !voice->State.Initialized)
    return;

  // local speech follows the listener independently of the npc's shared target
  Player* player = playerGetFromSlot(0);
  int inRange = moby->State != NPC_STATE_OFF && moby->State != NPC_STATE_DIE
    && playerIsValid(player) && !playerIsDead(player)
    && vector_distance(player->PlayerPosition, moby->Position) <= pvars->Parameters.InteractRange;
  if (inRange) {
    // returning before the current line finishes cancels the pending stop
    voice->State.StopAfterPlayback = 0;
    if (voicebox->State == VOICEBOX_STATE_OFF)
      mobySetState(voicebox, VOICEBOX_STATE_ON, -1);
  } else {
    voiceboxStopAfterCurrentAudio(voicebox);
  }
}
#endif

//--------------------------------------------------------------------------
void npcPreUpdate(Moby* moby)
{
  if (!moby || !moby->PVar)
    return;
    
  struct NpcPVar* pvars = npcGetPVars(moby);

  // maintain this npc's conversation and nominate local dialog focus
  dialogSequenceNpcUpdate(moby);

  // nearby targets switch idle npcs into looking without proximity controllers
  if ((moby->State == NPC_STATE_IDLE || moby->State == NPC_STATE_LOOK_AT_TARGET)
      && pvars->Mob.MobVars.Action != NPC_ACTION_DIE) {
    int state = npcGetNextTarget(moby) ? NPC_STATE_LOOK_AT_TARGET : NPC_STATE_IDLE;
    if (moby->State != state)
      mobySetState(moby, state, -1);
  }

#if VOICEBOX
  npcUpdateVoicebox(moby);
#endif

  // decrement path target pos ticker
  decTimerU8(&pvars->Mob.MobVars.MoveVars.PathTicks);
  decTimerU8(&pvars->Mob.MobVars.MoveVars.PathCheckNearAndSeeTargetTicks);
  decTimerU8(&pvars->Mob.MobVars.MoveVars.PathCheckSkipEndTicks);
  decTimerU8(&pvars->Mob.MobVars.MoveVars.PathNewTicks);
  pvars->Mob.MobVars.ScoutCooldownTicks = 0;
  
  // update bangles
  Moby* targetMoby = pvars->Parameters.NpcMoby;
  if (targetMoby) {
    targetMoby->Bangles = npcGetArmor(moby);
  }

  // register target if friendly and targetable
  if (!pvars->Parameters.IsOnEnemyTeam && pvars->Parameters.MobTargetType != NPC_MOB_AGGRO_IGNORE) {
    mobRegisterTarget(moby);
  }

  // healthbar
  if (pvars->Parameters.Healthbar) {
    gfxRegisterDrawFunction((void**)0x0022251C, (gfxDrawFuncDef*)&npcDrawHealthbar, moby);
  }

  mobPreUpdate(moby);
}

//--------------------------------------------------------------------------
void npcPostUpdate(Moby* moby)
{
  if (!moby || !moby->PVar)
    return;
    
  struct NpcPVar* pvars = npcGetPVars(moby);
  Moby* targetMoby = pvars->Parameters.NpcMoby;

  // increment
  ++pvars->Parameters.TicksSinceLastDamage;

  // reset to start
  if (pvars->Mob.MobVars.Respawn && gameAmIHost()) {
    vector_copy(moby->Position, pvars->Parameters.SpawnPosition);
    vector_copy(pvars->Mob.MobVars.MoveVars.NextPosition, pvars->Parameters.SpawnPosition);
    vector_copy(pvars->Mob.MobVars.MoveVars.LastPosition, pvars->Parameters.SpawnPosition);
    vector_write(pvars->Mob.MobVars.MoveVars.Velocity, 0);
    pvars->Mob.MobVars.Respawn = 0;
    pvars->Mob.MobVars.Dirty = 1;
    pvars->Mob.MobVars.MoveVars.IsStuck = 0;
    pvars->Mob.MobVars.MoveVars.StuckCounter = 0;
  }

  // adjust animSpeed by speed and by animation
  float baseAnimSpeed = pvars->Parameters.AnimSpeed;
	float animSpeed = baseAnimSpeed * pvars->Parameters.WalkAnim.Speed;
  int curAnimId = npcGetCurrentAnimId(moby);
  if (pvars->Mob.MobVars.Action == NPC_ACTION_JUMP && curAnimId == pvars->Parameters.JumpAnim.Id) {
    animSpeed = baseAnimSpeed * pvars->Parameters.JumpAnim.Speed * (1 - powf(moby->AnimSeqT / pvars->Parameters.JumpAnim.Length, 2));
    if (pvars->Mob.MobVars.MoveVars.Grounded) {
      animSpeed = baseAnimSpeed;
    }
  } else if (npcIsIdling(pvars)) {
    animSpeed = baseAnimSpeed * pvars->Parameters.IdleAnim.Speed;
  } else if (pvars->Mob.MobVars.Action == NPC_ACTION_TALK) {
    animSpeed = baseAnimSpeed * pvars->Parameters.TalkAnim.Speed;
  } else if (pvars->Mob.MobVars.Action == NPC_ACTION_CYCLE_ANIMATIONS) {
    animSpeed = baseAnimSpeed;
  } else if (pvars->Mob.MobVars.Action == NPC_ACTION_DIE) {
    animSpeed = pvars->Parameters.DeathAnim.Speed;
  }

  targetMoby->AnimSpeed = animSpeed;
  
  // move to target
  vector_copy(targetMoby->Position, moby->Position);
  vector_copy(targetMoby->Rotation, moby->Rotation);

  // update attached moby
  if (pvars->Parameters.AttachedMoby && !mobyIsDestroyed(pvars->Parameters.AttachedMoby)) {
    vector_add(pvars->Parameters.AttachedMoby->Position, moby->Position, pvars->Parameters.AttachedMobyOffset);
    pvars->Parameters.AttachedMoby->Rotation[2] = moby->Rotation[2] + pvars->Parameters.AttachedMobyYawOffset;
  } else if (pvars->Parameters.AttachedMoby) {
    pvars->Parameters.AttachedMoby = NULL;
  }

  // update attached cuboid
  if (pvars->Parameters.AttachedCuboidIdx >= 0) {
    SpawnPoint* sp = spawnPointGet(pvars->Parameters.AttachedCuboidIdx);
    vector_add(&sp->M0[12], moby->Position, pvars->Parameters.AttachedCuboidOffset);
  }
}

//--------------------------------------------------------------------------
void npcPostDraw(Moby* moby)
{
  if (!moby || !moby->PVar)
    return;
    
  //struct NpcPVar* pvars = npcGetPVars(moby);
  //u32 color = NPC_LOD_COLOR | (moby->Opacity << 24);
  //mobPostDrawQuad(moby, 127, color, 0);
}

//--------------------------------------------------------------------------
void npcMove(Moby* moby)
{
  if (moby->State == NPC_STATE_OFF) return;
  
	struct NpcPVar* pvars = npcGetPVars(moby);
  if (pvars->Parameters.Speed == 0) return;

  // ignore the attached moby during movement collision checks
  Moby* attachedMoby = pvars->Parameters.AttachedMoby;
  int attachedCollActive = 0;
  if (attachedMoby && !mobyIsDestroyed(attachedMoby)) {
    attachedCollActive = attachedMoby->CollActive;
    attachedMoby->CollActive = -1;
  } else {
    attachedMoby = NULL;
  }

  mobMove(moby);

  if (attachedMoby)
    attachedMoby->CollActive = attachedCollActive;
}

//--------------------------------------------------------------------------
void npcOnSpawn(Moby* moby, VECTOR position, float yaw, u32 spawnFromUID, char random, struct MobSpawnEventArgs* e)
{
	struct NpcPVar* pvars = npcGetPVars(moby);
  struct NpcDifficultyConfig* difficultyConfig = npcGetDifficultyConfig(moby);

  // targeting
	pvars->Mob.TargetVars.targetHeight = pvars->Parameters.TargetHeight;
	pvars->Mob.TargetVars.team = pvars->Parameters.IsOnEnemyTeam ? TEAM_WHITE : TEAM_BLUE;
  pvars->Mob.TargetVars.targetRadiusIn8ths = (u8)(pvars->Parameters.TargetRadius * 8);
  pvars->Mob.TargetVars.hitPoints = pvars->Parameters.Health * difficultyConfig->HealthMult;
  pvars->Mob.TargetVars.maxHitPoints = pvars->Mob.TargetVars.hitPoints;
  pvars->Mob.MobVars.BlipType = pvars->Parameters.BlipType;
  pvars->Mob.MobVars.BlipTeam = pvars->Parameters.Team;

  // 
  struct Guber* guber = guberGetObjectByMoby(moby);
  ((GuberMoby*)guber)->TeamNum = pvars->Mob.TargetVars.team;

  // default move step
  pvars->Mob.MobVars.MoveVars.MoveStep = MOB_MOVE_SKIP_TICKS;
  vector_copy(pvars->Mob.MobVars.MoveVars.TargetPosition, moby->Position);
}

//--------------------------------------------------------------------------
void npcOnDestroy(Moby* moby, int killedByPlayerId, enum MobDamageSource source)
{
  dialogSequenceNpcClearFocus(moby);
  if (!moby || !moby->PVar)
    return;

  struct NpcPVar* pvars = npcGetPVars(moby);

#if CONTROLLER
  // trigger killed controller
  if (pvars->Parameters.OnKilledControllerMoby && !mobyIsDestroyed(pvars->Parameters.OnKilledControllerMoby)) {
    Guber* lastHitByGuber = guberGetObjectByUID(pvars->Mob.MobVars.LastHitBy);
    Moby* lastHitByMoby = NULL;
    if (lastHitByGuber)
      lastHitByMoby = lastHitByGuber->VTable->GetMoby(lastHitByGuber);

    controllerSetTriggerMoby(pvars->Parameters.OnKilledControllerMoby, lastHitByMoby);
    controllerBroadcastNewState(pvars->Parameters.OnKilledControllerMoby, CONTROLLER_STATE_ACTIVATED);
  }
#endif

  // handle death event
  Moby* npcMoby = pvars->Parameters.NpcMoby;
  Moby* attachedMoby = pvars->Parameters.AttachedMoby;
  if (pvars->Parameters.OnDeathType != NPC_ON_DEATH_NONE) {

    if (npcMoby && !mobyIsDestroyed(npcMoby)) {

      // blow corn
      if (npcMoby->PClass && pvars->Parameters.OnDeathType == NPC_ON_DEATH_BLOW_CORN) {
        blowCorn(npcMoby);
      }

      guberMobyDestroy(npcMoby);
    }
    
    if (pvars->Parameters.DeathToAttachedMoby && attachedMoby && !mobyIsDestroyed(attachedMoby)) {

      // blow corn
      if (attachedMoby->PClass && pvars->Parameters.OnDeathType == NPC_ON_DEATH_BLOW_CORN) {
        blowCorn(attachedMoby);
      }

      guberMobyDestroy(attachedMoby);
    }
  }
}

//--------------------------------------------------------------------------
void npcOnDamage(Moby* moby, struct MobDamageEventArgs* e)
{
  struct NpcPVar* pvars = npcGetPVars(moby);
	float damage = e->DamageQuarters / 4.0;
  float newHp = pvars->Mob.MobVars.Health - damage;

	int canFlinch = pvars->Mob.MobVars.FlinchCooldownTicks == 0;

#if ALWAYS_FLINCH
  canFlinch = 1;
#endif

  //int isShock = e->DamageFlags & 0x40;
  int isShortFreeze = e->DamageFlags & RAIDS_DAMAGE_FLAG_SHORT_FREEZE;

#if CONTROLLER
  // trigger hit controller
  if (pvars->Parameters.OnHitControllerMoby && !mobyIsDestroyed(pvars->Parameters.OnHitControllerMoby)) {
    Guber* lastHitByGuber = guberGetObjectByUID(e->SourceUID);
    Moby* lastHitByMoby = NULL;
    if (lastHitByGuber)
      lastHitByMoby = lastHitByGuber->VTable->GetMoby(lastHitByGuber);

    controllerSetTriggerMoby(pvars->Parameters.OnHitControllerMoby, lastHitByMoby);
    controllerBroadcastNewState(pvars->Parameters.OnHitControllerMoby, CONTROLLER_STATE_ACTIVATED);
  }
#endif

	// destroy
	if (newHp <= 0) {
    npcForceLocalAction(moby, NPC_ACTION_DIE);
	}

	// knockback
  // npcs always have knockback
  if (e->Knockback.Power < 3) e->Knockback.Power = 3;
	if (e->Knockback.Power > 0 && (canFlinch || e->Knockback.Force))
	{
		memcpy(&pvars->Mob.MobVars.Knockback, &e->Knockback, sizeof(struct Knockback));
	}

  // flinch
	if (mobAmIOwner(moby))
	{
		//float damageRatio = damage / pvars->Mob.MobVars.Config.Health;
    //float powerFactor = NPC_FLINCH_PROBABILITY_PWR_FACTOR * e->Knockback.Power;

    // auto aggro
    if (!pvars->Mob.MobVars.MoveVars.Target) {
      Guber * guber = guberGetObjectByUID(e->SourceUID);
      Moby* moby = guber ? guber->VTable->GetMoby(guber) : NULL;
      Player* target = mobyGetPlayer(moby);
      if (target) {
        Moby* targetMoby = playerGetTargetMoby(target);
        if (targetMoby) {
          pvars->Mob.MobVars.MoveVars.Target = targetMoby;
          pvars->Mob.MobVars.Dirty = 1;
        }
      }
    }
	}

  // short freeze
  if (isShortFreeze && pvars->Mob.MobVars.SlowTicks < MOB_SHORT_FREEZE_DURATION_TICKS) {
    pvars->Mob.MobVars.SlowTicks = MOB_SHORT_FREEZE_DURATION_TICKS;
    mobResetMoveStep(moby);
  }
}

//--------------------------------------------------------------------------
int npcOnLocalDamage(Moby* moby, struct MobLocalDamageEventArgs* e)
{
  struct NpcPVar* pvars = npcGetPVars(moby);

  int damageCooldownTicks = (int)(pvars->Parameters.DamageCooldownSeconds * TPS);
  if (pvars->Parameters.TicksSinceLastDamage < damageCooldownTicks) {
    return 0;
  }

  pvars->Parameters.TicksSinceLastDamage = 0;
  return 1;
}

//--------------------------------------------------------------------------
void npcOnStateUpdate(Moby* moby, struct MobStateUpdateEventArgs* e)
{
  mobOnStateUpdate(moby, e);
}

//--------------------------------------------------------------------------
Moby* npcGetNextTarget(Moby* moby)
{
  struct NpcPVar* pvars = npcGetPVars(moby);

  if (moby->State == NPC_STATE_OFF || moby->State == NPC_STATE_DIE)
    return NULL;

  // conversations override the configured target and normal movement state
  Moby* target = dialogSequenceGetTarget(pvars->Dialog.ActiveSequence);
  if (target)
    return target;

  if (moby->State == NPC_STATE_IDLE || moby->State == NPC_STATE_LOOK_AT_TARGET
      || moby->State == NPC_STATE_WALK_TO_TARGET) {
    target = pvars->Parameters.TargetMoby;
  }

  if (!target || mobyIsDestroyed(target))
    return NULL;

  // walking keeps its destination while idle and looking require a nearby target
  if ((moby->State == NPC_STATE_IDLE || moby->State == NPC_STATE_LOOK_AT_TARGET)
      && vector_distance(moby->Position, target->Position) > pvars->Parameters.InteractRange)
    return NULL;

  return target;
}

//--------------------------------------------------------------------------
int npcIsTalking(struct NpcPVar* pvars)
{
  Moby* voicebox = pvars->Parameters.VoiceboxMoby;
  if (pvars->Mob.MobVars.Action == NPC_ACTION_DIE) return 0;

  // talk while dialogue text is still appearing
  if (dialogSequenceIsPlaying(pvars->Dialog.ActiveSequence))
    return 1;

  return voicebox && !mobyIsDestroyed(voicebox) && voicebox->OClass == VOICEBOX_OCLASS
    && voicebox->PVar && voicebox->State == VOICEBOX_STATE_PLAYING;
}

//--------------------------------------------------------------------------
int npcGetPreferredAction(Moby* moby, int * delayTicks)
{
	struct NpcPVar* pvars = npcGetPVars(moby);
	VECTOR t;

  // pause normal actions while voice or dialogue text is playing
  if (moby->State != NPC_STATE_OFF && npcIsTalking(pvars))
    return NPC_ACTION_TALK;

  switch (moby->State)
  {
    case NPC_STATE_OFF: return -1;
    case NPC_STATE_IDLE: return NPC_ACTION_IDLE;
    case NPC_STATE_LOOK_AT_TARGET: return NPC_ACTION_LOOK_AT_TARGET;
    case NPC_STATE_CYCLE_ANIMATIONS: return NPC_ACTION_CYCLE_ANIMATIONS;
  }

	if (pvars->Mob.MobVars.Action == NPC_ACTION_JUMP && pvars->Mob.MobVars.CurrentActionForTicks > 1 && pvars->Mob.MobVars.MoveVars.Grounded) {
		return NPC_ACTION_WALK;
  }

  // jump if we've hit a slope and are grounded
  if (pvars->Mob.MobVars.MoveVars.Grounded && pvars->Mob.MobVars.MoveVars.HitWall && pvars->Mob.MobVars.MoveVars.WallSlope > NPC_MAX_WALKABLE_SLOPE) {
    return NPC_ACTION_JUMP;
  }

  // jump if we've hit a jump point on the path
  if (pvars->Mob.MobVars.MoveVars.QueueJumpSpeed) {
    return NPC_ACTION_JUMP;
  }

	// prevent action changing too quickly
	if (pvars->Mob.MobVars.ActionCooldownTicks)
		return -1;

	// get next target
	Moby * target = npcGetNextTarget(moby);
	if (target) {
    return NPC_ACTION_WALK;
	}
	
  // if roaming, then we want to periodically stop or reroute
  if (npcIsRoaming(pvars)) {

    // check how close we are to target
    vector_subtract(t, pvars->Mob.MobVars.MoveVars.TargetPosition, moby->Position);
    float dist = vector_length(t);
    
    // idle if near target or randomly
    if (dist < pvars->Mob.MobVars.Config.AttackRadius || rollChance(1.0f / 10007.0f)) {
      return NPC_ACTION_IDLE;
    }
  }

  // idle for 3 seconds
  if (npcIsIdling(pvars) && pvars->Mob.MobVars.CurrentActionForTicks < TPS*3) {
    return NPC_ACTION_IDLE;
  }
	
	return NPC_ACTION_ROAM;
}

//--------------------------------------------------------------------------
#if DEBUGPATH
void npcRenderPath(Moby* moby)
{
  int x,y;
  int i;

  struct NpcPVar* pvars = npcGetPVars(moby);
  struct PathGraph* pathGraph = pathGetMobyPathGraph(moby, &pvars->Mob.MobVars.MoveVars);
  u8* path = (u8*)pvars->Mob.MobVars.MoveVars.CurrentPath;
  int pathLen = pvars->Mob.MobVars.MoveVars.PathEdgeCount;
  int pathIdx = pvars->Mob.MobVars.MoveVars.PathEdgeCurrent;

  if (pathLen > 0) {
    u8* edge = pathGraph->Edges[path[0]];
    if (gfxWorldSpaceToScreenSpace(pathGraph->Nodes[edge[0]], &x, &y)) {
      gfxScreenSpaceText(x, y, 1, 1, 0x80FFFFFF, i == pathIdx ? "o" : "-", -1, 4);
    }
  }
  for (i = 0; i < pathLen; ++i) {
    u8* edge = pathGraph->Edges[path[i]];
    if (gfxWorldSpaceToScreenSpace(pathGraph->Nodes[edge[1]], &x, &y)) {
      gfxScreenSpaceText(x, y, 1, 1, 0x80FFFFFF, i == pathIdx ? "o" : "-", -1, 4);
    }
  }

  VECTOR t;
  if (pathGetTargetPos(pathGraph, t, moby, &pvars->Mob.MobVars.MoveVars) && mobAmIOwner(moby))
    pvars->Mob.MobVars.Dirty = 1;
  if (gfxWorldSpaceToScreenSpace(t, &x, &y)) {
    gfxScreenSpaceText(x, y, 1, 1, 0x80FFFFFF, "+", -1, 4);
  }
}
#endif

//--------------------------------------------------------------------------
void npcDoAction(Moby* moby)
{
  if (moby->State == NPC_STATE_OFF) return;

  struct NpcPVar* pvars = npcGetPVars(moby);
  struct PathGraph* path = pathGetMobyPathGraph(moby, &pvars->Mob.MobVars.MoveVars);
	Moby* target = pvars->Mob.MobVars.MoveVars.Target;
  Moby* npcMoby = pvars->Parameters.NpcMoby;
	VECTOR t;
  float turnSpeed = pvars->Parameters.TurnSpeed * (pvars->Mob.MobVars.MoveVars.Grounded ? NPC_TURN_RADIANS_PER_SEC : NPC_TURN_AIR_RADIANS_PER_SEC);
  float acceleration = pvars->Parameters.Acceleration * (pvars->Mob.MobVars.MoveVars.Grounded ? 1 : 0.2);
  int curAnimId = npcGetCurrentAnimId(moby);

#if DEBUGPATH
  gfxRegisterDrawFunction((void**)0x0022251C, (gfxDrawFuncDef*)&npcRenderPath, moby);
#endif

	switch (pvars->Mob.MobVars.Action)
	{
		case NPC_ACTION_IDLE:
		{
			npcTransAnim(moby, pvars->Parameters.IdleAnim.Id, 0);
      mobStand(moby);
      if (pvars->Parameters.IdleFacingCuboidIdx >= 0 && pvars->Parameters.IdleFacingCuboidIdx < spawnPointGetCount()) {
        SpawnPoint* sp = spawnPointGet(pvars->Parameters.IdleFacingCuboidIdx);
        if (sp)
          mobTurnTowards(moby, &sp->M0[12], turnSpeed);
      }
			break;
		}
    case NPC_ACTION_CYCLE_ANIMATIONS:
    {
      int animId = npcMoby->AnimSeqId;
      int animCount = *(char*)(npcMoby->PClass + 0xc);
      if (pvars->Mob.MobVars.AnimationLooped) {
        ++animId;
        if (animId >= animCount) animId = 0;
        DLOG(moby, "change animation %d\n", animId);
      }

      DLOG(moby, "animation:%d t:%f\n", animId, npcMoby->AnimSeqT);
      npcTransAnim(moby, animId, 0);
      mobStand(moby);
      break;
    }
		case NPC_ACTION_LOOK_AT_TARGET:
    case NPC_ACTION_TALK:
    {
      // resolve locally each frame for independent conversations and driver changes
      if (moby->State == NPC_STATE_LOOK_AT_TARGET || dialogSequenceIsActive(pvars->Dialog.ActiveSequence))
        target = npcGetNextTarget(moby);
        
      mobStand(moby);
      if (target)
        mobTurnTowards(moby, target->Position, turnSpeed);
      
      int animId = pvars->Mob.MobVars.Action == NPC_ACTION_TALK
        ? pvars->Parameters.TalkAnim.Id : pvars->Parameters.LookAtPlayerAnim.Id;
      npcTransAnim(moby, animId, 0);
      break;
    }
		case NPC_ACTION_JUMP:
			{
        // move
        if (pathGetTargetPos(path, t, moby, &pvars->Mob.MobVars.MoveVars) && mobAmIOwner(moby))
          pvars->Mob.MobVars.Dirty = 1; // new path, sync with other clients
        mobTurnTowards(moby, t, turnSpeed);
        mobGetVelocityToTarget(moby, pvars->Mob.MobVars.MoveVars.Velocity, moby->Position, t, pvars->Mob.MobVars.Config.Speed, acceleration);

        // handle jumping
        if (pvars->Mob.MobVars.MoveVars.Grounded) {
			    npcTransAnim(moby, pvars->Parameters.JumpAnim.Id, 5);

          // check if we're near last jump pos
          // if so increment StuckJumpCount
          if (pvars->Mob.MobVars.MoveVars.IsStuck) {
            pvars->Mob.MobVars.MoveVars.StuckJumpCount = safeAddU8(pvars->Mob.MobVars.MoveVars.StuckJumpCount, 1);
          }

          // use delta height between target as base of jump speed
          // with min speed
          float jumpSpeed = pvars->Mob.MobVars.MoveVars.QueueJumpSpeed;
          if (jumpSpeed <= 0) {
            jumpSpeed = pvars->Parameters.JumpSpeed; //clamp(0 + (target->Position[2] - moby->Position[2]) * fabsf(pvars->Mob.MobVars.MoveVars.WallSlope) * 1, 3, 15);
          }

          //DLOG(moby, "jump %f\n", jumpSpeed);
          pvars->Mob.MobVars.MoveVars.Velocity[2] = jumpSpeed * MATH_DT;
          pvars->Mob.MobVars.MoveVars.Grounded = 0;
          pvars->Mob.MobVars.MoveVars.QueueJumpSpeed = 0;
        }
				break;
			}
    case NPC_ACTION_ROAM:
    case NPC_ACTION_WALK:
		{
      int walkAnimId = pvars->Parameters.WalkAnim.Id;
      float dir = mobGetCurrentWalkAngle(moby);

      // determine next position
      if (pathGetTargetPos(path, t, moby, &pvars->Mob.MobVars.MoveVars) && mobAmIOwner(moby))
        pvars->Mob.MobVars.Dirty = 1; // new path, sync with other clients
      mobMoveTowards(moby, t, pvars->Mob.MobVars.Config.Speed, turnSpeed, acceleration, dir);

			// 
      if (curAnimId == pvars->Parameters.JumpAnim.Id && !pvars->Mob.MobVars.MoveVars.Grounded) {
        // wait for jump to land
      } else if (pvars->Mob.MobVars.MoveVars.QueueJumpSpeed) {
        npcForceLocalAction(moby, NPC_ACTION_JUMP);
      } else if (!mobHasVelocity(&pvars->Mob)) {
				npcTransAnim(moby, pvars->Parameters.IdleAnim.Id, 0);
      } else if (curAnimId != walkAnimId) { // || pvars->Mob.MobVars.AnimationLooped) {
				npcTransAnim(moby, walkAnimId, 0);
      }
			break;
		}
    case NPC_ACTION_DIE:
    {
      npcTransAnim(moby, pvars->Parameters.DeathAnim.Id, 0);
      mobStand(moby);
      
      if (pvars->Mob.MobVars.CurrentActionForTicks >= (pvars->Parameters.DeathAnim.Length * TPS)) {
        pvars->Mob.MobVars.Destroy = MOB_DESTROY_KILLED;
      }
      break;
    }
	}

  pvars->Mob.MobVars.CurrentActionForTicks ++;
}

//--------------------------------------------------------------------------
void npcDoDamage(Moby* moby, float radius, float amount, int damageFlags, int friendlyFire)
{
  //mobDoDamage(moby, moby, radius, amount, damageFlags, friendlyFire, NPC_SUBSKELETON_JOINT_JAW, 1, 0);
}

//--------------------------------------------------------------------------
void npcForceLocalAction(Moby* moby, int action)
{
  struct NpcPVar* pvars = npcGetPVars(moby);

	// from
	switch (pvars->Mob.MobVars.Action)
	{
    case NPC_ACTION_DIE:
    {
      // can't undie
      return;
    }
	}

	// to
	switch (action)
	{
    case NPC_ACTION_ROAM:
    {
      struct PathGraph* path = pathGetMobyPathGraph(moby, &pvars->Mob.MobVars.MoveVars);
      if (path && path->NumNodes > 0 && mobAmIOwner(moby)) {

        int r = rand(path->NumNodes);
        int count = 0;

        // if we're in a spawner
        // then try and find a node thats in a habitable cuboid
        if (moby->PParent && moby->PParent->OClass == SPAWNER_OCLASS) {
          while (count < path->NumNodes && !spawnerOnChildConsiderRoamTarget(moby->PParent, moby, pvars->Mob.MobVars.Userdata, path->Nodes[r])) {
            r = (r + 1) % path->NumNodes;
            ++count;
          }
        }

        vector_copy(pvars->Mob.MobVars.MoveVars.TargetPosition, path->Nodes[r]);
        pvars->Mob.MobVars.MoveVars.TargetPosition[3] = 0;
      }
      break;
    }
		case NPC_ACTION_WALK:
		{
			
			break;
		}
		case NPC_ACTION_DIE:
		{
			// disable collision
			moby->CollActive = 1;
			break;
		}
		default:
		{
			break;
		}
	}

	// 
  if (action != pvars->Mob.MobVars.Action)
    pvars->Mob.MobVars.CurrentActionForTicks = 0;

	pvars->Mob.MobVars.Action = action;
	pvars->Mob.MobVars.NextAction = -1;
	pvars->Mob.MobVars.ActionCooldownTicks = NPC_ACTION_COOLDOWN_TICKS;
}

//--------------------------------------------------------------------------
short npcGetArmor(Moby* moby)
{
  struct NpcPVar* pvars = npcGetPVars(moby);
  return pvars->Mob.MobVars.Config.Bangles;
}

//--------------------------------------------------------------------------
int npcIsAttacking(Moby* moby)
{
  return 0;
}

//--------------------------------------------------------------------------
int npcCanNonOwnerTransitionToAction(Moby* moby, int action)
{
  // always let non-owners simulate an action unless its the death action
  if (action == NPC_ACTION_DIE) return 0;

  return 1;
}

//--------------------------------------------------------------------------
int npcShouldForceStateUpdateOnAction(Moby* moby, int action)
{
  struct NpcPVar* pvars = npcGetPVars(moby);

  // only send state updates at regular intervals, unless dying
  // or if we're entering/leaving the roaming state
  if (action == NPC_ACTION_DIE) return 1;
  if (pvars->Mob.MobVars.Action == NPC_ACTION_ROAM || action == NPC_ACTION_ROAM) return 1;

  return 0;
}

//--------------------------------------------------------------------------
int npcIsRoaming(struct NpcPVar* pvars)
{
	return pvars->Mob.MobVars.Action == NPC_ACTION_ROAM;
}

//--------------------------------------------------------------------------
int npcIsIdling(struct NpcPVar* pvars)
{
	return pvars->Mob.MobVars.Action == NPC_ACTION_IDLE;
}

//--------------------------------------------------------------------------
void npcOnGuberCreated(Moby* moby)
{
  struct NpcPVar* pvars = (struct NpcPVar*)moby->PVar;

  // resolve the name relative to the original pvars before moving them
  pvars->Name = pvars->Name ? (char*)pvars + (u32)pvars->Name : "";

  // move pvars up for mob handler
  moby->PVar = &pvars->Mob;
  moby->ModeBits = MOBY_MODE_BIT_HIDDEN;
  
  // initialize mobvars
  pvars->Mob.MobVars.Config.Damage = 0;
  pvars->Mob.MobVars.Config.TurnSpeed = 0;
  pvars->Mob.MobVars.Config.AttackRadius = pvars->Parameters.InteractRange;
  pvars->Mob.MobVars.Config.HitRadius = 1;
  pvars->Mob.MobVars.Config.CollRadius = pvars->Parameters.CollRadius;
  pvars->Mob.MobVars.Config.AutoAggroMaxRange = 0;
  pvars->Mob.MobVars.Config.VisionRange = pvars->Parameters.InteractRange;
  pvars->Mob.MobVars.Config.PeripheryRangeTheta = 90 * MATH_DEG2RAD;
  pvars->Mob.MobVars.Config.Bolts = 0;
  pvars->Mob.MobVars.Config.Xp = 0;
  pvars->Mob.MobVars.Config.ReactionTickCount = 0;
  pvars->Mob.MobVars.Config.AttackCooldownTickCount = 10;
  pvars->Mob.MobVars.Config.OutOfSightDeAggroTickCount = 0;
  pvars->Mob.MobVars.Config.Bangles = pvars->Parameters.Bangles;
  pvars->Mob.MobVars.MoveVars.PathGraphIdx = pvars->Parameters.PathGraphIdx;
  pvars->Mob.VTable = &NpcVTable;
  pvars->Mob.MobVars.Action = NPC_ACTION_ROAM;

  // update pvars target references
  pvars->Parameters.NpcMoby = mobyGetFromIdxOrNull((int)pvars->Parameters.NpcMoby);
  pvars->Parameters.TargetMoby = mobyGetFromIdxOrNull((int)pvars->Parameters.TargetMoby);
  pvars->Parameters.AttachedMoby = mobyGetFromIdxOrNull((int)pvars->Parameters.AttachedMoby);
  pvars->Parameters.VoiceboxMoby = mobyGetFromIdxOrNull((int)pvars->Parameters.VoiceboxMoby);
  pvars->Parameters.OnHitControllerMoby = mobyGetFromIdxOrNull((int)pvars->Parameters.OnHitControllerMoby);
  pvars->Parameters.OnKilledControllerMoby = mobyGetFromIdxOrNull((int)pvars->Parameters.OnKilledControllerMoby);
  DLOG(moby, "npc %08X found npc moby %08X\n", (u32)moby, (u32)pvars->Parameters.NpcMoby);
  DLOG(moby, "npc %08X found target moby %08X\n", (u32)moby, (u32)pvars->Parameters.TargetMoby);
  DLOG(moby, "npc %08X found attached moby %08X\n", (u32)moby, (u32)pvars->Parameters.AttachedMoby);
  DLOG(moby, "npc %08X found onhit controller moby %08X\n", (u32)moby, (u32)pvars->Parameters.OnHitControllerMoby);
  DLOG(moby, "npc %08X found onkilled controller moby %08X\n", (u32)moby, (u32)pvars->Parameters.OnKilledControllerMoby);

  dialogSequenceNpcInit(moby);

  // no npc moby, destroy
  if (!pvars->Parameters.NpcMoby) {
    guberMobyDestroy(moby);
    return;
  }

  //
  Moby* npcMoby = pvars->Parameters.NpcMoby;
  moby->PClass = npcMoby->PClass;
  moby->MClass = npcMoby->MClass;
  moby->CollData = npcMoby->CollData;
  moby->AnimSeq = npcMoby->AnimSeq;
  moby->Scale = npcMoby->Scale;
  npcMoby->CollActive = -1;

  // 
  if (!moby->AnimSeq)
    moby->ModeBits |= MOBY_MODE_BIT_NO_POST_UPDATE;

  // move to target
  vector_copy(moby->Position, pvars->Parameters.NpcMoby->Position);
  vector_copy(moby->Rotation, pvars->Parameters.NpcMoby->Rotation);
  vector_copy(pvars->Parameters.SpawnPosition, moby->Position);

  // calculate attached moby offset
  if (pvars->Parameters.AttachedMoby) {
    vector_subtract(pvars->Parameters.AttachedMobyOffset, pvars->Parameters.AttachedMoby->Position, moby->Position);
    pvars->Parameters.AttachedMobyYawOffset = pvars->Parameters.AttachedMoby->Rotation[2] - moby->Rotation[2];
  }

  // calculate attached cuboid offset
  if (pvars->Parameters.AttachedCuboidIdx >= 0) {
    SpawnPoint* sp = spawnPointGet(pvars->Parameters.AttachedCuboidIdx);
    vector_subtract(pvars->Parameters.AttachedCuboidOffset, &sp->M0[12], moby->Position);
  }

  mobySetState(moby, pvars->Parameters.DefaultState, -1);
}

//--------------------------------------------------------------------------
void npcStart(void)
{
  if (npcInitialized || !MapConfig.Functions.ModeRegisterNpcFunc) return;
  
  
  Moby* moby = mobyListGetStart();
	while ((moby = mobyFindNextByOClass(moby, NPC_MOBY_OCLASS)))
	{
		if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct NpcPVar* pvars = npcGetPVars(moby);
      struct NpcDifficultyConfig* difficultyConfig = npcGetDifficultyConfig(moby);
      pvars->Mob.MobVars.Config.Speed = pvars->Parameters.Speed * difficultyConfig->SpeedMult;
      pvars->Mob.MobVars.Config.Health = pvars->Parameters.Health * difficultyConfig->HealthMult;
      MapConfig.Functions.ModeRegisterNpcFunc(moby);
      DLOG(moby, "registered npc with mode\n");
    }

		++moby;
	}

  npcInitialized = 1;
}

//--------------------------------------------------------------------------
void npcInit(void)
{
  Moby* temp = mobySpawn(NPC_MOBY_OCLASS, 0);
  if (!temp)
    return;

  // set vtable callbacks
  MobyFunctions* mobyFunctionsPtr = mobyGetFunctions(temp);
  if (mobyFunctionsPtr) {
    mapInstallMobyFunctions(mobyFunctionsPtr);
    DPRINTF("NPC oClass:%04X mClass:%02X func:%08X getGuber:%08X handleEvent:%08X\n", temp->OClass, temp->MClass, (u32)mobyFunctionsPtr, (u32)mobyFunctionsPtr->GetGuberObject, (u32)mobyFunctionsPtr->MobyEventHandler);
  }
  mobyDestroy(temp);

  // create gubers for npcs
  Moby* moby = mobyListGetStart();
	while ((moby = mobyFindNextByOClass(moby, NPC_MOBY_OCLASS)))
	{
		if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct Guber* guber = guberGetOrCreateObjectByMoby(moby, -1, 1);
      DLOG(moby, "found npc %08X %08X\n", (u32)moby, (u32)guber);
      if (guber) {
        npcOnGuberCreated(moby);
      }
    }

		++moby;
	}

  DPRINTF("npc pvar size %d\n", sizeof(struct NpcPVar));
}
