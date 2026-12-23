#include <libdl/stdio.h>
#include <libdl/math.h>
#include <libdl/game.h>
#include <libdl/collision.h>
#include <libdl/graphics.h>
#include <libdl/moby.h>
#include <libdl/random.h>
#include <libdl/radar.h>
#include <libdl/color.h>
#include <libdl/math3d.h>
#include <libdl/string.h>

#include "game.h"
#include "mobs/leviathan.h"
#include "mobs/mob.h"
#include "laserbeam.h"
#include "maputils.h"
#include "common.h"
#include "pathfind.h"
#include "mobys/spawner.h"
#include "mobys/holoshield.h"
#include "shared.h"
#include "utils.h"
#include "classes/skills.h"

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------

int leviathanIsBoss(Moby *moby);
float leviathanGetScale(Moby *moby);
void leviathanResetActionCooldownTicks(Moby *moby, enum LeviathanAttackActions action);
int leviathanGetActionReady(Moby *moby, enum LeviathanAttackActions action);
void leviathanPreUpdate(Moby *moby);
void leviathanPostUpdate(Moby *moby);
void leviathanPostDraw(Moby *moby);
void leviathanMove(Moby* moby);
void leviathanOnSpawn(Moby *moby, VECTOR position, float yaw, u32 spawnFromUID, char random, struct MobSpawnEventArgs *e);
void leviathanOnDestroy(Moby* moby, int killedByPlayerId, enum MobDamageSource source);
void leviathanOnDamage(Moby *moby, struct MobDamageEventArgs *e);
int leviathanOnLocalDamage(Moby *moby, struct MobLocalDamageEventArgs *e);
void leviathanOnStateUpdate(Moby *moby, struct MobStateUpdateEventArgs *e);
Moby *leviathanGetNextTarget(Moby *moby);
void leviathanComputeLaserTargets(Moby *moby);
void leviathanUpdateTailAnimation(Moby* moby);
void leviathanAttachTailAim(Moby* moby, struct LeviathanTailManipulator* manip);
void leviathanDetachTailAim(Moby* moby, struct LeviathanTailManipulator* manip);
void leviathanGetTailAimMatrix(Moby* moby, int joint, MATRIX world);
void leviathanComputeTailAimRotation(VECTOR rotation, MATRIX head, MATRIX parent, VECTOR target);
int leviathanChooseLaserPosition(Moby *moby, VECTOR output);
int leviathanIsAtLaserPosition(Moby *moby);
int leviathanGetLaserDurationTicks(Moby *moby);
int leviathanGetPreferredAttack(Moby *moby);
int leviathanGetPreferredAction(Moby *moby, int *delayTicks);
void leviathanRenderPath(Moby* moby);
int leviathanDoActionMove(Moby *moby);
void leviathanDoAction(Moby *moby);
void leviathanDoDamage(Moby *moby, float radius, float amount, int damageFlags, int friendlyFire);
void leviathanForceLocalAction(Moby *moby, int action);
short leviathanGetArmor(Moby *moby);
int leviathanIsLaserAttackAction(int action);
int leviathanIsLaserAction(int action);
int leviathanIsExhausted(Moby *moby);
int leviathanIsAttacking(Moby *moby);
int leviathanCanNonOwnerTransitionToAction(Moby *moby, int action);
int leviathanShouldForceStateUpdateOnAction(Moby *moby, int action);
int leviathanIsSpawning(struct MobPVar *pvars);
int leviathanCanAttack(struct MobPVar *pvars);
int leviathanIsFlinching(Moby *moby);
int leviathanIsDying(Moby *moby);
int leviathanShouldChase(Moby *moby);
int leviathanCreate(struct MobCreateArgs* args);
int leviathanIsRoaming(struct MobPVar* pvars);
int leviathanIsArmorVulnerable(Moby* moby);
void leviathanDrawArmorTarget(Moby* moby);
int leviathanUsesDefaultActions(Moby* moby);
int leviathanIsCommittedAction(int action);
void leviathanReadCommittedAim(Moby* moby, const float* position, const float* aim);
void leviathanBeginAction(Moby* moby, int action);
int leviathanGetRakeDurationTicks(Moby* moby);
int leviathanIsStabStuck(Moby* moby);

//--------------------------------------------------------------------------
// globals
//--------------------------------------------------------------------------

struct MobVTable LeviathanVTable = {
  .Create = &leviathanCreate,
  .PreUpdate = &leviathanPreUpdate,
  .PostUpdate = &leviathanPostUpdate,
  .PostDraw = &leviathanPostDraw,
  .Move = &leviathanMove,
  .OnSpawn = &leviathanOnSpawn,
  .OnDestroy = &leviathanOnDestroy,
  .OnDamage = &leviathanOnDamage,
  .OnLocalDamage = &leviathanOnLocalDamage,
  .OnStateUpdate = &leviathanOnStateUpdate,
  .GetNextTarget = &leviathanGetNextTarget,
  .GetPreferredAction = &leviathanGetPreferredAction,
  .ForceLocalAction = &leviathanForceLocalAction,
  .DoAction = &leviathanDoAction,
  .DoDamage = &leviathanDoDamage,
  .GetArmor = &leviathanGetArmor,
  .IsAttacking = &leviathanIsAttacking,
  .CanNonOwnerTransitionToAction = &leviathanCanNonOwnerTransitionToAction,
  .ShouldForceStateUpdateOnAction = &leviathanShouldForceStateUpdateOnAction,
};

//--------------------------------------------------------------------------

int leviathanIsBoss(Moby *moby)
{
	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
	return mobIsBoss(moby);
}

//--------------------------------------------------------------------------
float leviathanGetScale(Moby *moby)
{
	return mobGetScaleMultiplier(moby);
}

//--------------------------------------------------------------------------
int leviathanUsesDefaultActions(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  // custom encounters retain their own state and phase rules
  return vars->UseDefaultActions || pvars->VTable->OnDamage == &leviathanOnDamage;
}

//--------------------------------------------------------------------------
void leviathanResetActionCooldownTicks(Moby *moby, enum LeviathanAttackActions action)
{
	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
	LeviathanMobVars_t *leviathanVars = (LeviathanMobVars_t *)pvars->AdditionalMobVarsPtr;
	leviathanVars->ActionCooldownTicks[action] = mobGetActionCooldownTicks(moby, action);
	leviathanVars->ActionQueuedForTicks[action] = 0;
}

//--------------------------------------------------------------------------
int leviathanIsActionEnabled(Moby* moby, enum LeviathanAttackActions action)
{
  struct MobActionConfig* config = mobGetActionConfig(moby, action);
  return config && config->Probability > 0;
}

//--------------------------------------------------------------------------
int leviathanIsActionStateEnabled(Moby* moby, int action)
{
  switch (action) {
  case LEVIATHAN_ACTION_ATTACK_SWING:
    return leviathanIsActionEnabled(moby, LEVIATHAN_ATTACK_ACTION_SWING);
  case LEVIATHAN_ACTION_ATTACK_STAB:
    return leviathanIsActionEnabled(moby, LEVIATHAN_ATTACK_ACTION_STAB);
  case LEVIATHAN_ACTION_LASER_SETUP:
  case LEVIATHAN_ACTION_ATTACK_LASER:
  case LEVIATHAN_ACTION_ATTACK_LASER_LOCKON:
    return leviathanIsActionEnabled(moby, LEVIATHAN_ATTACK_ACTION_LASER);
  case LEVIATHAN_ACTION_ATTACK_RAKE:
    return leviathanIsActionEnabled(moby, LEVIATHAN_ATTACK_ACTION_RAKE);
  case LEVIATHAN_ACTION_CHASE:
    return leviathanIsActionEnabled(moby, LEVIATHAN_ATTACK_ACTION_CHASE);
  default:
    return 1;
  }
}

//--------------------------------------------------------------------------
int leviathanGetActionReady(Moby *moby, enum LeviathanAttackActions action)
{
  if (!leviathanIsActionEnabled(moby, action)) return 0;
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  return vars->ActionQueuedForTicks[action] > 0;
}

//--------------------------------------------------------------------------
int leviathanHasFreezeTick(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  return vars->FreezeTickAccumulator >= LEVIATHAN_FREEZE_TICK_SCALE;
}

//--------------------------------------------------------------------------
void leviathanUpdateFreezeTick(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  float speed = pvars->MobVars.Health > 0 ? mobGetFreezeSpeedFactor(moby) : 1;
  if (speed >= 1) {
    vars->FreezeTickAccumulator = LEVIATHAN_FREEZE_TICK_SCALE;
    return;
  }

  // refreshing freeze retains fractional progress
  int progress = vars->FreezeTickAccumulator % LEVIATHAN_FREEZE_TICK_SCALE;
  progress += (int)(clamp(speed, 0, 1) * LEVIATHAN_FREEZE_TICK_SCALE + 0.5f);
  vars->FreezeTickAccumulator = progress;
}

//--------------------------------------------------------------------------
void leviathanTickAction(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  switch (pvars->MobVars.Action) {
  case LEVIATHAN_ACTION_ATTACK_RAKE:
  case LEVIATHAN_ACTION_ATTACK_LASER:
  case LEVIATHAN_ACTION_ATTACK_LASER_LOCKON:
  case LEVIATHAN_ACTION_STAB_STUCK:
  case LEVIATHAN_ACTION_LASER_EXHAUSTED:
    if (!leviathanHasFreezeTick(moby)) return;
    break;
  }

  // movement decisions and animation-driven attacks keep their normal action ages
  ++pvars->MobVars.CurrentActionForTicks;
}

//--------------------------------------------------------------------------
void leviathanPreUpdate(Moby *moby)
{
  if (!moby || !moby->PVar) return;
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  mobDefaultPreUpdate(moby);
  leviathanUpdateFreezeTick(moby);

  if (!mobIsFrozen(moby)) {
    int defaultActions = leviathanUsesDefaultActions(moby);
    int actionCount = defaultActions ? LEVIATHAN_ATTACK_ACTION_COUNT : LEVIATHAN_ATTACK_ACTION_RAKE;
    mobTickActionCooldowns(moby, actionCount, vars->ActionCooldownTicks, vars->ActionQueuedForTicks);
    if (defaultActions) {
      decTimerU16(&vars->TargetHoldTicks);
      decTimerU16(&vars->TargetScanTicks);
      decTimerU16(&vars->AggressorTicks);
      decTimerU16(&vars->DisengageCooldownTicks);
    }
  }
}

//--------------------------------------------------------------------------
void leviathanUpdateScale(Moby* moby, int initial)
{
	if (!moby || !moby->PVar) return;

	struct MobPVar* pvars = moby->PVar;
	float scale = leviathanGetScale(moby);
	mobUpdateScale(moby, 0.256339 * scale, initial);
	pvars->TargetVars.targetHeight = 0.5 + (scale * 0.25);
}

//--------------------------------------------------------------------------
float leviathanGetSwingAnimationRate(float frame)
{
  // hold the early windup, then smoothly accelerate into the damage frames
  float rampStart = LEVIATHAN_SWING_ATTACK_HIT_FRAME_START * 0.5f;
  float progress = clamp((frame - rampStart) / rampStart, 0, 1);
  progress = progress * progress * (3 - 2 * progress);
  float rate = LEVIATHAN_SWING_WINDUP_RATE +
    (LEVIATHAN_SWING_STRIKE_RATE - LEVIATHAN_SWING_WINDUP_RATE) * progress;
  return LEVIATHAN_SWING_ANIM_SPEED_MULT * rate;
}

//--------------------------------------------------------------------------
float leviathanGetStabAnimationRate(float frame)
{
  // a missed stab supplies its counter opening after the strike
  return frame < LEVIATHAN_MELEE_STAB_STRIKE_FRAME_START
    ? LEVIATHAN_MELEE_STAB_WIND_BACK_RATE : LEVIATHAN_MELEE_STAB_STRIKE_RATE;
}

//--------------------------------------------------------------------------
void leviathanPostUpdate(Moby *moby)
{
	if (!moby || !moby->PVar)
		return;

	leviathanUpdateScale(moby, 0);

	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
	// float scale = leviathanGetScale(moby);

	// adjust animSpeed by speed and by animation
	float baseSpeed = 0.5;
	float animSpeed = baseSpeed;

	if (moby->AnimSeqId == LEVIATHAN_ANIM_JUMP)
	{
		animSpeed = baseSpeed * (1 - powf(moby->AnimSeqT / LEVIATHAN_JUMP_ANIM_DURATION, 2));
		if (pvars->MobVars.MoveVars.Grounded)
		{
			animSpeed = baseSpeed;
		}
	}
	else if (leviathanIsFlinching(moby) && !pvars->MobVars.MoveVars.Grounded)
	{
		animSpeed = baseSpeed * 0.5 * (1 - powf(moby->AnimSeqT / LEVIATHAN_FLINCH_ANIM_DURATION, 2));
	}
	else if (leviathanIsDying(moby))
	{
		animSpeed = 1;
	}
	else if (moby->AnimSeqId == LEVIATHAN_ANIM_WALK || moby->AnimSeqId == LEVIATHAN_ANIM_WALK_BACKWARDS || moby->AnimSeqId == LEVIATHAN_ANIM_WALK_LEFT || moby->AnimSeqId == LEVIATHAN_ANIM_WALK_RIGHT)
	{
		animSpeed *= mobGetCurrentMoveSpeed(moby);
	}

  // regular melee telegraphs are independent of movement speed
	switch (moby->AnimSeqId)
	{
	case LEVIATHAN_ANIM_SWING:
	{
    animSpeed *= leviathanGetSwingAnimationRate(moby->AnimSeqT);
		animSpeed *= mobGetFloat(moby, LEVIATHAN_PARAM_SWING_ATTACK_SPEED_MULTIPLIER);
		break;
	}
	case LEVIATHAN_ANIM_STAB_DOWN:
	{
    animSpeed *= leviathanUsesDefaultActions(moby)
      ? leviathanGetStabAnimationRate(moby->AnimSeqT)
      : pvars->MobVars.Config.Speed / MOB_BASE_SPEED;
		animSpeed *= mobGetFloat(moby, LEVIATHAN_PARAM_STAB_ATTACK_SPEED_MULTIPLIER);
    if (leviathanIsStabStuck(moby)) animSpeed = 0;
		break;
	}
	case LEVIATHAN_ANIM_WALK:
	case LEVIATHAN_ANIM_WALK_BACKWARDS:
	case LEVIATHAN_ANIM_WALK_LEFT:
	case LEVIATHAN_ANIM_WALK_RIGHT:
	{
		animSpeed *= (pvars->MobVars.Config.Speed / MOB_BASE_SPEED);
		break;
	}
	}

  if (pvars->MobVars.Health > 0) animSpeed *= mobGetFreezeSpeedFactor(moby);

	if (mobIsFrozen(moby) || (moby->DrawDist == 0 && !mobIsAttacking(moby) && !leviathanIsSpawning(pvars) && !leviathanIsDying(moby) && !leviathanIsFlinching(moby)))
	{
		moby->AnimSpeed = 0;
	}
	else
	{
		moby->AnimSpeed = animSpeed;
	}

  leviathanUpdateTailAnimation(moby);

  if (leviathanIsArmorVulnerable(moby))
    gfxRegisterDrawFunction((void**)0x0022251C, (gfxDrawFuncDef*)&leviathanDrawArmorTarget, moby);
}

//--------------------------------------------------------------------------
void leviathanPostDraw(Moby *moby)
{
	if (!moby || !moby->PVar)
		return;

	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
	u32 color = MapConfig.MobSpawnParams[pvars->MobVars.SpawnParamsIdx].SpriteColor | (moby->Opacity << 24);
	mobPostDrawQuad(moby, 2.2, color, LEVIATHAN_SUBSKELETON_JOINT_BODY);
}

//--------------------------------------------------------------------------
void leviathanMove(Moby* moby)
{
  mobMove(moby);
}

//--------------------------------------------------------------------------
void leviathanOnSpawn(Moby *moby, VECTOR position, float yaw, u32 spawnFromUID, char random, struct MobSpawnEventArgs *e)
{
	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
	memset(pvars->AdditionalMobVarsPtr, 0, sizeof(LeviathanMobVars_t));

	// set scale
	leviathanUpdateScale(moby, 1);

	// colors by mob type
	moby->GlowRGBA = MapConfig.MobSpawnParams[pvars->MobVars.SpawnParamsIdx].GlowColor;
	moby->PrimaryColor = MapConfig.MobSpawnParams[pvars->MobVars.SpawnParamsIdx].BaseColor;

	// targeting
	pvars->MobVars.BlipType = MapConfig.MobSpawnParams[pvars->MobVars.SpawnParamsIdx].BlipType;

#if MOB_DAMAGETYPES
	pvars->TargetVars.damageTypes = MOB_DAMAGETYPES;
#endif

	// default move step
	pvars->MobVars.MoveVars.MoveStep = MOB_MOVE_SKIP_TICKS;
	vector_copy(pvars->MobVars.MoveVars.TargetPosition, moby->Position);

	// initialize action cooldowns
	int i;
  int actionCount = leviathanUsesDefaultActions(moby) ? LEVIATHAN_ATTACK_ACTION_COUNT : LEVIATHAN_ATTACK_ACTION_RAKE;
	for (i = 0; i < actionCount; ++i)
		leviathanResetActionCooldownTicks(moby, i);
}

//--------------------------------------------------------------------------
void leviathanOnDestroy(Moby* moby, int killedByPlayerId, enum MobDamageSource source)
{
  if (!moby || !moby->PVar)
    return;
    
  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
  LeviathanMobVars_t* leviathanVars = (LeviathanMobVars_t*)pvars->AdditionalMobVarsPtr;

  if (leviathanVars->TailAim.Attached)
    leviathanDetachTailAim(moby, &leviathanVars->TailAim);

  if (leviathanVars->LaserbeamMoby) {
    laserbeamDestroy(leviathanVars->LaserbeamMoby);
    leviathanVars->LaserbeamMoby = NULL;
  }

	// set colors before death so that the corn has the correct color
	moby->PrimaryColor = mobGetSpawnParams(moby)->BaseColor;
  
  // the body and combined legs/tail-head meshes do not split into separate debris
  moby->Bangles &= ~(LEVIATHAN_BANGLE_BODY | LEVIATHAN_BANGLE_LEGS_AND_TAIL_HEAD);
  mobBlowCornOnDeath(moby, LEVIATHAN_BANGLE_LIVE);
}

//--------------------------------------------------------------------------
void leviathanPlayHitSound(Moby* moby)
{
  mobPlayHitSound(moby, LEVIATHAN_SOUND_GET_HIT, -1);
}

//--------------------------------------------------------------------------
int leviathanGetArmorBreakHits(Moby* moby)
{
  return clamp(mobGetInt(moby, LEVIATHAN_PARAM_ARMOR_BREAK_HITS), 1, 65535);
}

//--------------------------------------------------------------------------
int leviathanIsArmored(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;

  // custom encounters own their damage and shield rules
  if (!leviathanUsesDefaultActions(moby)) return 0;
  if (!(pvars->MobVars.Config.Bangles & LEVIATHAN_ARMOR_BANGLES)) return 0;
  return vars->ArmorHits < leviathanGetArmorBreakHits(moby);
}

//--------------------------------------------------------------------------
int leviathanHasArmorHitForAction(Moby* moby, u8 actionId)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  int count = vars->ArmorHits < LEVIATHAN_ARMOR_HIT_HISTORY_COUNT ? vars->ArmorHits : LEVIATHAN_ARMOR_HIT_HISTORY_COUNT;
  int i;
  for (i = 0; i < count; ++i) {
    if (vars->ArmorHitActionIds[i] == actionId) return 1;
  }
  return 0;
}

//--------------------------------------------------------------------------
int leviathanIsArmorCounterAction(Moby* moby, int action)
{
  if (!leviathanUsesDefaultActions(moby)) return 0;
  return action == LEVIATHAN_ACTION_ATTACK_SWING || action == LEVIATHAN_ACTION_STAB_STUCK;
}

//--------------------------------------------------------------------------
int leviathanIsArmorVulnerable(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;

  if (pvars->MobVars.Health <= 0 || mobIsFrozen(moby)) return 0;
  if (!leviathanIsArmored(moby)) return 0;
  if (!leviathanIsArmorCounterAction(moby, pvars->MobVars.Action)) return 0;
  if (!leviathanIsAttacking(moby)) return 0;
  if (pvars->MobVars.Action == LEVIATHAN_ACTION_ATTACK_SWING && moby->AnimSeqId != LEVIATHAN_ANIM_SWING) return 0;
  if (pvars->MobVars.Action == LEVIATHAN_ACTION_STAB_STUCK) {
    // the opening ends when the tail starts pulling out of the ground
    if (!leviathanIsStabStuck(moby) || moby->AnimSeqId != LEVIATHAN_ANIM_STAB_DOWN) return 0;
  }
  return !leviathanHasArmorHitForAction(moby, pvars->MobVars.ActionId);
}

//--------------------------------------------------------------------------
int leviathanIsArmorHeadHit(Moby* moby, struct MobLocalDamageEventArgs* e)
{
  if (!e->PlayerDamager || !playerIsLocal(e->PlayerDamager)) return 0;
  if (!e->Damager || !e->Collision) return 0;
  if (getDamageSourceFromOClass(e->Damager->OClass) != MOB_DAMAGE_SOURCE_WRENCH) return 0;
  if (!e->Damager->PClass || !e->Damager->JointCache) return 0;
  if (!moby->PClass || !moby->JointCache) return 0;
  if (!leviathanIsArmorVulnerable(moby)) return 0;

  // a collision with the mob only counts when the wrench tip reaches the head
  MATRIX wrench, head;
  VECTOR delta;
  mobyGetJointMatrix(e->Damager, LEVIATHAN_WRENCH_TIP_JOINT, wrench);
  mobyGetJointMatrix(moby, LEVIATHAN_SUBSKELETON_JOINT_TAIL_HEAD, head);
  vector_subtract(delta, &wrench[12], &head[12]);
  float headDistanceSqr = vector_sqrmag(delta);
  float radius = LEVIATHAN_WRENCH_HIT_MAX_DISTANCE * leviathanGetScale(moby);
  if (!(headDistanceSqr <= radius * radius)) return 0;

  // exclude body and neck hits where the head's reach overlaps another part
  // int joint;
  // for (joint = LEVIATHAN_SUBSKELETON_JOINT_TAIL_BASE; joint <= LEVIATHAN_SUBSKELETON_JOINT_BODY; ++joint) {
  //   MATRIX part;
  //   mobyGetJointMatrix(moby, joint, part);
  //   vector_subtract(delta, &wrench[12], &part[12]);
  //   if (vector_sqrmag(delta) <= headDistanceSqr) return 0;
  // }
  return 1;
}

//--------------------------------------------------------------------------
void leviathanDrawArmorTarget(Moby* moby)
{
  if (!moby || !moby->PVar) return;
  if (!leviathanIsArmorVulnerable(moby)) return;

  MATRIX head;
  mobyGetJointMatrix(moby, LEVIATHAN_SUBSKELETON_JOINT_TAIL_HEAD, head);
  float pulse = 1 + 0.1f * sinf(gameGetTime() * 0.008f);
  float size = LEVIATHAN_ARMOR_TARGET_SIZE * leviathanGetScale(moby) * pulse;
  gfxHelperDrawBillboard_WS(&head[12], 0, 0, size, size, 0, LEVIATHAN_ARMOR_TARGET_COLOR,
    LEVIATHAN_ARMOR_TARGET_TEXTURE, COMMON_QUAD_TEXTURE_FRAME, COMMON_QUAD_BLEND_ADDITIVE, 0);
}

//--------------------------------------------------------------------------
void leviathanArmorHitEffects(Moby* moby, int broken)
{
  MATRIX head;
  mobyGetJointMatrix(moby, LEVIATHAN_SUBSKELETON_JOINT_TAIL_HEAD, head);
  u32 color = broken ? LEVIATHAN_ARMOR_BREAK_COLOR : LEVIATHAN_ARMOR_TARGET_COLOR;
  float size = leviathanGetScale(moby) * (broken ? 2.0f : 1.0f);

  // local sparks only; bangle debris is handled by the shared damage callback
  mobySpawnExplosion(vector_read(&head[12]),
    0, 0, 10, 0, 0, 10, 0, 0,
    0, 0, 0, 0, 0, 0, NULL,
    color, color, color, color, color, color, color, color, color,
    0, NULL, NULL, 0, size, 0, 0, 0);
}

//--------------------------------------------------------------------------
void leviathanApplyArmorDamage(Moby* moby, struct MobDamageEventArgs* e)
{
  e->CustomFlags.ReducedDamage = 0;
  if (!leviathanIsArmored(moby)) return;

  float multiplier = clamp(mobGetFloat(moby, LEVIATHAN_PARAM_ARMORED_DAMAGE_MULTIPLIER), 0, 1);
  if (multiplier >= 1) return;

  // round up to quarter-health units so small positive hits still deal damage
  e->DamageQuarters = (u32)ceilf(e->DamageQuarters * multiplier);
  e->CustomFlags.ReducedDamage = 1;
}

//--------------------------------------------------------------------------
int leviathanHandleArmorHit(Moby* moby, struct MobDamageEventArgs* e)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  if (!e->CustomFlags.WeakPointHit) return 0;
  if (getDamageSourceFromOClass(e->SourceOClass) != MOB_DAMAGE_SOURCE_WRENCH) return 0;
  if (!leviathanIsArmored(moby)) return 0;
  if (pvars->MobVars.Health <= 0 || leviathanIsDying(moby)) return 0;
  if (leviathanHasArmorHitForAction(moby, e->ActionId)) return 0;

  // reliable damage events keep progress identical even if a client missed the attack state
  // retain recent attacks so late hits cannot count again during the next attack
  vars->ArmorHitActionIds[vars->ArmorHits % LEVIATHAN_ARMOR_HIT_HISTORY_COUNT] = e->ActionId;
  ++vars->ArmorHits;
  int armorBroken = !leviathanIsArmored(moby);
  leviathanArmorHitEffects(moby, armorBroken);

  if (e->DamageQuarters / 4.0f >= pvars->MobVars.Health) return 1;

  // a late final hit still grants the full exhaustion window
  if (armorBroken && pvars->MobVars.Action == LEVIATHAN_ACTION_LASER_EXHAUSTED)
    pvars->MobVars.CurrentActionForTicks = 0;

  if (!mobAmIOwner(moby)) return 1;
  if (armorBroken) {
    mobSetAction(moby, LEVIATHAN_ACTION_LASER_EXHAUSTED);
  } else if (pvars->MobVars.ActionId == e->ActionId && leviathanIsArmorCounterAction(moby, pvars->MobVars.Action)) {
    // intermediate hits only interrupt the attack they actually countered
    mobSetAction(moby, LEVIATHAN_ACTION_FLINCH);
  }
  return 1;
}

//--------------------------------------------------------------------------
void leviathanHandleDamageLaserCooldown(Moby* moby, float newHp)
{
  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
  LeviathanMobVars_t* leviathanVars = (LeviathanMobVars_t*)pvars->AdditionalMobVarsPtr;

  // reset the laser cooldown when damage crosses a configured max-health band
  int healthDivisions = mobGetInt(moby, LEVIATHAN_PARAM_LASER_COOLDOWN_RESET_HEALTH_DIVISIONS);
  float maxHealth = pvars->MobVars.Config.MaxHealth;
  if (healthDivisions <= 1) return;
  if (maxHealth <= 0) return;
  if (newHp <= 0) return;

  int newHealthBand = (int)ceilf(healthDivisions * (newHp / maxHealth));
  int oldHealthBand = (int)ceilf(healthDivisions * (pvars->MobVars.Health / maxHealth));
  if (newHealthBand != oldHealthBand) {
    leviathanResetActionCooldownTicks(moby, LEVIATHAN_ATTACK_ACTION_LASER);
    leviathanVars->ActionCooldownTicks[LEVIATHAN_ATTACK_ACTION_LASER] = 1;
  }
}

//--------------------------------------------------------------------------
void leviathanOnDamage(Moby* moby, struct MobDamageEventArgs* e)
{
  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
  int exhausted = leviathanIsExhausted(moby);
  int armoredAttack = leviathanIsArmored(moby) && leviathanIsAttacking(moby);
  leviathanApplyArmorDamage(moby, e);

  // use the state before this hit so the breaking blow scales identically on all clients
  if (exhausted) e->DamageQuarters *= 2;

  int armorHit = leviathanHandleArmorHit(moby, e);
  e->CustomFlags.WeakPointHit = 0;

  if (!e->DamageQuarters) {
    if (armorHit) leviathanPlayHitSound(moby);
    return;
  }

  if (leviathanUsesDefaultActions(moby) && e->DamageQuarters && !armorHit) {
    LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
    vars->RecentAttackerUID = e->SourceUID;
    vars->AggressorTicks = LEVIATHAN_AGGRESSOR_TICKS;
  }

  float newHp = pvars->MobVars.Health - e->DamageQuarters / 4.0f;
  leviathanHandleDamageLaserCooldown(moby, newHp);

  const struct MobOnDamageOptions options = {
    .PlayHitSound = leviathanPlayHitSound,
    .FlinchProbability = LEVIATHAN_FLINCH_PROBABILITY,
    .FlinchPowerFactor = LEVIATHAN_FLINCH_PROBABILITY_PWR_FACTOR,
    .DieAction = LEVIATHAN_ACTION_DIE,
    .FlinchAction = LEVIATHAN_ACTION_FLINCH,
    .BigFlinchAction = LEVIATHAN_ACTION_BIG_FLINCH,
    // head counters interrupt armored attacks; exhaustion lasts its full recovery window
    .SuppressFlinch = armoredAttack || armorHit || leviathanIsStabStuck(moby) || leviathanIsExhausted(moby) || !e->DamageQuarters,
    .RecordLastHitOnDeath = 1,
  };
  mobOnDamage(moby, e, &options);
}

//--------------------------------------------------------------------------
int leviathanOnLocalDamage(Moby *moby, struct MobLocalDamageEventArgs *e)
{
  // armor counters do not depend on the hp damage cooldown
  e->CustomFlags.WeakPointHit = leviathanIsArmorHeadHit(moby, e);
  return mobDefaultOnLocalDamage(moby, e);
}

//--------------------------------------------------------------------------
void leviathanOnStateUpdate(Moby *moby, struct MobStateUpdateEventArgs *e)
{
	mobOnStateUpdate(moby, e);

  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
  int action = pvars->MobVars.Action;
  if (e->ActionId != pvars->MobVars.ActionId || e->Action != action) return;

  // a late snapshot must not restart the full miss hold on another client
  if (action == LEVIATHAN_ACTION_STAB_STUCK && e->ActionElapsedTicks > pvars->MobVars.CurrentActionForTicks)
    pvars->MobVars.CurrentActionForTicks = e->ActionElapsedTicks;

  if (leviathanUsesDefaultActions(moby) && leviathanIsCommittedAction(action)) {
    LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
    if (!vars->CommittedAimInitialized || vars->CommittedActionId != e->ActionId) {
      // replay a melee telegraph if we missed the exit and reentry of the same action
      if (vars->CommittedAimInitialized && vars->CommittedActionId != e->ActionId &&
          (action == LEVIATHAN_ACTION_ATTACK_SWING || action == LEVIATHAN_ACTION_ATTACK_STAB)) {
        int animation = action == LEVIATHAN_ACTION_ATTACK_STAB ? LEVIATHAN_ANIM_STAB_DOWN : LEVIATHAN_ANIM_SWING;
        mobyAnimTransition(moby, animation, 0, 0);
        pvars->MobVars.AnimationReset = 1;
        pvars->MobVars.AnimationLooped = 0;
      }
      leviathanReadCommittedAim(moby, e->Position, e->TargetPosition);
      pvars->MobVars.CurrentActionForTicks = e->ActionElapsedTicks;
    }
  }

  // use owner timing for the laser sequence, including after an ownership handoff
  if (leviathanIsLaserAction(action)) {
    LeviathanMobVars_t* leviathanVars = (LeviathanMobVars_t*)pvars->AdditionalMobVarsPtr;
    if (leviathanVars->LaserActionId != e->ActionId) {
      // we may have missed the exit and reentry of the same action
      leviathanVars->LaserActionId = e->ActionId;
      leviathanVars->LaserTargetInitialized = 0;
      pvars->MobVars.CurrentActionForTicks = e->ActionElapsedTicks;
    } else if (e->ActionElapsedTicks > pvars->MobVars.CurrentActionForTicks) {
      pvars->MobVars.CurrentActionForTicks = e->ActionElapsedTicks;
    }
  }
}

//--------------------------------------------------------------------------
// targeting
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int leviathanIsCommittedAction(int action)
{
  return action == LEVIATHAN_ACTION_ATTACK_SWING || action == LEVIATHAN_ACTION_ATTACK_STAB || action == LEVIATHAN_ACTION_ATTACK_RAKE;
}

//--------------------------------------------------------------------------
int leviathanIsAttackAction(int action)
{
  return leviathanIsCommittedAction(action) || leviathanIsLaserAttackAction(action) || action == LEVIATHAN_ACTION_LASER_SETUP;
}

//--------------------------------------------------------------------------
int leviathanTargetIsValid(Moby* target)
{
  if (!target || mobyIsDestroyed(target)) return 0;
  Player* player = guberMobyGetPlayerDamager(target);
  if (!player) return 1;
  if (!player->SkinMoby || playerIsDead(player) || player->Health <= 0) return 0;
  return player->SkinMoby->Opacity >= 0x80;
}

//--------------------------------------------------------------------------
int leviathanCanTargetPlayer(Moby* moby, Player* player, Moby* target)
{
  struct MobPVar* pvars = moby->PVar;
  if (!leviathanTargetIsValid(target)) return 0;
  if (target == pvars->MobVars.MoveVars.Target) return 1;

  if (moby->PParent && moby->PParent->OClass == SPAWNER_OCLASS &&
      spawnerOnChildIsTargetInAggroZone(moby->PParent, moby, pvars->MobVars.Userdata, target)) return 1;

  VECTOR delta;
  vector_subtract(delta, target->Position, moby->Position);
  float distance = vector_length(delta);
  float detection = skillsGetDetectionFactor(player);
  if (distance <= pvars->MobVars.Config.AutoAggroMaxRange * detection) return 1;
  if (distance > pvars->MobVars.Config.VisionRange * detection) return 0;
  if (fabsf(clampAngle(atan2f(delta[1], delta[0]) - moby->Rotation[2])) > pvars->MobVars.Config.PeripheryRangeTheta) return 0;
  return mobCanSeeMoby(moby, target);
}

//--------------------------------------------------------------------------
float leviathanGetTargetScore(Moby* moby, Moby* target, Moby* aggressor)
{
  struct MobPVar* pvars = moby->PVar;
  VECTOR delta;
  vector_subtract(delta, target->Position, moby->Position);
  float angle = fabsf(clampAngle(atan2f(delta[1], delta[0]) - moby->Rotation[2]));
  float score = maxf(0.5f, vector_length(delta)) * (1 + angle / MATH_PI);
  if (target == pvars->MobVars.MoveVars.Target) score *= LEVIATHAN_TARGET_BIAS;
  if (target == aggressor) score *= LEVIATHAN_AGGRESSOR_BIAS;
  return score;
}

//--------------------------------------------------------------------------
Moby* leviathanGetNextTarget(Moby* moby)
{
  if (!leviathanUsesDefaultActions(moby)) return mobGetNextTarget(moby);
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  Moby* current = pvars->MobVars.MoveVars.Target;
  int validCurrent = leviathanTargetIsValid(current);
  if (!mobAmIOwner(moby)) return current;

  // keep a readable attack and its counter reaction focused on the same opponent
  int action = pvars->MobVars.Action;
  int locked = leviathanIsCommittedAction(action) || leviathanIsLaserAction(action)
    || action == LEVIATHAN_ACTION_STAB_STUCK
    || action == LEVIATHAN_ACTION_FLINCH || action == LEVIATHAN_ACTION_BIG_FLINCH;
  if (validCurrent && (locked || vars->TargetHoldTicks || vars->TargetScanTicks)) return current;
  vars->TargetScanTicks = LEVIATHAN_TARGET_SCAN_TICKS;

  // retain ordinary detection and map-controlled dummy aggro
  Moby* detected = mobGetNextTarget(moby);
  if (!detected) return NULL;
  if (!guberMobyGetPlayerDamager(detected)) return detected;

  Player* attacker = vars->AggressorTicks ? playerGetFromUID(vars->RecentAttackerUID) : NULL;
  Moby* aggressor = attacker ? playerGetTargetMoby(attacker) : NULL;
  Player** players = playerGetAll();
  Moby* best = NULL;
  float bestScore = 1e10f;
  int bestInAggroZone = 0;
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = players[i];
    if (!player) continue;
    Moby* target = playerGetTargetMoby(player);
    if (!leviathanCanTargetPlayer(moby, player, target)) continue;
    float score = leviathanGetTargetScore(moby, target, aggressor);
    int inAggroZone = moby->PParent && moby->PParent->OClass == SPAWNER_OCLASS &&
      spawnerOnChildIsTargetInAggroZone(moby->PParent, moby, pvars->MobVars.Userdata, target);
    if ((!bestInAggroZone && inAggroZone) || (bestInAggroZone == inAggroZone && score < bestScore)) {
      best = target;
      bestScore = score;
      bestInAggroZone = inAggroZone;
    }
  }

  if (best && best != current) vars->TargetHoldTicks = LEVIATHAN_TARGET_HOLD_TICKS;
  return best;
}

//--------------------------------------------------------------------------
int leviathanIsAtLaserPosition(Moby *moby)
{
  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
  Moby* target = pvars->MobVars.MoveVars.Target;
  float targetRadius = target ? mobGetTargetRadius(target) : PLAYER_COLL_RADIUS;
  float radius = maxf(LEVIATHAN_LASER_POSITION_RADIUS, pvars->MobVars.Config.CollRadius + targetRadius) + 0.1;
  VECTOR delta;
  vector_subtract(delta, pvars->MobVars.MoveVars.TargetPosition, moby->Position);

  // movement stops short of the destination by the combined collision radii
  float heightDelta = fabsf(delta[2]);
  delta[2] = 0;
  return vector_sqrmag(delta) <= radius * radius && heightDelta <= LEVIATHAN_LASER_POSITION_RADIUS;
}

//--------------------------------------------------------------------------
int leviathanChooseLaserPosition(Moby *moby, VECTOR output)
{
  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
  Moby* target = pvars->MobVars.MoveVars.Target;
  VECTOR delta, targetPos, candidate, from, to, offset;
  if (!target || !pvars->MobVars.MoveVars.Grounded) return 0;

  mobGetTargetCenter(target, targetPos);
  vector_subtract(delta, moby->Position, target->Position);
  delta[2] = 0;
  float distance = vector_length(delta);
  float maxDistance = mobGetFloat(moby, LEVIATHAN_PARAM_LASER_MAX_DISTANCE);
  float preferredDistance = maxDistance * 0.65;
  if (preferredDistance > LEVIATHAN_CHASE_TARGET_RADIUS)
    preferredDistance = LEVIATHAN_CHASE_TARGET_RADIUS;
  if (preferredDistance <= pvars->MobVars.Config.AttackRadius) return 0;

  // already in a useful firing position
  if (distance >= preferredDistance * 0.75 && distance <= maxDistance * 0.9 && mobCanSeeMoby(moby, target)) {
    vector_copy(output, moby->Position);
    return 1;
  }

  // try three nearby positions on the player's side of the arena
  float yaw = distance > 0.01 ? atan2f(delta[1], delta[0]) : moby->Rotation[2] + MATH_PI;
  int i;
  for (i = 0; i < 3; ++i) {
    float angle = yaw + (i == 1 ? 30 : i == 2 ? -30 : 0) * MATH_DEG2RAD;
    vector_fromyaw(delta, angle);
    vector_scale(delta, delta, preferredDistance);
    vector_add(candidate, target->Position, delta);
    candidate[2] = moby->Position[2];

    // keep setup local and on walkable ground at roughly our current height
    vector_subtract(delta, candidate, moby->Position);
    if (vector_sqrmag(delta) > LEVIATHAN_CHASE_TARGET_RADIUS * LEVIATHAN_CHASE_TARGET_RADIUS) continue;
    vector_copy(from, candidate);
    vector_copy(to, candidate);
    from[2] += 2;
    to[2] -= 3;
    if (!CollLine_Fix(from, to, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, moby, NULL)) continue;
    if (!mobCollisionIdIsWalkable(CollLine_Fix_GetHitCollisionId()) || mobCollisionIdIsLethal(CollLine_Fix_GetHitCollisionId())) continue;
    if (CollLine_Fix_GetHitNormal()[2] < cosf(LEVIATHAN_MAX_WALKABLE_SLOPE * MATH_DEG2RAD)) continue;
    vector_copy(candidate, CollLine_Fix_GetHitPosition());
    candidate[2] += 0.1;

    // check space to move and a clear firing line
    vector_copy(from, moby->Position);
    vector_copy(to, candidate);
    from[2] += pvars->MobVars.Config.CollRadius;
    to[2] += pvars->MobVars.Config.CollRadius;
    vector_subtract(delta, to, from);
    delta[2] = 0;
    if (vector_sqrmag(delta) < 0.0001) continue;
    vector_normalize(delta, delta);
    vector_write(offset, 0);
    offset[0] = -delta[1] * pvars->MobVars.Config.CollRadius;
    offset[1] = delta[0] * pvars->MobVars.Config.CollRadius;
    if (CollLine_Fix(from, to, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, moby, NULL)) continue;
    vector_add(from, from, offset);
    vector_add(to, to, offset);
    if (CollLine_Fix(from, to, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, moby, NULL)) continue;
    vector_scale(offset, offset, 2);
    vector_subtract(from, from, offset);
    vector_subtract(to, to, offset);
    if (CollLine_Fix(from, to, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, moby, NULL)) continue;
    vector_copy(to, candidate);
    to[2] += pvars->TargetVars.targetHeight;
    if (CollLine_Fix(to, targetPos, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, moby, NULL) && CollLine_Fix_GetHitMoby() != target) continue;

    vector_copy(output, candidate);
    return 1;
  }

  return 0;
}

//--------------------------------------------------------------------------
int leviathanGetLaserDurationTicks(Moby *moby)
{
  int ticks = TPS * mobGetFloat(moby, LEVIATHAN_PARAM_LASER_DURATION_MULTIPLIER) * (leviathanIsBoss(moby) ? 3 : 1);
  return ticks > 0 ? ticks : 1;
}

//--------------------------------------------------------------------------
void leviathanUpdateLaserTarget(Moby* moby, int track)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  Moby* target = pvars->MobVars.MoveVars.Target;
  float tracking = track ? clamp(mobGetFloat(moby, LEVIATHAN_PARAM_LASER_TRACKING_STRENGTH), 0, 1) : 0;
  if (vars->LaserTargetInitialized && tracking <= 0) return;

  VECTOR aim;
  if (target) {
    mobGetTargetCenter(target, aim);
    Player* player = guberMobyGetPlayerDamager(target);
    if (player) vector_add(aim, player->Ground.point, target->M2_03);
  } else {
    // keep a safe forward aim until the synced target becomes available
    if (vars->LaserTargetInitialized) return;
    vector_scale(aim, moby->M0_03, 25);
    vector_add(aim, aim, moby->Position);
  }

  if (!vars->LaserTargetInitialized) {
    vector_copy(vars->LaserTargetPosition, aim);
    vars->LaserTargetInitialized = target != NULL;
  } else {
    float alpha = tracking / (tracking + (1 - tracking) * TPS);
    vector_lerp(vars->LaserTargetPosition, vars->LaserTargetPosition, aim, alpha);
  }
}

//--------------------------------------------------------------------------
void leviathanComputeLaserTargets(Moby *moby)
{
  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
  LeviathanMobVars_t* leviathanVars = (LeviathanMobVars_t*)pvars->AdditionalMobVarsPtr;
  VECTOR offset, dir;

  // derive sweep endpoints from the locally simulated aim point
  vector_subtract(dir, leviathanVars->LaserTargetPosition, moby->Position);
  dir[2] = 0;
  vector_write(offset, 0);
  offset[0] = -dir[1] * sinf(30 * MATH_DEG2RAD);
  offset[1] = dir[0] * sinf(30 * MATH_DEG2RAD);
  vector_add(leviathanVars->LaserbeamTarget1, leviathanVars->LaserTargetPosition, offset);
  vector_subtract(leviathanVars->LaserbeamTarget2, leviathanVars->LaserTargetPosition, offset);
}

//--------------------------------------------------------------------------
int leviathanComputeLaserSweep(Moby* moby, int firingTicks, VECTOR origin)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  MATRIX head;
  VECTOR target;
  mobyGetJointMatrix(moby, LEVIATHAN_SUBSKELETON_JOINT_TAIL_HEAD, head);
  vector_copy(origin, &head[12]);
  leviathanComputeLaserTargets(moby);

  // sweep back and forth at a fixed rate around the aim point
  float alpha = (-cosf(firingTicks / (float)LEVIATHAN_LASER_FIRE_CYCLE_TICKS) + 1) / 2;
  vector_lerp(target, vars->LaserbeamTarget1, vars->LaserbeamTarget2, alpha);
  vector_subtract(vars->LaserbeamDirection, target, origin);
  if (vector_sqrmag(vars->LaserbeamDirection) < 0.0001f) return 0;
  vector_normalize(vars->LaserbeamDirection, vars->LaserbeamDirection);
  return 1;
}

//--------------------------------------------------------------------------
int leviathanFireLaser(Moby* moby, VECTOR origin, VECTOR direction, int bossStyle)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  if (!vars->LaserbeamMoby) vars->LaserbeamMoby = laserbeamCreate(moby);
  Moby* beam = vars->LaserbeamMoby;
  if (!beam) return 0;

  float damage = pvars->MobVars.Config.Damage * mobGetFloat(moby, LEVIATHAN_PARAM_LASER_DAMAGE_MULTIPLIER);
  float width = bossStyle ? 0.7f : 0.3f;
  u32 colorBeam = bossStyle ? 0x8010C020 : 0x80208040;
  u32 colorGlow = bossStyle ? 0x5020FF20 : 0x3020FF20;
  beam->State = LASERBEAM_STATE_ACTIVATED;
  laserbeamSet(beam, origin, direction, 100, width, damage, MOB_DAMAGE_FLAG_BASE,
    colorBeam, colorGlow, 0x00FF00, 0x00FF00, 0x45, 0x0E);
  holoshieldDamageBeam(beam);
  return 1;
}

//--------------------------------------------------------------------------
void leviathanStopLaser(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  if (vars->LaserbeamMoby)
    vars->LaserbeamMoby->State = LASERBEAM_STATE_DEACTIVATED;
}

//--------------------------------------------------------------------------
void leviathanUpdateTailAnimation(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;

  int tailAiming = moby->AnimSeqId == LEVIATHAN_ANIM_LASER_FIRE_BEGIN ||
    moby->AnimSeqId == LEVIATHAN_ANIM_LASER_FIRE_ACTIVE ||
    moby->AnimSeqId == LEVIATHAN_ANIM_LASER_FIRE_ACTIVE_WALK ||
    moby->AnimSeqId == LEVIATHAN_ANIM_TAIL_LASER_ACTIVE;

  VECTOR tailTarget;
  if (vars && tailAiming)
    vector_copy(tailTarget, vars->LaserTargetPosition);
  else
    vector_copy(tailTarget, pvars->MobVars.MoveVars.TargetPosition);
  int beamActive = vars && vars->LaserbeamMoby && vars->LaserbeamMoby->State == LASERBEAM_STATE_ACTIVATED;
  if (tailAiming && vars && (beamActive || pvars->MobVars.Action == LEVIATHAN_ACTION_ATTACK_RAKE) &&
      vector_sqrmag(vars->LaserbeamDirection) > 0.0001f) {

    // follow the beam direction and retain the rake's peak aim during recovery
    MATRIX head;
    mobyGetJointMatrix(moby, LEVIATHAN_SUBSKELETON_JOINT_TAIL_HEAD, head);
    vector_scale(tailTarget, vars->LaserbeamDirection, 100);
    vector_add(tailTarget, tailTarget, &head[12]);
  }

  leviathanUpdateTailAim(moby, tailTarget, tailAiming);
}

//--------------------------------------------------------------------------
void leviathanAttachTailAim(Moby* moby, struct LeviathanTailManipulator* manip)
{
  // attach to the skinned head instead of the laser locator
  ((void (*)(Moby*, int, struct LeviathanTailManipulator*))0x004F7FE8)(
    moby, LEVIATHAN_SUBSKELETON_JOINT_TAIL_HEAD, manip);

  if (manip->Attached)
    manip->JointAddress = 0x70000000 + LEVIATHAN_TAIL_AIM_JOINT * 0x40;
}

//--------------------------------------------------------------------------
void leviathanDetachTailAim(Moby* moby, struct LeviathanTailManipulator* manip)
{
  // unlink this modifier from the native animation chain
  ((void (*)(Moby*, struct LeviathanTailManipulator*))0x004F80A0)(moby, manip);
}

//--------------------------------------------------------------------------
void leviathanGetTailAimMatrix(Moby* moby, int joint, MATRIX world)
{
  MATRIX* joints = moby->JointCache;
  int i, component;

  // rotate the model-space basis into world space
  matrix_unit(world);
  for (i = 0; i < 3; ++i) {
    for (component = 0; component < 3; ++component) {
      world[i * 4 + component] = moby->M0_03[component] * joints[joint][i * 4] +
        moby->M1_03[component] * joints[joint][i * 4 + 1] +
        moby->M2_03[component] * joints[joint][i * 4 + 2];
    }
  }

  // convert the packed translation to world units
  for (component = 0; component < 3; ++component) {
    world[12 + component] = moby->Position[component] + moby->Scale / 1024.0f *
      (moby->M0_03[component] * joints[joint][12] +
       moby->M1_03[component] * joints[joint][13] +
       moby->M2_03[component] * joints[joint][14]);
  }
}

//--------------------------------------------------------------------------
void leviathanComputeTailAimRotation(VECTOR rotation, MATRIX head, MATRIX parent, VECTOR target)
{
  VECTOR forward, direction, axis, localAxis;
  int i;

  vector_write(rotation, 0);
  rotation[3] = 1;
  vector_subtract(direction, target, &head[12]);
  if (vector_sqrmag(direction) < 0.0001f)
    return;

  vector_normalize(direction, direction);
  vector_scale(forward, &head[0], LEVIATHAN_TAIL_AIM_FORWARD_SIGN);
  vector_normalize(forward, forward);

  // blend out small errors and cap the correction
  float dot = clamp(vector_innerproduct(forward, direction), -1, 1);
  float angle = acosf(dot);
  float span = maxf(0.001f, LEVIATHAN_TAIL_AIM_MAX_ANGLE - LEVIATHAN_TAIL_AIM_DEAD_ZONE);
  float weight = clamp((angle - LEVIATHAN_TAIL_AIM_DEAD_ZONE) / span, 0, 1);
  if (weight <= 0)
    return;

  // use the animated up axis when the target is directly behind the head
  vector_outerproduct(axis, forward, direction);
  if (vector_sqrmag(axis) < 0.0001f) vector_copy(axis, &head[8]);
  vector_normalize(axis, axis);

  // express the rotation axis in the head parent's frame
  for (i = 0; i < 3; ++i) {
    VECTOR basis;
    vector_normalize(basis, &parent[i * 4]);
    localAxis[i] = vector_innerproduct(axis, basis);
  }

  localAxis[3] = 0;
  vector_normalize(localAxis, localAxis);
  // native joint manipulators apply the inverse of the world-space correction
  quat_fromangleaxis(rotation, localAxis, -LEVIATHAN_TAIL_AIM_MAX_ANGLE * weight);
}

//--------------------------------------------------------------------------
void leviathanUpdateTailAim(Moby* moby, VECTOR target, int enabled)
{
  if (!moby || !moby->PVar)
    return;

  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  if (!vars)
    return;

  struct LeviathanTailManipulator* manip = &vars->TailAim;
  if (!enabled && !manip->Attached)
    return;
  if (!moby->JointCache || (u8)moby->JointCnt <= LEVIATHAN_TAIL_AIM_JOINT)
    return;

  // attach only while aiming or blending back to the animation
  if (!manip->Attached) {
    memset(manip, 0, sizeof(*manip));
    leviathanAttachTailAim(moby, manip);
    if (!manip->Attached)
      return;
  }

  VECTOR previous, desired = {0, 0, 0, 1};
  vector_copy(previous, manip->Rotation);
  if (enabled) {
    MATRIX head, parent;

    // sample the animation without last frame's correction
    vector_write(manip->Rotation, 0);
    manip->Rotation[3] = 1;
    mobyUpdateTransform(moby);
    leviathanGetTailAimMatrix(moby, LEVIATHAN_TAIL_AIM_JOINT, head);
    leviathanGetTailAimMatrix(moby, LEVIATHAN_TAIL_AIM_PARENT, parent);
    leviathanComputeTailAimRotation(desired, head, parent, target);
  }

  // blend along the shortest quaternion arc
  float alpha = LEVIATHAN_TAIL_AIM_RESPONSE / (TPS + LEVIATHAN_TAIL_AIM_RESPONSE);
  float dot = vector_innerproduct_unscaled(previous, desired);
  // float dot = previous[0] * desired[0] + previous[1] * desired[1] +
  //   previous[2] * desired[2] + previous[3] * desired[3];
  if (dot < 0) vector_scale(desired, desired, -1);
  vector_lerp(manip->Rotation, previous, desired, alpha);
  quat_normalize(manip->Rotation, manip->Rotation);

  // release the modifier once the animation pose is restored
  if (!enabled && vector_sqrmag(manip->Rotation) < 0.000001f) {
    leviathanDetachTailAim(moby, manip);
    moby->AnimFlags |= 0x20;
  }

  mobyUpdateTransform(moby);
}

//--------------------------------------------------------------------------
// attack selection
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int leviathanGetRakeDurationTicks(Moby* moby)
{
  float seconds = mobGetFloat(moby, LEVIATHAN_PARAM_RAKE_DURATION_SECONDS);
  if (!(seconds > 0)) seconds = LEVIATHAN_RAKE_DEFAULT_DURATION_SECONDS;
  return (int)(clamp(seconds, LEVIATHAN_RAKE_MIN_DURATION_SECONDS, LEVIATHAN_RAKE_MAX_DURATION_SECONDS) * TPS);
}

//--------------------------------------------------------------------------
int leviathanGetNearbyPlayers(Moby* moby, int* flanked)
{
  struct MobPVar* pvars = moby->PVar;
  Player** players = playerGetAll();
  float radius = 2 * (pvars->MobVars.Config.AttackRadius + pvars->MobVars.Config.CollRadius);
  int count = 0;
  int i;
  *flanked = 0;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if (!players[i]) continue;
    Moby* target = playerGetTargetMoby(players[i]);
    if (!leviathanTargetIsValid(target)) continue;
    VECTOR delta;
    vector_subtract(delta, target->Position, moby->Position);
    if (vector_sqrmag(delta) > radius * radius) continue;
    ++count;
    if (fabsf(clampAngle(atan2f(delta[1], delta[0]) - moby->Rotation[2])) > MATH_PI * 0.5f)
      *flanked = 1;
  }
  return count;
}

//--------------------------------------------------------------------------
int leviathanIsTargetHyperstriking(Moby* moby)
{
  if (!leviathanUsesDefaultActions(moby)) return 0;
  struct MobPVar* pvars = moby->PVar;
  Moby* target = pvars->MobVars.MoveVars.Target;
  if (!target) return 0;

  // react only to the target; another player can counter the swing from behind
  Player* player = guberMobyGetPlayerDamager(target);
  return player && player->WeaponHeldId == WEAPON_ID_WRENCH && player->PlayerState == PLAYER_STATE_JUMP_ATTACK;
}

//--------------------------------------------------------------------------
int leviathanCanSwingAtTarget(Moby* moby)
{
  return !leviathanIsTargetHyperstriking(moby);
}

//--------------------------------------------------------------------------
int leviathanCanStartAttack(Moby* moby, int action)
{
  struct MobPVar* pvars = moby->PVar;
  if (!leviathanIsActionStateEnabled(moby, action)) return 0;
  if (mobIsFrozen(moby) || pvars->MobVars.Health <= 0) return 0;
  if (!pvars->MobVars.MoveVars.Grounded) return 0;
  if (!leviathanTargetIsValid(pvars->MobVars.MoveVars.Target)) return 0;
  return action != LEVIATHAN_ACTION_ATTACK_SWING || leviathanCanSwingAtTarget(moby);
}

//--------------------------------------------------------------------------
int leviathanGetPreferredAttack(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  Moby* target = pvars->MobVars.MoveVars.Target;
  if (!target || !pvars->MobVars.MoveVars.Grounded) return -1;

  VECTOR delta;
  vector_subtract(delta, target->Position, moby->Position);
  float distance = vector_length(delta);
  float angle = fabsf(clampAngle(atan2f(delta[1], delta[0]) - moby->Rotation[2]));
  float meleeRange = pvars->MobVars.Config.AttackRadius + mobGetTargetRadius(target);
  float rakeRange = mobGetFloat(moby, LEVIATHAN_PARAM_RAKE_MAX_DISTANCE);
  float sweepRange = mobGetFloat(moby, LEVIATHAN_PARAM_LASER_MAX_DISTANCE);
  int flanked;
  int nearby = leviathanGetNearbyPlayers(moby, &flanked);
  int sweepReady = !vars->DisengageCooldownTicks && leviathanGetActionReady(moby, LEVIATHAN_ATTACK_ACTION_LASER);
  int rakeReady = leviathanGetActionReady(moby, LEVIATHAN_ATTACK_ACTION_RAKE) &&
    distance <= rakeRange && angle <= LEVIATHAN_ATTACK_ANGLE && mobCanSeeMoby(moby, target);

  // rake from the current position to pressure a hyperstriking target, including at melee range
  if (rakeReady && leviathanIsTargetHyperstriking(moby)) return LEVIATHAN_ACTION_ATTACK_RAKE;

  // disengage occasionally when surrounded, rather than after every melee exchange
  if (sweepReady && nearby >= 2 && flanked && distance <= sweepRange && mobCanSeeMoby(moby, target))
    return LEVIATHAN_ACTION_LASER_SETUP;

  // give a ready rake a turn between close melee attacks
  if (rakeReady && distance <= meleeRange &&
      (vars->LastAttack == LEVIATHAN_ACTION_ATTACK_SWING || vars->LastAttack == LEVIATHAN_ACTION_ATTACK_STAB))
    return LEVIATHAN_ACTION_ATTACK_RAKE;

  if (distance <= meleeRange && angle <= LEVIATHAN_SWING_ANGLE) {
    int swingReady = leviathanGetActionReady(moby, LEVIATHAN_ATTACK_ACTION_SWING) && leviathanCanSwingAtTarget(moby);
    int stabReady = leviathanGetActionReady(moby, LEVIATHAN_ATTACK_ACTION_STAB);
    if (swingReady && (nearby > 1 || angle > LEVIATHAN_ATTACK_ANGLE || vars->LastAttack == LEVIATHAN_ACTION_ATTACK_STAB))
      return LEVIATHAN_ACTION_ATTACK_SWING;
    if (stabReady && angle <= LEVIATHAN_ATTACK_ANGLE) return LEVIATHAN_ACTION_ATTACK_STAB;
    if (swingReady) return LEVIATHAN_ACTION_ATTACK_SWING;
  }

  if (rakeReady) return LEVIATHAN_ACTION_ATTACK_RAKE;

  if (sweepReady && (!leviathanIsActionEnabled(moby, LEVIATHAN_ATTACK_ACTION_RAKE) || distance > rakeRange) &&
      distance <= sweepRange && mobCanSeeMoby(moby, target))
    return LEVIATHAN_ACTION_LASER_SETUP;
  return -1;
}

//--------------------------------------------------------------------------
int leviathanSelectRoamAction(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  if (pvars->MobVars.Action == LEVIATHAN_ACTION_IDLE && pvars->MobVars.IdleTicks < LEVIATHAN_IDLE_TICKS)
    return LEVIATHAN_ACTION_IDLE;

  if (leviathanIsRoaming(pvars)) {
    VECTOR delta;
    vector_subtract(delta, pvars->MobVars.MoveVars.TargetPosition, moby->Position);
    delta[2] = 0;
    float radius = 1 + pvars->MobVars.Config.CollRadius;
    if (vector_sqrmag(delta) < radius * radius || mobShouldStopRoaming(pvars->MobVars.CurrentActionForTicks))
      return LEVIATHAN_ACTION_IDLE;
  }

  return LEVIATHAN_ACTION_ROAM;
}

//--------------------------------------------------------------------------
int leviathanSelectAction(Moby* moby, int* delayTicks)
{
  if (!mobAmIOwner(moby) || mobIsFrozen(moby)) return -1;
  struct MobPVar* pvars = moby->PVar;
  Moby* target = pvars->MobVars.MoveVars.Target;
  if (pvars->MobVars.ActionCooldownTicks) return -1;
  if (!target) return leviathanSelectRoamAction(moby);

  // finish each committed attack before selecting another, even if the same attack is ready
  if (leviathanIsCommittedAction(pvars->MobVars.Action))
    return leviathanIsAttacking(moby) ? -1 : LEVIATHAN_ACTION_WALK;

  if (leviathanCanAttack(pvars)) {
    int attack = leviathanGetPreferredAttack(moby);
    if (attack >= 0) {
      if (delayTicks) *delayTicks = pvars->MobVars.Config.ReactionTickCount;
      return attack;
    }
  }

  // a sidestep has a fixed destination and a short lifetime
  if (pvars->MobVars.Action == LEVIATHAN_ACTION_STRAFE) {
    if (!pvars->MobVars.MoveVars.IsStuck && pvars->MobVars.CurrentActionForTicks < LEVIATHAN_STEP_TICKS) return -1;
    return LEVIATHAN_ACTION_WALK;
  }

  VECTOR delta;
  vector_subtract(delta, target->Position, moby->Position);
  float distance = vector_length(delta);
  float angle = fabsf(clampAngle(atan2f(delta[1], delta[0]) - moby->Rotation[2]));
  float meleeRange = pvars->MobVars.Config.AttackRadius + mobGetTargetRadius(target);
  int flanked;
  int nearby = leviathanGetNearbyPlayers(moby, &flanked);
  if (!pvars->MobVars.MoveVars.IsStuck && distance < meleeRange * 2 &&
      (distance < pvars->MobVars.Config.CollRadius + mobGetTargetRadius(target) ||
       angle > LEVIATHAN_ATTACK_ANGLE || (nearby >= 2 && flanked)))
    return LEVIATHAN_ACTION_STRAFE;

  if (distance > meleeRange * 2 && leviathanShouldChase(moby)) return LEVIATHAN_ACTION_CHASE;
  return LEVIATHAN_ACTION_WALK;
}

//--------------------------------------------------------------------------
int leviathanGetPreferredAction(Moby* moby, int* delayTicks)
{
  if (!mobAmIOwner(moby) || mobIsFrozen(moby)) return -1;
  struct MobPVar* pvars = moby->PVar;

  // settings can disable an attack while it is queued or already in progress
  if (!leviathanIsActionStateEnabled(moby, pvars->MobVars.Action)) return LEVIATHAN_ACTION_WALK;
  if (mobIsAttacking(moby) || leviathanIsSpawning(pvars) || leviathanIsFlinching(moby)) return -1;
  if (pvars->MobVars.Action == LEVIATHAN_ACTION_STAB_STUCK) return LEVIATHAN_ACTION_WALK;

  if (pvars->MobVars.Action == LEVIATHAN_ACTION_JUMP) {
    if (!pvars->MobVars.MoveVars.Grounded && !pvars->MobVars.MoveVars.IsStuck) return -1;
    if (pvars->MobVars.MoveVars.JumpedThisAction && pvars->MobVars.MoveVars.Grounded)
      return LEVIATHAN_ACTION_WALK;
  }

  if (pvars->MobVars.Action != LEVIATHAN_ACTION_STRAFE && mobHitWallShouldJump(moby, LEVIATHAN_MAX_WALKABLE_SLOPE))
    return LEVIATHAN_ACTION_JUMP;
  if (pvars->MobVars.MoveVars.QueueJumpSpeed) return LEVIATHAN_ACTION_JUMP;

  if (pvars->MobVars.Action == LEVIATHAN_ACTION_LASER_SETUP) {
    Moby* target = pvars->MobVars.MoveVars.Target;
    if (!target || pvars->MobVars.MoveVars.IsStuck ||
        pvars->MobVars.CurrentActionForTicks >= LEVIATHAN_LASER_SETUP_TIMEOUT_TICKS)
      return LEVIATHAN_ACTION_WALK;

    if (leviathanIsAtLaserPosition(moby) && pvars->MobVars.MoveVars.Grounded) {
      VECTOR delta;
      float maxDistance = mobGetFloat(moby, LEVIATHAN_PARAM_LASER_MAX_DISTANCE);
      vector_subtract(delta, target->Position, moby->Position);
      float yawDelta = clampAngle(atan2f(delta[1], delta[0]) - moby->Rotation[2]);
      if (vector_sqrmag(delta) <= maxDistance * maxDistance && mobCanSeeMoby(moby, target) &&
          fabsf(yawDelta) < 15 * MATH_DEG2RAD)
        return LEVIATHAN_ACTION_ATTACK_LASER;
    }
    return -1;
  }

  return leviathanSelectAction(moby, delayTicks);
}

//--------------------------------------------------------------------------
#if DEBUGPATH
void leviathanRenderPath(Moby* moby)
{
  int x,y;
  int i;

  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
  struct PathGraph* pathGraph = pathGetMobyPathGraph(moby, &pvars->MobVars.MoveVars);
  u8* path = (u8*)pvars->MobVars.MoveVars.CurrentPath;
  int pathLen = pvars->MobVars.MoveVars.PathEdgeCount;
  int pathIdx = pvars->MobVars.MoveVars.PathEdgeCurrent;


  for (i = 0; i < pathLen; ++i) {
    u8* edge = pathGraph->Edges[path[i]];
    if (gfxWorldSpaceToScreenSpace(pathGraph->Nodes[edge[1]], &x, &y)) {
      gfxScreenSpaceText(x, y, 1, 1, 0x80FFFFFF, i == pathIdx ? "o" : "-", -1, 4);
    }
  }

  VECTOR t;
  if (pathGetTargetPos(pathGraph, t, moby, &pvars->MobVars.MoveVars) && mobAmIOwner(moby))
    pvars->MobVars.Dirty = 1; // new path, sync with other clients
  if (gfxWorldSpaceToScreenSpace(t, &x, &y)) {
    gfxScreenSpaceText(x, y, 1, 1, 0x80FFFFFF, "+", -1, 4);
  }
}
#endif

//--------------------------------------------------------------------------
// action execution
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void leviathanReadCommittedAim(Moby* moby, const float* position, const float* aim)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  float x = aim[0] - position[0];
  float y = aim[1] - position[1];
  vars->CommittedAttackYaw = x * x + y * y > 0.0001f ? atan2f(y, x) : moby->Rotation[2];
  vars->CommittedActionId = pvars->MobVars.ActionId;
  vars->CommittedAimInitialized = 1;
}

//--------------------------------------------------------------------------
void leviathanTurnTowardsCommittedAim(Moby* moby)
{
  if (mobIsFrozen(moby)) return;
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  if (!vars->CommittedAimInitialized)
    leviathanReadCommittedAim(moby, moby->Position, pvars->MobVars.MoveVars.TargetPosition);

  // turn at the normal rate toward the stored direction without tracking a moving player
  VECTOR towards;
  vector_fromyaw(towards, vars->CommittedAttackYaw);
  vector_add(towards, towards, moby->Position);
  float turnSpeed = pvars->MobVars.MoveVars.Grounded ? LEVIATHAN_TURN_RADIANS_PER_SEC : LEVIATHAN_TURN_AIR_RADIANS_PER_SEC;
  mobTurnTowards(moby, towards, turnSpeed * pvars->MobVars.Config.TurnSpeed);
}

//--------------------------------------------------------------------------
void leviathanCommitAttack(Moby* moby, int action)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  Moby* target = pvars->MobVars.MoveVars.Target;
  pvars->MobVars.MoveVars.ForceUseTargetPosition = 1;
  vars->CommittedAimInitialized = 0;
  vars->LastAttack = action;
  if (!mobAmIOwner(moby)) return;

  if (target) {
    Player* player = guberMobyGetPlayerDamager(target);
    if (player) vector_copy(pvars->MobVars.MoveVars.TargetPosition, player->Ground.point);
    else vector_copy(pvars->MobVars.MoveVars.TargetPosition, target->Position);
  } else {
    vector_fromyaw(pvars->MobVars.MoveVars.TargetPosition, moby->Rotation[2]);
    vector_add(pvars->MobVars.MoveVars.TargetPosition, pvars->MobVars.MoveVars.TargetPosition, moby->Position);
  }
  leviathanReadCommittedAim(moby, moby->Position, pvars->MobVars.MoveVars.TargetPosition);
}

//--------------------------------------------------------------------------
void leviathanChooseStep(Moby* moby)
{
  if (!mobAmIOwner(moby)) return;
  struct MobPVar* pvars = moby->PVar;
  Moby* target = pvars->MobVars.MoveVars.Target;
  VECTOR offset;
  float side = (pvars->MobVars.DynamicRandom & 1) ? 1 : -1;
  if (target) {
    VECTOR delta;
    vector_subtract(delta, target->Position, moby->Position);
    float angle = clampAngle(atan2f(delta[1], delta[0]) - moby->Rotation[2]);
    if (fabsf(angle) > LEVIATHAN_ATTACK_ANGLE) side = angle > 0 ? 1 : -1;
  }
  vector_fromyaw(offset, moby->Rotation[2] + side * MATH_PI * 0.5f);
  vector_scale(offset, offset, LEVIATHAN_STEP_DISTANCE * leviathanGetScale(moby));
  vector_add(pvars->MobVars.MoveVars.TargetPosition, moby->Position, offset);
  pvars->MobVars.MoveVars.ForceUseTargetPosition = 1;
}

//--------------------------------------------------------------------------
void leviathanBeginAction(Moby* moby, int action)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  if (action == LEVIATHAN_ACTION_ATTACK_STAB) {
    vars->StabHit = 0;
    vars->StabPreviousFrame = 0;
    mobyAnimTransition(moby, LEVIATHAN_ANIM_STAB_DOWN, 0, 0);
    pvars->MobVars.AnimationReset = 1;
    pvars->MobVars.AnimationLooped = 0;
  }
  if (action == LEVIATHAN_ACTION_LASER_SETUP)
    vars->DisengageCooldownTicks = LEVIATHAN_DISENGAGE_TICKS;
  if (leviathanIsCommittedAction(action)) leviathanCommitAttack(moby, action);
  else if (action == LEVIATHAN_ACTION_STRAFE) leviathanChooseStep(moby);
}

//--------------------------------------------------------------------------
int leviathanDoStep(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  struct PathGraph* path = pathGetMobyPathGraph(moby, &pvars->MobVars.MoveVars);
  Moby* target = pvars->MobVars.MoveVars.Target;
  VECTOR destination, delta;
  if (pathGetTargetPos(path, destination, moby, &pvars->MobVars.MoveVars) && mobAmIOwner(moby))
    pvars->MobVars.Dirty = 1;
  if (target) mobTurnTowards(moby, target->Position, LEVIATHAN_TURN_RADIANS_PER_SEC * pvars->MobVars.Config.TurnSpeed);
  vector_subtract(delta, destination, moby->Position);
  float yaw = atan2f(delta[1], delta[0]);
  float speed = pvars->MobVars.Config.Speed * mobGetFloat(moby, LEVIATHAN_PARAM_STRAFE_SPEED_MULTIPLIER);
  mobGetVelocityToTargetWithDirection(moby, pvars->MobVars.MoveVars.Velocity, moby->Position, destination,
    yaw, speed, LEVIATHAN_MOVE_ACCELERATION);
  return clampAngle(yaw - moby->Rotation[2]) > 0 ? LEVIATHAN_ANIM_WALK_LEFT : LEVIATHAN_ANIM_WALK_RIGHT;
}

//--------------------------------------------------------------------------
void leviathanUpdateStabAnimation(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;

  // the shared ten-frame blend marks this short clip complete halfway through
  mobTransAnimDefaultLerp(moby, LEVIATHAN_ANIM_STAB_DOWN, 0, 0);
  if (moby->AnimSeqT < vars->StabPreviousFrame)
    pvars->MobVars.AnimationLooped = 1;
  vars->StabPreviousFrame = moby->AnimSeqT;
}

//--------------------------------------------------------------------------
void leviathanDoStab(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  float previousFrame = vars->StabPreviousFrame;
  leviathanUpdateStabAnimation(moby);

  // include a damage window crossed in one tick by a fast strike
  if (!pvars->MobVars.AnimationLooped && previousFrame < LEVIATHAN_STAB_ATTACK_HIT_FRAME_END &&
      moby->AnimSeqT >= LEVIATHAN_STAB_ATTACK_HIT_FRAME_START) {
    u32 flags = mobGetDamageFlags(moby, MOB_DAMAGE_FLAG_BASE);
    if (flags)
      leviathanDoDamage(moby, pvars->MobVars.Config.HitRadius,
        pvars->MobVars.Config.Damage * mobGetFloat(moby, LEVIATHAN_PARAM_STAB_DAMAGE_MULTIPLIER), flags, 0);
  }

  // only the owner decides whether the stab missed; the action update carries that result
  float holdFrame = maxf(LEVIATHAN_MELEE_STAB_MISS_HOLD_FRAME, LEVIATHAN_STAB_ATTACK_HIT_FRAME_END);
  if (!vars->StabHit && mobAmIOwner(moby) &&
      (moby->AnimSeqT >= holdFrame || pvars->MobVars.AnimationLooped))
    mobSetAction(moby, LEVIATHAN_ACTION_STAB_STUCK);
}

//--------------------------------------------------------------------------
void leviathanDoStabStuck(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  mobStand(moby);
  if (leviathanIsStabStuck(moby)) {
    moby->AnimSeqT = maxf(LEVIATHAN_MELEE_STAB_MISS_HOLD_FRAME, LEVIATHAN_STAB_ATTACK_HIT_FRAME_END);
    moby->AnimSpeed = 0;
  } else {
    leviathanUpdateStabAnimation(moby);
  }
}

//--------------------------------------------------------------------------
void leviathanDoMelee(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  if (leviathanUsesDefaultActions(moby)) {
    leviathanTurnTowardsCommittedAim(moby);
  } else if (pvars->MobVars.MoveVars.Target) {
    float turnSpeed = pvars->MobVars.MoveVars.Grounded ? LEVIATHAN_TURN_RADIANS_PER_SEC : LEVIATHAN_TURN_AIR_RADIANS_PER_SEC;
    mobTurnTowards(moby, pvars->MobVars.MoveVars.Target->Position, turnSpeed * pvars->MobVars.Config.TurnSpeed);
  }
  mobStand(moby);
  if (mobIsFrozen(moby)) return;

  int stab = pvars->MobVars.Action == LEVIATHAN_ACTION_ATTACK_STAB;
  if (stab && leviathanUsesDefaultActions(moby)) {
    leviathanDoStab(moby);
    return;
  }
  int animation = stab ? LEVIATHAN_ANIM_STAB_DOWN : LEVIATHAN_ANIM_SWING;
  float hitStart = stab ? LEVIATHAN_STAB_ATTACK_HIT_FRAME_START : LEVIATHAN_SWING_ATTACK_HIT_FRAME_START;
  float hitEnd = stab ? LEVIATHAN_STAB_ATTACK_HIT_FRAME_END : LEVIATHAN_SWING_ATTACK_HIT_FRAME_END;
  int damageParam = stab ? LEVIATHAN_PARAM_STAB_DAMAGE_MULTIPLIER : LEVIATHAN_PARAM_SWING_DAMAGE_MULTIPLIER;
  mobTransAnim(moby, animation, 0);
  if (moby->AnimSeqId != animation || moby->AnimSeqT < hitStart || moby->AnimSeqT >= hitEnd) return;
  u32 flags = mobGetDamageFlags(moby, MOB_DAMAGE_FLAG_BASE);
  if (flags)
    leviathanDoDamage(moby, pvars->MobVars.Config.HitRadius, pvars->MobVars.Config.Damage * mobGetFloat(moby, damageParam), flags, 0);
}

//--------------------------------------------------------------------------
float leviathanGetRakeProgress(int ticks, int duration)
{
  if (duration <= 0) return 1;
  float progress = clamp(ticks / (float)duration, 0, 1);
  // cubic acceleration keeps the first part of the live beam close to the ground below it
  return progress * progress * progress;
}

//--------------------------------------------------------------------------
void leviathanDoRake(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  leviathanTurnTowardsCommittedAim(moby);
  mobStand(moby);
  int duration = leviathanGetRakeDurationTicks(moby);

  mobTransAnim(moby, LEVIATHAN_ANIM_LASER_FIRE_ACTIVE, 0);
  MATRIX head;
  mobyGetJointMatrix(moby, LEVIATHAN_SUBSKELETON_JOINT_TAIL_HEAD, head);
  float peakHeight = pvars->MobVars.MoveVars.TargetPosition[2] + LEVIATHAN_RAKE_PEAK_HEIGHT * leviathanGetScale(moby);
  // allow the final pitch to rise above horizontal when the peak is above the head
  float height = head[14] - peakHeight;
  float distance = maxf(0, mobGetFloat(moby, LEVIATHAN_PARAM_RAKE_MAX_DISTANCE));
  float pitch = atan2f(distance, height) * leviathanGetRakeProgress(pvars->MobVars.CurrentActionForTicks, duration);
  // keep the live beam aligned with the body's smooth turn toward the committed aim
  vars->LaserbeamDirection[0] = cosf(moby->Rotation[2]) * sinf(pitch);
  vars->LaserbeamDirection[1] = sinf(moby->Rotation[2]) * sinf(pitch);
  vars->LaserbeamDirection[2] = -cosf(pitch);
  vars->LaserbeamDirection[3] = 0;

  // hold the firing pose with the beam off before resuming movement
  if (pvars->MobVars.CurrentActionForTicks >= duration) {
    leviathanStopLaser(moby);
    return;
  }
  leviathanFireLaser(moby, &head[12], vars->LaserbeamDirection, leviathanIsBoss(moby));
}

//--------------------------------------------------------------------------
// shared action execution
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int leviathanDoActionMove(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  if (pvars->MobVars.Action == LEVIATHAN_ACTION_STRAFE) return leviathanDoStep(moby);

  struct PathGraph* path = pathGetMobyPathGraph(moby, &pvars->MobVars.MoveVars);
  VECTOR destination;
  float speed = pvars->MobVars.Config.Speed;
  float turnSpeed = pvars->MobVars.MoveVars.Grounded ? LEVIATHAN_TURN_RADIANS_PER_SEC : LEVIATHAN_TURN_AIR_RADIANS_PER_SEC;
  float acceleration = pvars->MobVars.MoveVars.Grounded ? LEVIATHAN_MOVE_ACCELERATION : LEVIATHAN_MOVE_AIR_ACCELERATION;
  float direction = mobGetCurrentWalkAngle(moby);
  if (pvars->MobVars.Action == LEVIATHAN_ACTION_CHASE) {
    speed *= mobGetFloat(moby, LEVIATHAN_PARAM_CHARGE_SPEED_MULTIPLIER);
    turnSpeed *= LEVIATHAN_CHASE_TURN_SPEED_MULT;
    direction = 0;
  }

  pvars->MobVars.MoveVars.ForceUseTargetPosition = 0;
  if (pathGetTargetPos(path, destination, moby, &pvars->MobVars.MoveVars) && mobAmIOwner(moby))
    pvars->MobVars.Dirty = 1;
  mobMoveTowards(moby, destination, speed, turnSpeed, acceleration, direction);
  return LEVIATHAN_ANIM_WALK;
}

//--------------------------------------------------------------------------
void leviathanDoAction(Moby *moby)
{
  struct PathGraph* path = pathGetMobyPathGraph(moby, &((struct MobPVar*)moby->PVar)->MobVars.MoveVars);
  float speed = ((struct MobPVar*)moby->PVar)->MobVars.Config.Speed;
  float acceleration = ((struct MobPVar*)moby->PVar)->MobVars.MoveVars.Grounded ? LEVIATHAN_MOVE_ACCELERATION : LEVIATHAN_MOVE_AIR_ACCELERATION;

	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
	LeviathanMobVars_t *leviathanVars = (LeviathanMobVars_t *)pvars->AdditionalMobVarsPtr;
	Moby *target = pvars->MobVars.MoveVars.Target;
	VECTOR t;
	// float speed = pvars->MobVars.Config.Speed;
	float turnSpeed = 1 * (pvars->MobVars.MoveVars.Grounded ? LEVIATHAN_TURN_RADIANS_PER_SEC : LEVIATHAN_TURN_AIR_RADIANS_PER_SEC);
	// float acceleration = pvars->MobVars.MoveVars.Grounded ? LEVIATHAN_MOVE_ACCELERATION : LEVIATHAN_MOVE_AIR_ACCELERATION;
	int isInAirFromFlinching = !pvars->MobVars.MoveVars.Grounded && (pvars->MobVars.LastAction == LEVIATHAN_ACTION_FLINCH || pvars->MobVars.LastAction == LEVIATHAN_ACTION_BIG_FLINCH);

	turnSpeed *= pvars->MobVars.Config.TurnSpeed;

#if DEBUGPATH
	gfxRegisterDrawFunction((void **)0x0022251C, (gfxDrawFuncDef *)&leviathanRenderPath, moby);
#endif

	// static int aaa = 0;
	// if (padGetButtonDown(0, PAD_RIGHT) && aaa > 0) {
	//   --aaa;
	//   DPRINTF("%d\n", aaa);
	//   mobTransAnim(moby, aaa, 0);
	// } else if (padGetButtonDown(0, PAD_DOWN) && aaa < (0x24 - 1)) {
	//   ++aaa;
	//   DPRINTF("%d\n", aaa);
	//   mobTransAnim(moby, aaa, 0);
	// }

	// mobStand(moby);
	// return;

	// default deactivate laserbeam
	// will get set to activated below
  leviathanStopLaser(moby);

  if (leviathanUsesDefaultActions(moby) && !leviathanIsActionStateEnabled(moby, pvars->MobVars.Action)) {
    mobStand(moby);
    if (mobAmIOwner(moby)) mobSetAction(moby, LEVIATHAN_ACTION_WALK);
    return;
  }

	switch (pvars->MobVars.Action)
	{
  case LEVIATHAN_ACTION_LASER_SETUP:
  {
    if (mobIsFrozen(moby)) {
      mobStand(moby);
      return;
    }

    if (!leviathanIsAtLaserPosition(moby)) {
      if (pathGetTargetPos(path, t, moby, &pvars->MobVars.MoveVars) && mobAmIOwner(moby))
        pvars->MobVars.Dirty = 1;
      mobMoveTowards(moby, t, speed, turnSpeed, acceleration, 0);
      mobTransAnim(moby, LEVIATHAN_ANIM_WALK, 0);
    } else {
      mobStand(moby);
      if (target) mobTurnTowards(moby, target->Position, turnSpeed);
      mobTransAnim(moby, LEVIATHAN_ANIM_IDLE, 0);
    }
    break;
  }
  case LEVIATHAN_ACTION_CHASE:
	case LEVIATHAN_ACTION_WALK:
	case LEVIATHAN_ACTION_STRAFE:
	{
		int walkAnimId = LEVIATHAN_ANIM_WALK;
		if (!isInAirFromFlinching && target)
		{
			walkAnimId = leviathanDoActionMove(moby);
		}

		//
		if (moby->AnimSeqId == LEVIATHAN_ANIM_JUMP && !pvars->MobVars.MoveVars.Grounded)
		{
			// wait for jump to land
		}
		else if (pvars->MobVars.MoveVars.QueueJumpSpeed)
		{
			leviathanForceLocalAction(moby, LEVIATHAN_ACTION_JUMP);
		}
		else if (mobHasVelocity(pvars))
		{
			mobTransAnim(moby, walkAnimId, 0);
		}
		else
		{
			mobTransAnim(moby, LEVIATHAN_ANIM_IDLE, 0);
		}
		break;
	}
  case LEVIATHAN_ACTION_ATTACK_SWING:
  case LEVIATHAN_ACTION_ATTACK_STAB:
  {
    leviathanDoMelee(moby);
    break;
  }
  case LEVIATHAN_ACTION_STAB_STUCK:
  {
    if (mobIsFrozen(moby)) {
      mobStand(moby);
      return;
    }
    leviathanDoStabStuck(moby);
    break;
  }
  case LEVIATHAN_ACTION_ATTACK_RAKE:
  {
    if (mobIsFrozen(moby)) {
      mobStand(moby);
      return;
    }
    leviathanDoRake(moby);
    break;
  }
  case LEVIATHAN_ACTION_LASER_EXHAUSTED:
  {
    if (mobIsFrozen(moby)) {
      mobStand(moby);
      return;
    }

    mobStand(moby);
    mobTransAnim(moby, LEVIATHAN_ANIM_LASER_FIRE_EXHAUSTED, 0);
    break;
  }
	case LEVIATHAN_ACTION_ATTACK_LASER:
	case LEVIATHAN_ACTION_ATTACK_LASER_LOCKON:
	{
    if (mobIsFrozen(moby)) {
      mobStand(moby);
      return;
    }

    int elapsed = pvars->MobVars.CurrentActionForTicks;
    int duration = leviathanGetLaserDurationTicks(moby);
    int firingTicks = elapsed - LEVIATHAN_LASER_WINDUP_TICKS;
    // initialize after the state receiver has resolved the synced target
    leviathanUpdateLaserTarget(moby, firingTicks >= 0 && firingTicks < duration);
    mobStand(moby);

    if (firingTicks < 0) {
      mobTransAnim(moby, LEVIATHAN_ANIM_LASER_FIRE_BEGIN, 0);
      break;
    }
    if (firingTicks >= duration) {
      break;
    }

    mobTransAnim(moby, LEVIATHAN_ANIM_LASER_FIRE_ACTIVE, 0);
    VECTOR origin;
    if (!leviathanComputeLaserSweep(moby, firingTicks, origin)) break;

    // stop firing when the beam extends too far from the body's forward direction
    if (mobAmIOwner(moby) && vector_innerproduct(leviathanVars->LaserbeamDirection, moby->M0_03) < cosf(LEVIATHAN_LASER_MAX_ANGLE)) {
      mobSetAction(moby, LEVIATHAN_ACTION_LASER_EXHAUSTED);
      break;
    }

    leviathanFireLaser(moby, origin, leviathanVars->LaserbeamDirection, leviathanIsBoss(moby));
    break;
	}
	case LEVIATHAN_ACTION_SPAWN:
		{
      mobTransAnim(moby, LEVIATHAN_ANIM_IDLE, 0);
      mobStand(moby);
			break;
		}
		case LEVIATHAN_ACTION_FLINCH:
		case LEVIATHAN_ACTION_BIG_FLINCH:
		{
      decTimerU8(&pvars->MobVars.Knockback.Ticks);
      int animFlinchId = pvars->MobVars.Action == LEVIATHAN_ACTION_BIG_FLINCH ? LEVIATHAN_ANIM_HUGE_FLINCH : LEVIATHAN_ANIM_BIG_FLINCH;

      mobTransAnim(moby, animFlinchId, 0);
      
			if (pvars->MobVars.Knockback.Ticks > 0 && pvars->MobVars.Action == LEVIATHAN_ACTION_BIG_FLINCH) {
        mobGetKnockbackVelocity(moby, t);
				vector_scale(t, t, LEVIATHAN_KNOCKBACK_MULTIPLIER);
				vector_add(pvars->MobVars.MoveVars.AddVelocity, pvars->MobVars.MoveVars.AddVelocity, t);
			} else if (pvars->MobVars.MoveVars.Grounded) {
        mobStand(moby);
      } else if (pvars->MobVars.CurrentActionForTicks > (1*TPS) && pvars->MobVars.MoveVars.HitWall && pvars->MobVars.MoveVars.StuckCounter) {
        mobStand(moby);
      }
			break;
		}
		case LEVIATHAN_ACTION_IDLE:
		{
      const int idleAnims[] = { LEVIATHAN_ANIM_LOOK_AROUND, LEVIATHAN_ANIM_LOOK_AROUND_2 };
      int animId = mobGetIdleAnim(moby, moby->AnimSeqId, pvars->MobVars.AnimationLooped, LEVIATHAN_ANIM_IDLE, idleAnims, COUNT_OF(idleAnims));
      mobTransAnim(moby, animId, 0);
      mobStand(moby);
      //mobResetSoundTrigger(moby);
			break;
		}
		case LEVIATHAN_ACTION_JUMP:
			{
        // move
        if (!isInAirFromFlinching) {
          if (pathGetTargetPos(path, t, moby, &pvars->MobVars.MoveVars) && mobAmIOwner(moby))
            pvars->MobVars.Dirty = 1; // new path, sync with other clients
          mobJumpTowards(moby, t);
        }

        // handle jumping
        if (pvars->MobVars.MoveVars.Grounded && !pvars->MobVars.MoveVars.JumpedThisAction) {
			    mobTransAnim(moby, LEVIATHAN_ANIM_JUMP, 5);
          //mobResetSoundTrigger(moby);

          // check if we're near last jump pos
          // if so increment StuckJumpCount
          if (pvars->MobVars.MoveVars.IsStuck) {
            pvars->MobVars.MoveVars.StuckJumpCount = safeAddU8(pvars->MobVars.MoveVars.StuckJumpCount, 1);
          }

          // use delta height between target as base of jump speed
          // with min speed
          float jumpSpeed = pvars->MobVars.MoveVars.QueueJumpSpeed;
          if (jumpSpeed <= 0) {
            jumpSpeed = 8; //clamp(0 + (target->Position[2] - moby->Position[2]) * fabsf(pvars->MobVars.MoveVars.WallSlope) * 1, 3, 15);
          }

          vector_write(pvars->MobVars.MoveVars.Velocity, 0);
          pvars->MobVars.MoveVars.Velocity[2] = jumpSpeed * MATH_DT;
          pvars->MobVars.MoveVars.Grounded = 0;
          pvars->MobVars.MoveVars.QueueJumpSpeed = 0;
          pvars->MobVars.MoveVars.JumpedThisAction = 1;
          mobResetMoveStep(moby);
        }
				break;
			}
		case LEVIATHAN_ACTION_LOOK_AT_TARGET:
    {
      mobTransAnim(moby, LEVIATHAN_ANIM_IDLE, 0);
      mobStand(moby);
      if (target)
        mobTurnTowards(moby, target->Position, turnSpeed);
      break;
    }
    case LEVIATHAN_ACTION_ROAM:
    {
      if (!isInAirFromFlinching) {
        if (pathGetTargetPos(path, t, moby, &pvars->MobVars.MoveVars) && mobAmIOwner(moby))
          pvars->MobVars.Dirty = 1; // new path, sync with other clients
        mobMoveTowards(moby, t, speed * 0.5, turnSpeed, acceleration, 0);
      }

			// 
      if (moby->AnimSeqId == LEVIATHAN_ANIM_JUMP && !pvars->MobVars.MoveVars.Grounded) {
        // wait for jump to land
      } else if (pvars->MobVars.MoveVars.QueueJumpSpeed) {
        leviathanForceLocalAction(moby, LEVIATHAN_ACTION_JUMP);
      } else if (mobHasVelocity(pvars)) {
				mobTransAnim(moby, LEVIATHAN_ANIM_WALK, 0);
      } else {
				mobTransAnim(moby, LEVIATHAN_ANIM_IDLE, 0);
      }
      break;
    }
    case LEVIATHAN_ACTION_DIE:
    {
      mobTransAnim(moby, LEVIATHAN_ANIM_DIE, 0);
      mobStand(moby);

      if (moby->AnimSeqId == LEVIATHAN_ANIM_DIE && pvars->MobVars.AnimationLooped) {
        pvars->MobVars.Destroy = MOB_DESTROY_KILLED;
      }
      break;
    }
		}

	// DPRINTF("(%d) %d:%f\n", pvars->MobVars.Action, moby->AnimSeqId, moby->AnimSeqT);

  leviathanTickAction(moby);
}

//--------------------------------------------------------------------------
void leviathanDoDamage(Moby *moby, float radius, float amount, int damageFlags, int friendlyFire)
{
  int hits = mobDoDamage(moby, moby, radius, amount, damageFlags, friendlyFire, LEVIATHAN_SUBSKELETON_JOINT_TAIL_HEAD, 1, 0);
  struct MobPVar* pvars = moby->PVar;
  if (hits && leviathanUsesDefaultActions(moby) && pvars->MobVars.Action == LEVIATHAN_ACTION_ATTACK_STAB) {
    LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
    vars->StabHit = 1;
  }
}

//--------------------------------------------------------------------------
void leviathanForceLocalAction(Moby *moby, int action)
{
	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
	int stateCooldownTicks = LEVIATHAN_ACTION_COOLDOWN_TICKS;
  int previousAction = pvars->MobVars.Action;

  // recheck delayed actions before entering their attack or retreat path
  if (leviathanUsesDefaultActions(moby) && !leviathanIsActionStateEnabled(moby, action))
    action = LEVIATHAN_ACTION_WALK;

  // revalidate a reserved attack on entry; remote clients follow the owner's decision
  if (previousAction != action && leviathanUsesDefaultActions(moby) && mobAmIOwner(moby) &&
      leviathanIsAttackAction(action) && !leviathanCanStartAttack(moby, action))
    action = LEVIATHAN_ACTION_WALK;

	// from
	switch (previousAction)
	{
	case LEVIATHAN_ACTION_SPAWN:
	{
		// enable collision
		moby->CollActive = 0;
		break;
	}
	case LEVIATHAN_ACTION_DIE:
	{
		// can't undie
		return;
	}
	case LEVIATHAN_ACTION_JUMP:
	{
		// pvars->MobVars.MoveVars.JumpedThisState = 0;
		break;
	}
  case LEVIATHAN_ACTION_STRAFE:
  {
    pvars->MobVars.MoveVars.ForceUseTargetPosition = 0;
    break;
  }
  case LEVIATHAN_ACTION_LASER_SETUP:
  {
    pvars->MobVars.MoveVars.ForceUseTargetPosition = 0;
    if (!leviathanIsLaserAttackAction(action))
      leviathanResetActionCooldownTicks(moby, LEVIATHAN_ATTACK_ACTION_LASER);
    break;
  }
  case LEVIATHAN_ACTION_ATTACK_LASER:
  case LEVIATHAN_ACTION_ATTACK_LASER_LOCKON:
  case LEVIATHAN_ACTION_ATTACK_RAKE:
  {
    pvars->MobVars.MoveVars.ForceUseTargetPosition = 0;
    leviathanStopLaser(moby);
    break;
  }
  case LEVIATHAN_ACTION_ATTACK_SWING:
  case LEVIATHAN_ACTION_ATTACK_STAB:
  case LEVIATHAN_ACTION_STAB_STUCK:
  {
    if (leviathanUsesDefaultActions(moby)) pvars->MobVars.MoveVars.ForceUseTargetPosition = 0;
    break;
  }
	}

	// to
	switch (action)
	{
  case LEVIATHAN_ACTION_STAB_STUCK:
  {
    float frame = maxf(LEVIATHAN_MELEE_STAB_MISS_HOLD_FRAME, LEVIATHAN_STAB_ATTACK_HIT_FRAME_END);
    mobyAnimTransition(moby, LEVIATHAN_ANIM_STAB_DOWN, 0, frame);
    moby->AnimSpeed = 0;
    pvars->MobVars.AnimationLooped = 0;
    pvars->MobVars.AnimationReset = 1;
    ((LeviathanMobVars_t*)pvars->AdditionalMobVarsPtr)->StabPreviousFrame = frame;
    mobStand(moby);
    stateCooldownTicks = 0;
    break;
  }
    case LEVIATHAN_ACTION_IDLE:
    {
      pvars->MobVars.IdleTicks = 0;
      if (leviathanIsRoaming(pvars)) {
        int animId = mobGetRoamIdleAnim(moby, LEVIATHAN_ANIM_IDLE, LEVIATHAN_ANIM_LOOK_AROUND);
        mobTransAnim(moby, animId, 0);
      }
      break;
    }
  case LEVIATHAN_ACTION_CHASE:
  {
    leviathanResetActionCooldownTicks(moby, LEVIATHAN_ATTACK_ACTION_CHASE);
    break;
  }
  case LEVIATHAN_ACTION_LASER_EXHAUSTED:
  {
    mobTransAnim(moby, LEVIATHAN_ANIM_LASER_FIRE_EXHAUSTED, 0);
    stateCooldownTicks = 0;
    break;
  }
  case LEVIATHAN_ACTION_ATTACK_RAKE:
  {
    leviathanResetActionCooldownTicks(moby, LEVIATHAN_ATTACK_ACTION_RAKE);
    LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
    vars->LaserActionId = pvars->MobVars.ActionId;
    pvars->MobVars.AttackCooldownTicks = pvars->MobVars.Config.AttackCooldownTickCount;
    stateCooldownTicks = 0;
    break;
  }
	case LEVIATHAN_ACTION_SPAWN:
	{
		// disable collision
		moby->CollActive = 1;
		stateCooldownTicks = 0;
		break;
	}
	case LEVIATHAN_ACTION_WALK:
	{

		break;
	}
	case LEVIATHAN_ACTION_DIE:
	{
		// disable collision
		moby->CollActive = 1;
		break;
	}
  case LEVIATHAN_ACTION_LASER_SETUP:
  {
    pvars->MobVars.MoveVars.ForceUseTargetPosition = 1;
    stateCooldownTicks = 0;
    if (mobAmIOwner(moby) && !leviathanChooseLaserPosition(moby, pvars->MobVars.MoveVars.TargetPosition)) {
      leviathanResetActionCooldownTicks(moby, LEVIATHAN_ATTACK_ACTION_LASER);
      pvars->MobVars.MoveVars.ForceUseTargetPosition = 0;
      action = LEVIATHAN_ACTION_WALK;
    }
    break;
  }
	case LEVIATHAN_ACTION_ATTACK_SWING:
	{
		leviathanResetActionCooldownTicks(moby, LEVIATHAN_ATTACK_ACTION_SWING);
		pvars->MobVars.AttackCooldownTicks = pvars->MobVars.Config.AttackCooldownTickCount;
		stateCooldownTicks = 0;
		break;
	}
	case LEVIATHAN_ACTION_ATTACK_STAB:
	{
		leviathanResetActionCooldownTicks(moby, LEVIATHAN_ATTACK_ACTION_STAB);
		pvars->MobVars.AttackCooldownTicks = pvars->MobVars.Config.AttackCooldownTickCount;
		stateCooldownTicks = 0;
		break;
	}
	case LEVIATHAN_ACTION_ATTACK_LASER:
	case LEVIATHAN_ACTION_ATTACK_LASER_LOCKON:
	{
    pvars->MobVars.MoveVars.ForceUseTargetPosition = 1;
		leviathanResetActionCooldownTicks(moby, LEVIATHAN_ATTACK_ACTION_LASER);
    LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
    vars->LaserActionId = pvars->MobVars.ActionId;
    vars->LaserTargetInitialized = 0;
		pvars->MobVars.AttackCooldownTicks = pvars->MobVars.Config.AttackCooldownTickCount;
		stateCooldownTicks = 0;
		break;
	}
	case LEVIATHAN_ACTION_ATTACK_PROJECTILE:
	{
    LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
    vars->LaserTargetInitialized = 0;
    leviathanUpdateLaserTarget(moby, 0);
		leviathanComputeLaserTargets(moby);
		pvars->MobVars.AttackCooldownTicks = pvars->MobVars.Config.AttackCooldownTickCount;
		break;
	}
	case LEVIATHAN_ACTION_FLINCH:
	case LEVIATHAN_ACTION_BIG_FLINCH:
	{
		pvars->MobVars.FlinchCooldownTicks = LEVIATHAN_FLINCH_COOLDOWN_TICKS;
		stateCooldownTicks = 0;
		break;
	}
	default:
	{
		break;
	}
	case LEVIATHAN_ACTION_ROAM:
    {
      // if we're in a spawner
      // then let it determine where we roam
      if (moby->PParent && moby->PParent->OClass == SPAWNER_OCLASS) {
        spawnerOnChildGetRandomRoamTarget(moby->PParent, moby, pvars->MobVars.MoveVars.TargetPosition);
      }
      break;
    }
		}

	//
	if (action != pvars->MobVars.Action)
		pvars->MobVars.CurrentActionForTicks = 0;

	pvars->MobVars.Action = action;
	pvars->MobVars.NextAction = -1;
	pvars->MobVars.ActionCooldownTicks = stateCooldownTicks;
  if (leviathanUsesDefaultActions(moby)) leviathanBeginAction(moby, action);
}

//--------------------------------------------------------------------------
short leviathanGetArmor(Moby *moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  int bangles = pvars->MobVars.Config.Bangles;
  if (vars->ArmorHits >= leviathanGetArmorBreakHits(moby))
    bangles &= ~LEVIATHAN_ARMOR_BANGLES;
  return bangles;
}

//--------------------------------------------------------------------------
int leviathanIsLaserAttackAction(int action)
{
  return action == LEVIATHAN_ACTION_ATTACK_LASER || action == LEVIATHAN_ACTION_ATTACK_LASER_LOCKON || action == LEVIATHAN_ACTION_ATTACK_RAKE;
}

//--------------------------------------------------------------------------
int leviathanIsLaserAction(int action)
{
  return action == LEVIATHAN_ACTION_LASER_SETUP || action == LEVIATHAN_ACTION_LASER_EXHAUSTED || leviathanIsLaserAttackAction(action);
}

//--------------------------------------------------------------------------
int leviathanIsExhausted(Moby *moby)
{
	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
  return pvars->MobVars.Action == LEVIATHAN_ACTION_LASER_EXHAUSTED &&
    pvars->MobVars.CurrentActionForTicks < LEVIATHAN_LASER_RECOVERY_TICKS;
}

//--------------------------------------------------------------------------
int leviathanGetStabStuckTicks(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  LeviathanMobVars_t* vars = pvars->AdditionalMobVarsPtr;
  int breakHits = leviathanGetArmorBreakHits(moby);
  int lastArmoredHit = breakHits > 1 ? breakHits - 1 : 1;
  float progress = clamp(vars->ArmorHits / (float)lastArmoredHit, 0, 1);
  return LEVIATHAN_MELEE_STAB_MISS_HOLD_MAX_TICKS + progress *
    (LEVIATHAN_MELEE_STAB_MISS_HOLD_MIN_TICKS - LEVIATHAN_MELEE_STAB_MISS_HOLD_MAX_TICKS);
}

//--------------------------------------------------------------------------
int leviathanIsStabStuck(Moby* moby)
{
  struct MobPVar* pvars = moby->PVar;
  return leviathanUsesDefaultActions(moby) && pvars->MobVars.Action == LEVIATHAN_ACTION_STAB_STUCK &&
    pvars->MobVars.CurrentActionForTicks < leviathanGetStabStuckTicks(moby);
}

//--------------------------------------------------------------------------
int leviathanIsAttacking(Moby *moby)
{
	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;

	switch (pvars->MobVars.Action)
	{
  case LEVIATHAN_ACTION_ATTACK_RAKE:
    return pvars->MobVars.CurrentActionForTicks < leviathanGetRakeDurationTicks(moby) + LEVIATHAN_RAKE_RECOVERY_TICKS;
	case LEVIATHAN_ACTION_ATTACK_LASER:
	case LEVIATHAN_ACTION_ATTACK_LASER_LOCKON:
    return pvars->MobVars.CurrentActionForTicks < LEVIATHAN_LASER_WINDUP_TICKS + leviathanGetLaserDurationTicks(moby);
  case LEVIATHAN_ACTION_LASER_EXHAUSTED:
    return leviathanIsExhausted(moby);
	case LEVIATHAN_ACTION_ATTACK_SWING:
		return !pvars->MobVars.AnimationLooped;
	case LEVIATHAN_ACTION_ATTACK_STAB:
    // let the owner resolve a miss even if a fast animation stepped past the hold pose
    if (leviathanUsesDefaultActions(moby) && mobAmIOwner(moby) &&
        !((LeviathanMobVars_t*)pvars->AdditionalMobVarsPtr)->StabHit) return 1;
		return !pvars->MobVars.AnimationLooped;
  case LEVIATHAN_ACTION_STAB_STUCK:
    return leviathanIsStabStuck(moby) || !pvars->MobVars.AnimationLooped;
	default:
		return 0;
	}
}

//--------------------------------------------------------------------------
int leviathanCanNonOwnerTransitionToAction(Moby* moby, int action)
{
  return 0;
}

//--------------------------------------------------------------------------
int leviathanShouldForceStateUpdateOnAction(Moby *moby, int action)
{
	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
  int currentAction = pvars->MobVars.Action;
  if (leviathanUsesDefaultActions(moby) && (leviathanIsCommittedAction(action) ||
      leviathanIsCommittedAction(currentAction) || action == LEVIATHAN_ACTION_STRAFE || currentAction == LEVIATHAN_ACTION_STRAFE ||
      action == LEVIATHAN_ACTION_STAB_STUCK || currentAction == LEVIATHAN_ACTION_STAB_STUCK))
    return 1;

	// only let owner choose states for boss
	// since for this boss it is critical it syncs well
	if (leviathanIsBoss(moby))
		return 1;


	// only send action updates at regular intervals, unless dying
	// or if we're entering/leaving the roaming/laser/chase states
	if (action == LEVIATHAN_ACTION_DIE)
		return 1;
  if (currentAction == LEVIATHAN_ACTION_ROAM || action == LEVIATHAN_ACTION_ROAM)
    return 1;
	if (action == LEVIATHAN_ACTION_FLINCH || action == LEVIATHAN_ACTION_BIG_FLINCH)
		return 1;
  if (leviathanIsLaserAction(currentAction) || leviathanIsLaserAction(action))
    return 1;
	if (currentAction == LEVIATHAN_ACTION_CHASE || action == LEVIATHAN_ACTION_CHASE)
		return 1;

	return 0;
}

//--------------------------------------------------------------------------
int leviathanIsSpawning(struct MobPVar *pvars)
{
	return pvars->MobVars.Action == LEVIATHAN_ACTION_SPAWN && !pvars->MobVars.AnimationLooped;
}

//--------------------------------------------------------------------------
int leviathanCanAttack(struct MobPVar *pvars)
{
	return pvars->MobVars.AttackCooldownTicks == 0;
}

//--------------------------------------------------------------------------
int leviathanIsFlinching(Moby *moby)
{
	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
  return (moby->AnimSeqId == LEVIATHAN_ANIM_BIG_FLINCH || moby->AnimSeqId == LEVIATHAN_ANIM_HUGE_FLINCH) && !pvars->MobVars.AnimationLooped;
}

//--------------------------------------------------------------------------
int leviathanIsDying(Moby *moby)
{
	struct MobPVar *pvars = (struct MobPVar *)moby->PVar;
	return pvars->MobVars.Action == LEVIATHAN_ACTION_DIE;
}

//--------------------------------------------------------------------------
int leviathanShouldChase(Moby *moby)
{
  if (!leviathanIsActionEnabled(moby, LEVIATHAN_ATTACK_ACTION_CHASE)) return 0;
  struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
  Moby* target = pvars->MobVars.MoveVars.Target;

  if (!target)
    return 0;
  if (pvars->MobVars.Action != LEVIATHAN_ACTION_CHASE && !leviathanGetActionReady(moby, LEVIATHAN_ATTACK_ACTION_CHASE))
    return 0;

  return !pvars->MobVars.MoveVars.IsStuck;
}

//--------------------------------------------------------------------------
int leviathanCreate(struct MobCreateArgs* args)
{
  return leviathanCreateWithExtraVars(args, sizeof(LeviathanMobVars_t));
}

//--------------------------------------------------------------------------
int leviathanCreateWithExtraVars(struct MobCreateArgs* args, int extraVarsSize)
{
  VECTOR position = {0,0,1,0};
	struct MobSpawnEventArgs spawnArgs;

  struct MobSpawnParams* spawnParams = &MapConfig.MobSpawnParams[args->SpawnParamsIdx];

	// create guber object
	GuberEvent * guberEvent = 0;
	guberMobyCreateSpawned(spawnParams->OClass, sizeof(struct MobPVar) + extraVarsSize, &guberEvent, NULL);
	if (guberEvent)
	{
    if (MapConfig.Functions.ModePopulateSpawnArgsFunc) {
      MapConfig.Functions.ModePopulateSpawnArgsFunc(&spawnArgs, args);
    }

		u8 random = (u8)rand(100);
    int parentUid = -1;
    if (args->Parent)
      parentUid = guberGetUID(args->Parent);


    // spawn slightly above point
    vector_add(position, position, args->Position);
    char yaw = args->Yaw * 32;

		guberEventWrite(guberEvent, position, 12);
		guberEventWrite(guberEvent, &yaw, 1);
		guberEventWrite(guberEvent, &args->SpawnFromUID, 4);
		guberEventWrite(guberEvent, &parentUid, 4);
		guberEventWrite(guberEvent, &args->Userdata, 4);
		guberEventWrite(guberEvent, &random, 1);
		guberEventWrite(guberEvent, &args->Behavior, 1);
		guberEventWrite(guberEvent, &spawnArgs, sizeof(struct MobSpawnEventArgs));
	}
	else
	{
		DPRINTF("failed to guberevent mob\n");
	}

  return guberEvent != NULL;
}

//--------------------------------------------------------------------------
int leviathanIsRoaming(struct MobPVar* pvars)
{
	return pvars->MobVars.Action == LEVIATHAN_ACTION_ROAM;
}
