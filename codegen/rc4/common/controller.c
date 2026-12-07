/***************************************************
 * FILENAME :		controller.c
 * 
 * DESCRIPTION :
 * 		Handles logic for the controllers.
 * 		
 * AUTHOR :			Daniel "Dnawrkshp" Gerendasy
 */

#include <limits.h>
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
#include <libdl/music.h>
#include <libdl/sound.h>
#include <libdl/patch.h>
#include <libdl/ui.h>
#include <libdl/graphics.h>
#include <libdl/spawnpoint.h>
#include <libdl/collision.h>
#include <libdl/color.h>
#include <libdl/utils.h>
#include <libdl/random.h>
#include "maputils.h"
#include "dummy.h"
#include "checkpoint.h"
#include "gate.h"
#include "mover.h"
#include "controller.h"
#include "voicebox.h"

#if TIMER
#include "timer.h"
#endif

#if DREAD_GATE
#include "dreadgate.h"
#endif

#if OBSTACLE
#include "config.h"
#endif

#if RAIDS
#include "utils.h"
#include "mobys/npc.h"
#include "mobys/dialogsequence.h"
#include "ambience/announcers.h"
#include "stats.h"
#include "mobys/rewardbank.h"
#include "mobys/spawner.h"
#include "mobys/ammocrate.h"
#endif

#if DEBUG
#define DLOG(moby, format, ...) if (((struct ControllerPVar*)moby->PVar)->Log) { DPRINTF("uid:%d " format, (moby)->UID, ##__VA_ARGS__); }
#else
#define DLOG(moby, format, ...) 
#endif

int controllerInitialized = 0;

#if RAIDS
int playerKillsLast[GAME_MAX_PLAYERS][MOB_DAMAGE_SOURCE_COUNT-1][MAX_MOB_SPAWN_PARAMS] = {};
#endif
float playerHealthLast[GAME_MAX_PLAYERS] = {};
s16 controllerPlayerStateLast[GAME_MAX_PLAYERS] = {};

//--------------------------------------------------------------------------
int controllerAmIOwner(Moby* moby)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  return gameAmIHost() || pvars->NoSync;
}

//--------------------------------------------------------------------------
int controllerValidateMobyRef(Moby* target, int uid)
{
  if (!target || target->UID != uid || mobyIsDestroyed(target)) {
    return 0;
  }

  return 1;
}

//--------------------------------------------------------------------------
void controllerSetTriggerMoby(Moby* moby, Moby* triggerMoby)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  pvars->State.TriggeredByMoby = triggerMoby;
}

//--------------------------------------------------------------------------
int controllerAnyTriggerActivated(Moby* moby)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  
  return pvars->State.TriggersActivated;
}

//--------------------------------------------------------------------------
int controllerConditionCompare(float currentValue, float lastValue, float comparisonValue, enum ControllerCompareType comparison)
{
  int result = 0;
  float delta = currentValue - lastValue;
  switch (comparison) {
    case CONTROLLER_COMPARE_EQUAL: result = currentValue == comparisonValue; break;
    case CONTROLLER_COMPARE_NOTEQUAL: result = currentValue != comparisonValue; break;
    case CONTROLLER_COMPARE_LESS: result = currentValue < comparisonValue; break;
    case CONTROLLER_COMPARE_LEQUAL: result = currentValue <= comparisonValue; break;
    case CONTROLLER_COMPARE_GREATER: result = currentValue > comparisonValue; break;
    case CONTROLLER_COMPARE_GEQUAL: result = currentValue >= comparisonValue; break;
    case CONTROLLER_COMPARE_CHANGED_TO: result = delta != 0 && currentValue == comparisonValue; break;
    case CONTROLLER_COMPARE_INCREASED_BY: result = delta == comparisonValue; break;
    case CONTROLLER_COMPARE_DECREASED_BY: result = delta == -comparisonValue; break;
    case CONTROLLER_COMPARE_INCREASED_BY_AT_LEAST: result = delta >= comparisonValue; break;
    case CONTROLLER_COMPARE_DECREASED_BY_AT_LEAST: result = -delta >= comparisonValue; break;
    case CONTROLLER_COMPARE_INCREASED: result = delta > 0; break;
    case CONTROLLER_COMPARE_DECREASED: result = delta < 0; break;
    case CONTROLLER_COMPARE_CHANGED: result = delta != 0; break;
    case CONTROLLER_COMPARE_UNCHANGED: result = delta == 0; break;
  }

  return result;
}

//--------------------------------------------------------------------------
int controllerIsMobyStateConditionTrue(Moby* moby, int conditionIdx)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];

  // invalid moby
  int targetState = -1; // destroyed
  // int cValue = condition->MobyState.State;
  Moby* target = condition->Moby;
  if (!target) return 0;
  if (controllerValidateMobyRef(target, condition->MobyUID))
    targetState = target->State;

  float delta = targetState - pvars->State.LastValue[conditionIdx];
  int result = controllerConditionCompare(targetState, pvars->State.LastValue[conditionIdx], condition->MobyState.State, condition->MobyState.CompareType);

  pvars->State.CounterValue[conditionIdx] = (condition->MobyState.CompareType >= CONTROLLER_COMPARE_INCREASED_BY) ? delta : targetState;
  pvars->State.LastValue[conditionIdx] = targetState;
  return result;
}

//--------------------------------------------------------------------------
int controllerIsCuboidConditionTrue(Moby* moby, int conditionIdx, char validPlayers[GAME_MAX_PLAYERS])
{
  int j;
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  int cuboidIdx = condition->Cuboid.CuboidIdx;
  SpawnPoint* triggerCuboid = spawnPointGet(cuboidIdx);
  int pSucceeded = 0, pCount = 0, pHostSucceeded = 0;
  int npcSucceeded = 0, npcCount = 0;
  int mobySucceeded = 0, mobyCount = 0;

  // no trigger by
  if (cuboidIdx < 0) return 0;
  if (!condition->Cuboid.TriggerBy) return 0;

  // check for all players
  if (condition->Cuboid.TriggerBy & CONTROLLER_CUBOID_TRIGGER_BY_CHECK_ALL_PLAYERS) {
    for (j = 0; j < GAME_MAX_PLAYERS; ++j) {
      Player* p = playerGetFromIndex(j);
      if (!playerIsValid(p) || (!condition->Cuboid.IncludeDead && playerIsDead(p))) continue;

      int isHost = (p->IsLocal && controllerAmIOwner(moby)) || (p->pNetPlayer->netClientIndex == gameGetHostId());

      // check if player is inside the cuboid
      int isInside = spawnPointIsPointInside(triggerCuboid, p->PlayerPosition, NULL);
      if (isInside != condition->Cuboid.InteractType && validPlayers[j]) {
        ++pSucceeded;
        pvars->State.TriggeredByMoby = p->PlayerMoby;
        if (isHost) ++pHostSucceeded;
      } else {
        validPlayers[j] = 0;
      }

      ++pCount;
    }
  }

  // check for only host/local
  else if (condition->Cuboid.TriggerBy & CONTROLLER_CUBOID_TRIGGER_BY_HOST) {
    for (j = 0; j < GAME_MAX_PLAYERS; ++j) {
      Player* p = playerGetFromIndex(j);
      if (!playerIsValid(p) || (!condition->Cuboid.IncludeDead && playerIsDead(p))) continue;
      
      int isHost = (p->IsLocal && controllerAmIOwner(moby)) || (p->pNetPlayer->netClientIndex == gameGetHostId());
      if (!isHost) continue;

      // check if player is inside the cuboid
      int isInside = spawnPointIsPointInside(triggerCuboid, p->PlayerPosition, NULL);
      if (isInside != condition->Cuboid.InteractType && validPlayers[j]) {
        ++pSucceeded;
        ++pHostSucceeded;
        pvars->State.TriggeredByMoby = p->PlayerMoby;
      } else {
        validPlayers[j] = 0;
      }

      ++pCount;
    }
  }

  // check for npcs
#if RAIDS
  if (condition->Cuboid.TriggerBy & CONTROLLER_CUBOID_TRIGGER_BY_CHECK_NPC) {
    Moby* npcMoby = mobyListGetStart();
    Moby* mEnd = mobyListGetEnd();
    while (npcMoby < mEnd) {
      if (!mobyIsDestroyed(npcMoby) && mobyIsMob(npcMoby)) {
          
        // check if moby is inside the cuboid
        int isInside = spawnPointIsPointInside(triggerCuboid, npcMoby->Position, NULL);
        if (isInside != condition->Cuboid.InteractType) {
          ++npcSucceeded;
          pvars->State.TriggeredByMoby = npcMoby;
        }

        ++npcCount;
      }

      ++npcMoby;
    }
  }
#endif

  if (condition->Cuboid.TriggerBy & CONTROLLER_CUBOID_TRIGGER_BY_MOBY) {
    Moby* condMoby = condition->Moby;
    if (condMoby && !mobyIsDestroyed(condMoby)) {
        
      // check if moby is inside the cuboid
      int isInside = spawnPointIsPointInside(triggerCuboid, condMoby->Position, NULL);
      if (isInside != condition->Cuboid.InteractType) {
        ++mobySucceeded;
        pvars->State.TriggeredByMoby = condMoby;
      }

      ++mobyCount;
    }
  }

  int hasAnyPlayer = pSucceeded > 0 && pCount > 0;
  int hasAllPlayers = pSucceeded > 0 && pSucceeded == pCount;
  int hasNoPlayers = pSucceeded == 0 && pCount > 0;
  int hasHostPlayer = pHostSucceeded > 0;
  int hasAnyNpc = npcSucceeded > 0 && npcCount > 0;
  int hasAllNpcs = npcSucceeded > 0 && npcSucceeded == npcCount;
  int hasNoNpcs = npcSucceeded == 0; // && npcCount > 0;
  int hasMoby = mobySucceeded > 0 && mobyCount > 0;
  int succeeded = 0, count = 0;

  for (j = 0; j < 8; ++j) {
    int bit = 1 << j;
    if ((condition->Cuboid.TriggerBy & bit)) {
      switch (bit) {
        case CONTROLLER_CUBOID_TRIGGER_BY_ANY_PLAYER: succeeded += hasAnyPlayer; break;
        case CONTROLLER_CUBOID_TRIGGER_BY_ALL_PLAYERS: succeeded += hasAllPlayers; break;
        case CONTROLLER_CUBOID_TRIGGER_BY_NO_PLAYERS: succeeded += hasNoPlayers; break;
        case CONTROLLER_CUBOID_TRIGGER_BY_HOST: succeeded += hasHostPlayer; break;
        case CONTROLLER_CUBOID_TRIGGER_BY_ANY_NPC: succeeded += hasAnyNpc; break;
        case CONTROLLER_CUBOID_TRIGGER_BY_ALL_NPCS: succeeded += hasAllNpcs; break;
        case CONTROLLER_CUBOID_TRIGGER_BY_NO_NPCS: succeeded += hasNoNpcs; break;
        case CONTROLLER_CUBOID_TRIGGER_BY_MOBY: succeeded += hasMoby; break;
      }
      ++count;
    }
  }

  return succeeded > 0 && (!condition->Cuboid.TriggerByAll || succeeded == count);
}

//--------------------------------------------------------------------------
int controllerIsPlayerButtonConditionTrue(Moby* moby, int conditionIdx, char validPlayers[GAME_MAX_PLAYERS])
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  int j;
  int succeeded = 0;

  int acceptsHost = (condition->PlayerButtons.PlayerMask & CONTROLLER_PLAYER_MASK_HOST) && controllerAmIOwner(moby);
  for (j = 0; j < GAME_MAX_PLAYERS; ++j) {
    Player* p = playerGetFromIndex(j);
    if (!playerIsValid(p) || playerIsDead(p)) continue;

    int bit = 1 << j;
    if ((condition->PlayerButtons.PlayerMask & bit) != 0 || (acceptsHost && p->IsLocal)) {
      // check if player has button mask
      int hasButtonMask = playerPadGetButton(p, condition->PlayerButtons.PadMask);
      if (hasButtonMask && validPlayers[j]) {
        ++succeeded;
        pvars->State.TriggeredByMoby = p->PlayerMoby;
        pvars->State.CounterValue[conditionIdx] = p->PlayerId;
      } else {
        validPlayers[j] = 0;
      }
    }
  }

  return succeeded > 0;
}

//--------------------------------------------------------------------------
int controllerIsPlayerStateConditionTrue(Moby* moby, int conditionIdx, char validPlayers[GAME_MAX_PLAYERS])
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  int playerCount = 0;
  int playerMatch = 0;
  int acceptsHost = (condition->PlayerState.PlayerMask & CONTROLLER_PLAYER_MASK_HOST) && controllerAmIOwner(moby);
  int i;

  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!playerIsValid(player)) {
      validPlayers[i] = 0;
      continue;
    }

    int bit = 1 << i;
    if (!(condition->PlayerState.PlayerMask & bit) && !(acceptsHost && player->IsLocal)) {
      validPlayers[i] = 0;
      continue;
    }

    // include death states and suppress changes before the first cached sample
    int value = player->PlayerState;
    int lastValue = controllerPlayerStateLast[i];
    if (lastValue < 0) lastValue = value;
    int result = controllerConditionCompare(value, lastValue, condition->PlayerState.State, condition->PlayerState.CompareType);
    ++playerCount;
    if (result && validPlayers[i]) {
      ++playerMatch;
      pvars->State.TriggeredByMoby = player->PlayerMoby;
      pvars->State.CounterValue[conditionIdx] = condition->PlayerState.CompareType >= CONTROLLER_COMPARE_INCREASED_BY ? value - lastValue : value;
    } else {
      validPlayers[i] = 0;
    }
  }

  return playerMatch > 0 && (!condition->PlayerState.MatchAllPlayers || playerMatch == playerCount);
}

//--------------------------------------------------------------------------
int controllerIsDelayConditionTrue(Moby* moby, int conditionIdx)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  
  int startTime = pvars->State.DelayStartTime[conditionIdx];
  if (startTime <= 0) pvars->State.DelayStartTime[conditionIdx] = startTime = gameGetTime();

  if (condition->Delay.Milliseconds < (gameGetTime() - startTime)) {
    //pvars->State.DelayStartTime[conditionIdx] = startTime = gameGetTime();
    return 1;
  }

  return 0;
}

//--------------------------------------------------------------------------
int controllerIsXORConditionTrue(Moby* moby, int conditionIdx)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;

  return !pvars->State.TriggersActivated;
}

//--------------------------------------------------------------------------
int controllerIsNpcTargetCuboidConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  int cuboidIdx = condition->NPCTargetCuboid.CuboidIdx;
  if (cuboidIdx < 0) return 0;

  Moby* npcMoby = condition->Moby;
  SpawnPoint* triggerCuboid = spawnPointGet(cuboidIdx);

  if (!npcMoby) return 0;
  if (!triggerCuboid) return 0;
  if (mobyIsDestroyed(npcMoby) || !mobyIsNpc(npcMoby)) return 0;

  struct NpcPVar* npcPvars = npcGetPVars(npcMoby);

  if (!npcPvars) return 0;
  Moby* npcTargetMoby = npcPvars->Mob.MobVars.MoveVars.Target;
  if (!npcTargetMoby) return 0;

  if (!condition->NPCTargetCuboid.IncludeDead) {
    Player* targetPlayer = mobyGetPlayer(npcTargetMoby);
    if (targetPlayer && playerIsDead(targetPlayer)) return 0;
  }

  int isInside = spawnPointIsPointInside(triggerCuboid, npcTargetMoby->Position, NULL);
  return condition->NPCTargetCuboid.InteractType != isInside;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerIsNpcTargetMobyConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  Moby* npcMoby = condition->Moby;
  if (!controllerValidateMobyRef(npcMoby, condition->MobyUID) || !mobyIsNpc(npcMoby) || !npcMoby->PVar) return 0;

  struct NpcPVar* npcPvars = npcGetPVars(npcMoby);
  Moby* npcTargetMoby = npcPvars->Mob.MobVars.MoveVars.Target;
  switch (condition->NPCTargetMoby.CompareType) {
    case CONTROLLER_COMPARE_EQUAL: return npcTargetMoby == condition->NPCTargetMoby.TargetMoby;
    case CONTROLLER_COMPARE_NOTEQUAL: return npcTargetMoby != condition->NPCTargetMoby.TargetMoby;
    default: return 0;
  }
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerDifficultyConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  pvars->State.CounterValue[conditionIdx] = MapConfig.State->DifficultyStars;
  return MapConfig.State && (condition->Difficulty.Mask & (1 << MapConfig.State->DifficultyStars)) != 0;
#endif

  return 1;
}

//--------------------------------------------------------------------------
int controllerCheckpointConditionTrue(Moby* moby, int conditionIdx)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  
  // invalid moby
  Moby* target = condition->Moby;
  if (!target || mobyIsDestroyed(target) || target->OClass != CHECKPOINT_OCLASS) {
    condition->Moby = NULL;
    return 0;
  }

  pvars->State.CounterValue[conditionIdx] = target->State;
  return target->State == condition->Checkpoint.IsActive;
}

//--------------------------------------------------------------------------
int controllerChanceConditionTrue(Moby* moby, int conditionIdx)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];

  // last value stores the ticks until the next chance roll
  if (condition->Chance.SkipTicks > 0 && pvars->State.LastValue[conditionIdx] > 0) return 0;
  pvars->State.LastValue[conditionIdx] = condition->Chance.SkipTicks > 0 ? condition->Chance.SkipTicks + 1 : 0;
  
  float r = randRange(0, 1);
  pvars->State.CounterValue[conditionIdx] = r;
  return r < condition->Chance.Probability;
}

//--------------------------------------------------------------------------
int controllerHealthConditionTrue(Moby* moby, int conditionIdx)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];

  Moby* target = condition->Moby;
  if (!controllerValidateMobyRef(target, condition->MobyUID))
    return 0;

  struct TargetVars* targetVars = mobyGetTargetVars(target);
  if (!targetVars) return 0;

  float value = targetVars->hitPoints;
  float delta = value - pvars->State.LastValue[conditionIdx];
  float lastValue = pvars->State.LastValue[conditionIdx];
  if (condition->Health.CompareType >= CONTROLLER_COMPARE_INCREASED_BY && condition->Health.Normalized && targetVars->maxHitPoints > 0) {
    value /= targetVars->maxHitPoints;
    delta /= targetVars->maxHitPoints;
    lastValue /= targetVars->maxHitPoints;
  }

  int result = controllerConditionCompare(value, lastValue, condition->Health.Value, condition->Health.CompareType);

  pvars->State.CounterValue[conditionIdx] = (condition->Health.CompareType >= CONTROLLER_COMPARE_INCREASED_BY) ? delta : value;
  pvars->State.LastValue[conditionIdx] = targetVars->hitPoints;
  return result;
}

//--------------------------------------------------------------------------
int controllerPlayerKillsConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];

  if (!condition->PlayerKills.PlayerMask) return 0;
  if (!condition->PlayerKills.WeaponMask) return 0;
  if (!condition->PlayerKills.MobMask) return 0;
  if (!MapConfig.State) return 0;
  
  int i,j,k;
  int playerCount = 0;
  int playerMatch = 0;
  int weaponCount = 0;
  int weaponMatch = 0;
  int result = 0;
  int acceptsHost = (condition->PlayerKills.PlayerMask & CONTROLLER_PLAYER_MASK_HOST) && controllerAmIOwner(moby);
  float sumValue = 0;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!playerIsValid(player)) continue;

    int bit = 1 << i;
    if ((condition->PlayerKills.PlayerMask & bit) != 0 || (acceptsHost && player->IsLocal)) {
      
      weaponCount = 0;
      weaponMatch = 0;
      for (j = 0; j < MOB_DAMAGE_SOURCE_COUNT-1; ++j) {
        int wepBit = 1 << j;
        if ((condition->PlayerKills.WeaponMask & wepBit) != 0) {
          
          result = 0;
          float mobSumKills = 0;
          float mobSumDelta = 0;
          for (k = 0; k < MAX_MOB_SPAWN_PARAMS; ++k) {
            int spawnParamBit = 1 << k;
            if ((condition->PlayerKills.MobMask & spawnParamBit) != 0) {

              int value = MapConfig.MapData->AllKills[i][j][k];
              int delta = value - playerKillsLast[i][j][k];

              result |= controllerConditionCompare(value, playerKillsLast[i][j][k], condition->PlayerKills.Value, condition->PlayerKills.CompareType);
              mobSumKills += value;
              mobSumDelta += delta;
              DLOG(moby, "condition:%d: wep:%d mob:%d value:%d delta:%d => match:%d\n", conditionIdx, j, k, value, delta, result);
            }
          }

          weaponCount++;
          sumValue += mobSumKills;
          if (result) {
            ++weaponMatch;
            pvars->State.CounterValue[conditionIdx] = (condition->PlayerKills.CompareType >= CONTROLLER_COMPARE_INCREASED_BY) ? mobSumDelta : mobSumKills;
            DLOG(moby, "condition:%d: wep:%d match\n", conditionIdx, j);
          }
        }
      }

      ++playerCount;
      if (weaponMatch > 0 && (condition->PlayerKills.MatchAllWeapons == 0 || weaponCount == weaponMatch)) {
        ++playerMatch;
        DLOG(moby, "condition:%d: player:%d match\n", conditionIdx, i);
      }
    }
  }

  float sumLastValue = pvars->State.LastValue[conditionIdx];
  float sumDelta = sumValue - sumLastValue;
  pvars->State.LastValue[conditionIdx] = sumValue;

  // run aggregate comparison
  if (condition->PlayerKills.Aggregate) {
    pvars->State.CounterValue[conditionIdx] = condition->PlayerKills.CompareType >= CONTROLLER_COMPARE_INCREASED_BY ? sumDelta : sumValue;
    result = controllerConditionCompare(sumValue, sumLastValue, condition->PlayerKills.Value, condition->PlayerKills.CompareType);
    DLOG(moby, "condition:%d: sum %f (dt: %f) => match:%d\n", conditionIdx, sumValue, sumDelta, result);
    return result;
  }

  return playerMatch > 0 && (condition->PlayerKills.MatchAllPlayers == 0 || playerCount == playerMatch);
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerPlayerHealthConditionTrue(Moby* moby, int conditionIdx)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];

  if (!condition->PlayerHealth.PlayerMask) return 0;
  
  int i;
  int playerCount = 0;
  int playerMatch = 0;
  int result = 0;
  int acceptsHost = (condition->PlayerHealth.PlayerMask & CONTROLLER_PLAYER_MASK_HOST) && controllerAmIOwner(moby);
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!player || !player->PlayerMoby || !player->GadgetBox) continue;

    int bit = 1 << i;
    if ((condition->PlayerHealth.PlayerMask & bit) != 0 || (acceptsHost && player->IsLocal)) {
  
      // get health & delta
      float value = player->Health;
      float delta = value - playerHealthLast[i];
      float lastValue = playerHealthLast[i];
      if (condition->PlayerHealth.Normalized) {
        value /= player->MaxHealth;
        delta /= player->MaxHealth;
        lastValue /= player->MaxHealth;
      }
  
      result = controllerConditionCompare(value, lastValue, condition->PlayerHealth.Value, condition->PlayerHealth.CompareType);
      ++playerCount;
      if (result) { 
        ++playerMatch;
        pvars->State.CounterValue[conditionIdx] = (condition->PlayerHealth.CompareType >= CONTROLLER_COMPARE_INCREASED_BY) ? delta : value;
      }
    }
  }

  return playerMatch > 0 && (condition->PlayerHealth.MatchAllPlayers == 0 || playerCount == playerMatch);
}

//--------------------------------------------------------------------------
int controllerPlayerCountConditionTrue(Moby* moby, int conditionIdx)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];

  if (!condition->PlayerCount.CountMask) return 0;
  if (!condition->PlayerCount.Filter) return 0;
  
  int i;
  int count = 0;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!player || !player->PlayerMoby || !player->GadgetBox) continue;

    int isDead = playerIsDead(player);
    if (isDead && (condition->PlayerCount.Filter & 2)) ++count;
    else if (!isDead && (condition->PlayerCount.Filter & 1)) ++count;
  }

  int bit = 1 << count;
  return (condition->PlayerCount.CountMask & bit) != 0;
}

//--------------------------------------------------------------------------
int controllerConditionCompareInt(s32 current, s32 delta, s32 target, enum ControllerCompareType comparison)
{
  int result = 0;
  switch (comparison) {
    case CONTROLLER_COMPARE_EQUAL: result = current == target; break;
    case CONTROLLER_COMPARE_NOTEQUAL: result = current != target; break;
    case CONTROLLER_COMPARE_LESS: result = current < target; break;
    case CONTROLLER_COMPARE_LEQUAL: result = current <= target; break;
    case CONTROLLER_COMPARE_GREATER: result = current > target; break;
    case CONTROLLER_COMPARE_GEQUAL: result = current >= target; break;
    case CONTROLLER_COMPARE_CHANGED_TO: result = delta != 0 && current == target; break;
    case CONTROLLER_COMPARE_INCREASED_BY: result = delta == target; break;
    case CONTROLLER_COMPARE_DECREASED_BY: result = delta == -(s64)target; break;
    case CONTROLLER_COMPARE_INCREASED_BY_AT_LEAST: result = delta >= target; break;
    case CONTROLLER_COMPARE_DECREASED_BY_AT_LEAST: result = -(s64)delta >= target; break;
    case CONTROLLER_COMPARE_INCREASED: result = delta > 0; break;
    case CONTROLLER_COMPARE_DECREASED: result = delta < 0; break;
    case CONTROLLER_COMPARE_CHANGED: result = delta != 0; break;
    case CONTROLLER_COMPARE_UNCHANGED: result = delta == 0; break;
  }
  return result;
}

//--------------------------------------------------------------------------
int controllerRewardBankValueConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  struct ControllerPVar* pvars = moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  if (!controllerValidateMobyRef(condition->Moby, condition->MobyUID)) return 0;
  struct RewardBankPVar* bank = rewardBankGetPVar(condition->Moby);
  if (!bank) return 0;

  if (condition->RewardBank.Field >= REWARD_BANK_FIELD_COUNT) return 0;

  s32 value = bank->Values[condition->RewardBank.Field];
  s32 delta = value - pvars->State.LastInt32Value[conditionIdx];
  pvars->State.LastInt32Value[conditionIdx] = value;
  pvars->State.CounterValue[conditionIdx] = condition->RewardBank.CompareType >= CONTROLLER_COMPARE_INCREASED_BY ? delta : value;
  return controllerConditionCompareInt(value, delta, condition->RewardBank.Value, condition->RewardBank.CompareType);
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerRewardBankHasRewardsConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  struct ControllerPVar* pvars = moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  if (!controllerValidateMobyRef(condition->Moby, condition->MobyUID)) return 0;
  if (!rewardBankGetPVar(condition->Moby)) return 0;

  return rewardBankHasRewards(condition->Moby) == (condition->RewardBank.HasRewards != 0);
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerStatConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  struct ControllerPVar* pvars = moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  s32 value, initialValue;
  if (!statsGetValue(condition->Stat.StatIdx, &value, &initialValue)) return 0;

  int bit = 1 << conditionIdx;
  s32 lastValue = pvars->State.StatValueInitialized & bit ? pvars->State.LastInt32Value[conditionIdx]
    : condition->Stat.SinceLoad ? initialValue : 0;

  // widen before subtracting, then saturate differences to the stat's int32 range
  s64 difference = (s64)value - (condition->Stat.SinceLoad ? initialValue : 0);
  s32 current = (s32)MIN(MAX(difference, INT_MIN), INT_MAX);
  difference = (s64)value - lastValue;
  s32 delta = (s32)MIN(MAX(difference, INT_MIN), INT_MAX);
  s32 target = condition->Stat.Value;
  int result = controllerConditionCompareInt(current, delta, target, condition->Stat.CompareType);
  pvars->State.LastInt32Value[conditionIdx] = value;
  pvars->State.StatValueInitialized |= bit;
  pvars->State.CounterValue[conditionIdx] = condition->Stat.CompareType >= CONTROLLER_COMPARE_INCREASED_BY ? delta : current;
  return result;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerContractStatusConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  if (!bankContractsReadyForMap())
    return 0;

  // available contracts include tasks that have not started
  RaidsPlayerBank_t* bank = bankGetLocalBank();
  int i, active = 0, available = 0;
  for (i = 0; i < bank->ContractPage.Count; ++i) {
    RaidsContract_t* contract = &bank->ContractPage.Contracts[i];
    if (!contract->Uid || !contract->RemainingSeconds
        || (contract->Flags & (RAIDS_CONTRACT_COMPLETE | RAIDS_CONTRACT_EXPIRED | RAIDS_CONTRACT_CLAIMED | RAIDS_CONTRACT_CLAIMABLE))
        || !bankContractMatchesRules(contract, condition->Contract.RuleMask))
      continue;

    available = 1;

    // only tasks need an explicit start
    if (contract->Type == RAIDS_CONTRACT_TASK && !(contract->Flags & RAIDS_CONTRACT_TASK_STARTED))
      continue;

    active = 1;
  }
  switch (condition->Contract.CompareType) {
    case CONTROLLER_CONTRACT_STATUS_INACTIVE: return !active;
    case CONTROLLER_CONTRACT_STATUS_ACTIVE: return active;
    case CONTROLLER_CONTRACT_STATUS_AVAILABLE: return available;
    default: return 0;
  }
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerContractCountConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];
  if (!bankContractsReadyForMap())
    return 0;

  RaidsContract_t* contract = bankGetContractForRule(condition->Contract.RuleIdx);
  if (!contract)
    return 0;

  // completed counts remain readable; completion rules have no count
  if (contract->Type != RAIDS_CONTRACT_KILL && contract->Type != RAIDS_CONTRACT_TASK)
    return 0;
  if (!(contract->Flags & RAIDS_CONTRACT_COMPLETE)
      && (!contract->RemainingSeconds || (contract->Flags & RAIDS_CONTRACT_EXPIRED)))
    return 0;

  float value = *bankGetContractCountValue(contract);
  float lastValue = pvars->State.LastValue[conditionIdx];
  float delta = value - lastValue;
  int result = controllerConditionCompare(value, lastValue, condition->Contract.Value, condition->Contract.CompareType);

  pvars->State.CounterValue[conditionIdx] = (condition->Contract.CompareType >= CONTROLLER_COMPARE_INCREASED_BY) ? delta : value;
  pvars->State.LastValue[conditionIdx] = value;
  return result;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerCounterConditionTrue(Moby* moby, int conditionIdx)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];

  Moby* target = condition->Moby;
  if (!controllerValidateMobyRef(target, condition->MobyUID) || !target->PVar || target->OClass != COUNTER_MOBY_OCLASS)
    return 0;
  
  float value = *(float*)target->PVar;
  float delta = value - pvars->State.LastValue[conditionIdx];
  int result = controllerConditionCompare(value, pvars->State.LastValue[conditionIdx], condition->Counter.Value, condition->Counter.CompareType);

  pvars->State.CounterValue[conditionIdx] = (condition->Counter.CompareType >= CONTROLLER_COMPARE_INCREASED_BY) ? delta : value;
  pvars->State.LastValue[conditionIdx] = value;
  return result;
}

//--------------------------------------------------------------------------
int controllerChallengeConditionTrue(Moby* moby, int conditionIdx)
{
#if RAIDS
  if (!MapConfig.State) return 0;

  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[conditionIdx];

  int idx = condition->Challenge.ChallengeIdx;
  int bit = 1 << idx;
  int expectedValue = condition->Challenge.Value;
  int isCompleted = (MapConfig.State->CurrentMapStats.ChallengesMask & bit) != 0;

  return isCompleted == expectedValue;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerCustomConditionTrue(Moby* moby, int index)
{
  struct ControllerPVar* pvars = moby->PVar;
  struct ControllerCondition* condition = &pvars->Conditions[index];
  u32 function = condition->Custom.Function;
  if (!function || function >= controllerConditionCallbackCount || !controllerConditionCallbacks[function]) return 0;

  struct ControllerConditionCallbackArgs args = {
    .ControllerMoby = moby, .Condition = condition, .ConditionIndex = index,
    .TriggeredByMoby = pvars->State.TriggeredByMoby, .Userdata = condition->Custom.Userdata,
    .IsAuthoritative = controllerAmIOwner(moby), .Result = 0
  };
  controllerConditionCallbacks[function](&args);
  return args.Result != 0;
}

//--------------------------------------------------------------------------
int controllerCustomTarget(Moby* moby, int index)
{
  struct ControllerPVar* pvars = moby->PVar;
  struct ControllerTarget* target = &pvars->Targets[index];
  u32 function = target->Custom.Function;
  if (!function || function >= controllerTargetCallbackCount || !controllerTargetCallbacks[function]) return 0;

  struct ControllerTargetCallbackArgs args = {
    .ControllerMoby = moby, .Target = target, .TargetIndex = index,
    .TriggeredByMoby = pvars->State.TriggeredByMoby, .Userdata = target->Custom.Userdata,
    .IsAuthoritative = controllerAmIOwner(moby), .Changed = 1
  };
  controllerTargetCallbacks[function](&args);
  return args.Changed != 0;
}

//--------------------------------------------------------------------------
void controllerUpdateTriggers(Moby* moby)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  int i,j;
  int succeeded = 0;
  int count = 0;
  char validPlayers[GAME_MAX_PLAYERS];
  memset(validPlayers, 1, sizeof(validPlayers));

  // advance chance cooldowns even when an earlier condition fails
  for (i = 0; i < CONTROLLER_MAX_CONDITIONS; ++i) {
    if (pvars->Conditions[i].ConditionType == CONTROLLER_CONDITION_TYPE_CHANCE && pvars->State.LastValue[i] > 0)
      pvars->State.LastValue[i] -= 1;
  }

  for (i = 0; i < CONTROLLER_MAX_CONDITIONS; ++i) {
    switch (pvars->Conditions[i].ConditionType) {
      case CONTROLLER_CONDITION_TYPE_CUSTOM_FUNCTION: count += 1; succeeded += controllerCustomConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_CUBOID: count += 1; succeeded += controllerIsCuboidConditionTrue(moby, i, validPlayers); break;
      case CONTROLLER_CONDITION_TYPE_MOBY_STATE: count += 1; succeeded += controllerIsMobyStateConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_PLAYER_BUTTON: count += 1; succeeded += controllerIsPlayerButtonConditionTrue(moby, i, validPlayers); break;
      case CONTROLLER_CONDITION_TYPE_PLAYER_STATE: count += 1; succeeded += controllerIsPlayerStateConditionTrue(moby, i, validPlayers); break;
      case CONTROLLER_CONDITION_TYPE_DELAY: count += 1; succeeded += controllerIsDelayConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_XOR: count += 1; succeeded += controllerIsXORConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_NPC_TARGET_CUBOID: count += 1; succeeded += controllerIsNpcTargetCuboidConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_NPC_TARGET_MOBY: count += 1; succeeded += controllerIsNpcTargetMobyConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_DIFFICULTY: count += 1; succeeded += controllerDifficultyConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_CHECKPOINT: count += 1; succeeded += controllerCheckpointConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_CHANCE: count += 1; succeeded += controllerChanceConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_HEALTH: count += 1; succeeded += controllerHealthConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_PLAYER_KILLS: count += 1; succeeded += controllerPlayerKillsConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_PLAYER_HEALTH: count += 1; succeeded += controllerPlayerHealthConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_PLAYER_COUNT: count += 1; succeeded += controllerPlayerCountConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_CONTRACT_STATUS: count += 1; succeeded += controllerContractStatusConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_CONTRACT_COUNT: count += 1; succeeded += controllerContractCountConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_STAT: count += 1; succeeded += controllerStatConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_REWARD_BANK_VALUE: count += 1; succeeded += controllerRewardBankValueConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_REWARD_BANK_HAS_REWARDS: count += 1; succeeded += controllerRewardBankHasRewardsConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_COUNTER: count += 1; succeeded += controllerCounterConditionTrue(moby, i); break;
      case CONTROLLER_CONDITION_TYPE_CHALLENGE: count += 1; succeeded += controllerChallengeConditionTrue(moby, i); break;
      default: break;
    }

    // stop when condition fails
    if (pvars->TriggerIfAllTrue && succeeded < count) {
      
      // also reset any delays that weren't yet hit
      // if the condition we stopped on was not a delay
      if (pvars->Conditions[i].ConditionType != CONTROLLER_CONDITION_TYPE_DELAY) {
        for (j = i+1; j < CONTROLLER_MAX_CONDITIONS; ++j) {
          if (pvars->Conditions[j].ConditionType == CONTROLLER_CONDITION_TYPE_DELAY)
            pvars->State.DelayStartTime[j] = 0;
        }
      }
      
      // if XOR reset any previous delays
      if (pvars->Conditions[i].ConditionType == CONTROLLER_CONDITION_TYPE_XOR) {
        for (j = i-1; j >= 0; --j) {
          if (pvars->Conditions[j].ConditionType == CONTROLLER_CONDITION_TYPE_DELAY)
            pvars->State.DelayStartTime[j] = 0;
        }
      }
      
      break;
    }
  }

  // update activate
  pvars->State.TriggersActivated = (succeeded == 0 && count == 0)
                                || (succeeded > 0 && pvars->TriggerIfAllTrue == 0)
                                || (succeeded > 0 && succeeded == count && pvars->TriggerIfAllTrue == 1);
}

//--------------------------------------------------------------------------
int controllerControlMobyState(Moby* moby, struct ControllerTarget* target)
{
  int state = target->Moby.State;
  Moby* targetMoby = target->Moby.Moby;
  if (!targetMoby || mobyIsDestroyed(targetMoby)) return 0;

  if (target->TargetUpdateType == CONTROLLER_TARGET_UPDATE_TYPE_MOBY_STATE_FROM_COUNTER) {
    Moby* counterMoby = target->Moby.CounterMoby;
    if (!counterMoby || !counterMoby->PVar || mobyIsDestroyed(counterMoby) || counterMoby->OClass != COUNTER_MOBY_OCLASS) return 0;

    float value = *(float*)counterMoby->PVar;
    if (!(value >= -1 && value <= 127)) return 0;
    state = (int)value;
  }

  if (target->TargetUpdateType == CONTROLLER_TARGET_UPDATE_TYPE_MOBY_STATE_ADDITIVE)
    state += targetMoby->State;

  DLOG(moby, "controller set %08X state %d=>%d\n", (u32)targetMoby, targetMoby->State, state);

  // only when state changes
  if (targetMoby->State == state) return 0;

  // negative is destroyed
  if (state < 0) {
    switch (targetMoby->OClass) {
#if DREAD_GATE
      case DREAD_GATE_OCLASS: dreadGateDestroy(targetMoby); break;
#endif
      default: guberMobyDestroy(targetMoby); break;
    }
    return 1;
  }

  // handle special cases
  switch (targetMoby->OClass) {
#if RAIDS
    case SPAWNER_OCLASS: if (controllerAmIOwner(moby)) { spawnerBroadcastNewState(targetMoby, state); }; break;
    case AMMOCRATE_OCLASS: if (controllerAmIOwner(moby)) { ammocrateBroadcastNewState(targetMoby, state); } break;
#endif
#if MOVER
    case MOVER_OCLASS: if (controllerAmIOwner(moby)) { moverBroadcastNewState(targetMoby, state); } break;
#endif
#if TIMER
    case TIMER_OCLASS:
    {
      struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
      timerSetState(targetMoby, state, pvars->State.RemoteIterationTime);
      break;
    }
#endif
    case CONTROLLER_OCLASS: if (controllerAmIOwner(moby)) { controllerBroadcastNewState(targetMoby, state); } break;
#if GATE
    case GATE_OCLASS: if (controllerAmIOwner(moby)) { gateBroadcastNewState(targetMoby, state); } break;
#endif
#if DREAD_GATE
    case DREAD_GATE_OCLASS: if (controllerAmIOwner(moby)) { dreadGateBroadcastNewState(targetMoby, state); } break;
#endif
    case MOBY_ID_BOLT_CRANK_MP: if (targetMoby->PVar && targetMoby->State == 5) { POKE_U32(targetMoby->PVar, 0); } mobySetState(targetMoby, state, -1); break;
    default: mobySetState(targetMoby, state, -1); break;
  }

  return 1;
}

//--------------------------------------------------------------------------
int controllerControlMobyAnimation(Moby* moby, struct ControllerTarget* target)
{
  int animId = target->Moby.AnimId;
  Moby* targetMoby = target->Moby.Moby;
  if (!targetMoby || mobyIsDestroyed(targetMoby) || !targetMoby->PClass) return 0;

  // bad anim id
  int seqCount = *(char*)(targetMoby->PClass + 0x0C);
  if (animId >= seqCount) return 0;
  if (targetMoby->AnimSeqId == animId) return 0;

  DLOG(moby, "set anim %08X => %d\n", (u32)targetMoby, animId);
  mobyAnimTransition(targetMoby, animId, 0, 0);
  return 1;
}

//--------------------------------------------------------------------------
int controllerControlMobyEnabled(Moby* moby, struct ControllerTarget* target)
{
  Moby* targetMoby = target->Moby.Moby;
  if (!targetMoby || mobyIsDestroyed(targetMoby)) return 0;
  
  if (target->Moby.Enabled) {
    if (targetMoby->CollActive == 0 && (targetMoby->ModeBits & MOBY_MODE_BIT_DISABLED) == 0) return 0;
    targetMoby->CollActive = 0;
    targetMoby->ModeBits &= ~MOBY_MODE_BIT_DISABLED;
  } else {
    if (targetMoby->CollActive && (targetMoby->ModeBits & MOBY_MODE_BIT_DISABLED)) return 0;
    targetMoby->CollActive = -1;
    targetMoby->ModeBits |= MOBY_MODE_BIT_DISABLED;
  }

  return 1;
}

//--------------------------------------------------------------------------
int controllerControlMobySetCheckpoint(Moby* moby, struct ControllerTarget* target)
{
  Moby* targetMoby = target->Moby.Moby;
  if (!targetMoby || mobyIsDestroyed(targetMoby) || targetMoby->OClass != CHECKPOINT_OCLASS) return 0;
  
#if CHECKPOINT
  return checkpointSetActive(targetMoby);
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlCuboidMove(Moby* moby, struct ControllerTarget* target)
{
  int srcIdx = target->Cuboid.SrcIdx;
  int dstIdx = target->Cuboid.DestIdx;
  if (srcIdx < 0 || dstIdx < 0) return 0;
  
  SpawnPoint* src = spawnPointGet(srcIdx);
  SpawnPoint* dst = spawnPointGet(dstIdx);
  if (memcmp(src, dst, sizeof(SpawnPoint)) == 0) return 0;

  memcpy(dst, src, sizeof(SpawnPoint));
  return 1;
}

//--------------------------------------------------------------------------
int controllerControlNPCTarget(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  Moby* npcMoby = target->Moby.Moby;
  Moby* npcTargetMoby = target->Moby.NPCTargetMoby;
  if (!npcMoby || mobyIsDestroyed(npcMoby) || !npcMoby->PVar) return 0;

  struct NpcPVar* npcPvars = npcGetPVars(npcMoby);
  if (npcPvars && npcPvars->Parameters.TargetMoby != npcTargetMoby) {
    npcPvars->Parameters.TargetMoby = npcTargetMoby;
    DLOG(moby, "set npc target %08X => %08X\n", (u32)npcMoby, (u32)npcTargetMoby);
    return 1;
  }
  return 0;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlNPCTargetTriggered(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  Moby* npcMoby = target->Moby.Moby;
  Moby* npcTargetMoby = pvars->State.TriggeredByMoby;
  if (!npcMoby || mobyIsDestroyed(npcMoby) || !npcMoby->PVar) return 0;

  struct NpcPVar* npcPvars = npcGetPVars(npcMoby);
  if (npcPvars && npcPvars->Parameters.TargetMoby != npcTargetMoby) {
    npcPvars->Parameters.TargetMoby = npcTargetMoby;
    DLOG(moby, "set npc target %08X => %08X\n", (u32)npcMoby, (u32)npcTargetMoby);
    return 1;
  }
  return 0;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlGivePlayerAmmo(Moby* moby, struct ControllerTarget* target)
{
  if (!target->GivePlayer.PlayerMask) return 0;

  int i;
  int count = 0;
  int acceptsHost = (target->RespawnPlayer.PlayerMask & CONTROLLER_PLAYER_MASK_HOST) && controllerAmIOwner(moby);
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!player || !player->PlayerMoby || !player->GadgetBox) continue;

    int bit = 1 << i;
    if ((target->RespawnPlayer.PlayerMask & bit) != 0 || (acceptsHost && player->IsLocal)) {
      if (target->GivePlayer.LivingOnly && playerIsDead(player)) continue;
      
      int j;
      for (j = 1; j < WEAPON_SLOT_COUNT; ++j) {
        int gadgetId = weaponSlotToId(j);
        int maxAmmo = playerGetWeaponMaxAmmo(player->GadgetBox, gadgetId);
        int amount = target->GivePlayer.IsPercent ? ((target->GivePlayer.Amount / 100.0) * maxAmmo) : target->GivePlayer.Amount;
        int newAmmo = player->GadgetBox->Gadgets[gadgetId].Ammo;

        if (amount == 0) newAmmo = maxAmmo;
        else newAmmo += amount;
        if (newAmmo < 0) newAmmo = 0;
        else if (newAmmo > maxAmmo) newAmmo = maxAmmo;
        
        player->GadgetBox->Gadgets[gadgetId].Ammo = newAmmo;
      }
      count++;
    }
  }

  return count;
}

//--------------------------------------------------------------------------
int controllerControlGivePlayerHealth(Moby* moby, struct ControllerTarget* target)
{
  if (!target->GivePlayer.PlayerMask) return 0;

  int i;
  int count = 0;
  int acceptsHost = (target->RespawnPlayer.PlayerMask & CONTROLLER_PLAYER_MASK_HOST) && controllerAmIOwner(moby);
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!player || !player->PlayerMoby) continue;

    int bit = 1 << i;
    if ((target->RespawnPlayer.PlayerMask & bit) != 0 || (acceptsHost && player->IsLocal)) {
      if (target->GivePlayer.LivingOnly && playerIsDead(player)) continue;
      
      float amount = target->GivePlayer.IsPercent ? ((target->GivePlayer.Amount / 100.0) * player->MaxHealth) : target->GivePlayer.Amount;
      if (amount >= 0 && playerIsDead(player)) playerRespawn(player); // respawn if dead and giving health
      if (amount == 0) playerSetHealth(player, player->MaxHealth);    // set to max if amount is 0
      else playerSetHealth(player, clamp(player->Health + amount, 0, player->MaxHealth));
      
      count++;
    }
  }
  
  return count;
}

//--------------------------------------------------------------------------
int controllerControlRespawnPlayer(Moby* moby, struct ControllerTarget* target)
{
  if (!target->RespawnPlayer.PlayerMask) return 0;

  int i;
  int count = 0;
  int acceptsHost = (target->RespawnPlayer.PlayerMask & CONTROLLER_PLAYER_MASK_HOST) && controllerAmIOwner(moby);
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!player || !player->PlayerMoby) continue;

    int bit = 1 << i;
    if ((target->RespawnPlayer.PlayerMask & bit) != 0 || (acceptsHost && player->IsLocal)) {
      if (target->RespawnPlayer.DeadOnly && !playerIsDead(player)) continue;
      
      playerRespawn(player);
      count++;
    }
  }
  
  return count;
}

//--------------------------------------------------------------------------
int controllerControlTeleportPlayer(Moby* moby, struct ControllerTarget* target)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  int mask = target->TeleportPlayer.PlayerMask;
  int cuboidIdx = target->TeleportPlayer.CuboidIdx;
  if (!mask || cuboidIdx < 0 || cuboidIdx >= spawnPointGetCount()) return 0;

  SpawnPoint* cuboid = spawnPointGet(cuboidIdx);
  if (!cuboid) return 0;

  Player* triggeredPlayer = mobyGetPlayer(pvars->State.TriggeredByMoby);
  int i, count = 0;
  int acceptsHost = (mask & CONTROLLER_PLAYER_MASK_HOST) && controllerAmIOwner(moby);
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!playerIsValid(player) || playerIsDead(player)) continue;
    if (target->TeleportPlayer.TriggeredOnly && player != triggeredPlayer) continue;

    int bit = 1 << i;
    if ((mask & bit) || (acceptsHost && player->IsLocal)) {
      ++count;
      
      // local teleports send the normal warp update to other clients
      if (player->IsLocal) {
        VECTOR position = {randRange(-1, 1), randRange(-1, 1), randRange(-1, 1), 0};
        vector_apply(position, position, cuboid->M0);

        if (target->TeleportPlayer.SnapToGround) {
          VECTOR from, to;
          vector_copy(from, position);
          vector_copy(to, position);

          // cover the cuboid's full vertical bounds, including tilted cuboids
          float height = fabsf(cuboid->M0[2]) + fabsf(cuboid->M0[6]) + fabsf(cuboid->M0[10]);
          from[2] = cuboid->M0[14] + height + 0.1f;
          to[2] = cuboid->M0[14] - height - 0.1f;
          if (CollLine_Fix(from, to, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, player->PlayerMoby, NULL)) {
            float* hit = CollLine_Fix_GetHitPosition();
            if (spawnPointIsPointInside(cuboid, hit, NULL))
              position[2] = hit[2] + 0.1f;
          }
        }

        playerSetPosRot(player, position, &cuboid->M1[12]);
      }
    }
  }

  return count;
}

//--------------------------------------------------------------------------
int controllerControlSetPlayerRespawningAllowed(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  if (!MapConfig.State || missionIsBossRaid()) return 0;
#endif
  int mask = target->PlayerRespawning.PlayerMask;
  if (!mask) return 0;

  GameOptions* options = gameGetOptions();
  if (!options) return 0;

  int i, count = 0;
  int acceptsHost = (mask & CONTROLLER_PLAYER_MASK_HOST) && controllerAmIOwner(moby);
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!player || !player->PlayerMoby) continue;

    int bit = 1 << i;
    if ((mask & bit) || (acceptsHost && player->IsLocal)) {
      if (player->IsLocal) {
        // retain the normal respawn delay when survivor is disabled again
        static int respawnTime = 0;
        if ((signed char)options->GameFlags.MultiplayerGameFlags.RespawnTime >= 0)
          respawnTime = options->GameFlags.MultiplayerGameFlags.RespawnTime;
        options->GameFlags.MultiplayerGameFlags.Survivor = !target->PlayerRespawning.Allowed;
        options->GameFlags.MultiplayerGameFlags.RespawnTime = target->PlayerRespawning.Allowed ? respawnTime : -1;
      }
      ++count;
    }
  }

  return count;
}

//--------------------------------------------------------------------------
int controllerControlCompleteMission(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  if (!MapConfig.State) return 0;
  if (!missionIsActive()) return 0;
  
  MapConfig.State->MissionStatus = RAIDS_MISSION_COMPLETED;
  MapConfig.State->MissionCompleteTime = controllerAmIOwner(moby) ? gameGetTime() : pvars->State.RemoteIterationTime;
  if (MapConfig.Functions.ModeOnMissionCompleteFunc) MapConfig.Functions.ModeOnMissionCompleteFunc(target->Cuboid.DestIdx);
  DLOG(moby, "mission end\n");
  return 1;
#elif OBSTACLE
  if (!MapConfig.SetLocalPlayerReachedEnd) return 0;

  MapConfig.SetLocalPlayerReachedEnd();
  DLOG(moby, "mission end\n");
  return 1;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlFailMission(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  if (!MapConfig.State) return 0;
  if (!missionIsActive()) return 0;
  
  if (MapConfig.Functions.ModeOnMissionFailFunc) MapConfig.Functions.ModeOnMissionFailFunc();
  DLOG(moby, "mission fail\n");
  return 1;
  #else
    return 0;
  #endif
}

//--------------------------------------------------------------------------
int controllerControlSetAmmoDropProbability(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  if (!MapConfig.State) return 0;
  if (MapConfig.State->AmmoDropChance == target->Value.FloatValue) return 0;

  MapConfig.State->AmmoDropChance = target->Value.FloatValue;
  return 1;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlSetRefillAmmoCostMultiplier(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  if (!MapConfig.State) return 0;
  if (MapConfig.State->AmmoRefillCostMultiplier == target->Value.FloatValue) return 0;

  MapConfig.State->AmmoRefillCostMultiplier = target->Value.FloatValue;
  return 1;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlSetMusicTrack(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  if (!MapConfig.State) return 0;
  if (!missionIsActive()) return 0;
  
  MapConfig.State->DesiredMusicTrack = target->Music.TrackId;
  MapConfig.State->DesiredMusicTrackForce = target->Music.Force;
  MapConfig.State->DesiredMusicTrackSkipTransition = target->Music.SkipTransition;
  MapConfig.State->DesiredMusicTrackLoop = target->Music.Loop;
  return 1;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlPlayDialog(Moby* moby, struct ControllerTarget* target)
{
  if (target->Dialog.Id <= 0) return 0;

  if (target->Dialog.BypassHelpSettings) {
    playDialog(target->Dialog.Id, 1);
  } else {
#if RAIDS
    announcersBeforeDialog();
#endif
    dialogPlaySound(target->Dialog.Id, 1);
  }
  
  DLOG(moby, "play dialog %x\n", target->Dialog.Id);
  return 1;
}

//--------------------------------------------------------------------------
int controllerControlVoiceboxStopAfterCurrentAudio(Moby* moby, struct ControllerTarget* target)
{
#if VOICEBOX
  return voiceboxStopAfterCurrentAudio(target->Moby.Moby);
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlUpdateChallenge(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  if (!MapConfig.State) return 0;
  
  int challengeIndex = target->Challenge.ChallengeIdx;
  int bit = 1 << challengeIndex;
  int setTo = 1;
  int isCompleted = (MapConfig.State->CurrentMapStats.ChallengesMask & bit) != 0;
  if (isCompleted == setTo) return 1;

  if (setTo) {
    bankAddXP(LEVELUP_CHALLENGE_INCREMENT_AMOUNT); // earn XP for completion
  }

  // set and send
  if (setTo) {
    MapConfig.State->CurrentMapStats.ChallengesMask |= bit;
  } else {
    MapConfig.State->CurrentMapStats.ChallengesMask &= ~bit;
  }
  bankSendMapStats(&MapConfig.State->CurrentMapStats);

  // tell user
  if (setTo && PATCH_INTEROP && PATCH_INTEROP->ReadCustomMapExtraData) {
    char exDataBuf[RAIDS_MAX_EXDATA_SIZE];
    struct RaidsCustomMapExtraData* exData = (struct RaidsCustomMapExtraData*)exDataBuf;
    PATCH_INTEROP->ReadCustomMapExtraData(MapConfig.State->CurrentMapDef->Filename, exDataBuf, sizeof(exDataBuf), CUSTOM_MODE_RAIDS);
      
    int cNameOff = (int)exData->Challenges[(challengeIndex*2)+0];
    if (cNameOff) {
      char* cName = &exDataBuf[cNameOff];
      char strBuf[64];
      snprintf(strBuf, sizeof(strBuf), "Challenge \x0E%s\x08 Complete", cName);
      pushSnack(0, strBuf, 120);
    }
  }

  return 1;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlSetZoneDifficulty(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  if (!MapConfig.State) return 0;

  int zoneIdx = target->Zone.ZoneIdx;
  int difficulty = target->Zone.Difficulty;
  if (zoneIdx < 0 || zoneIdx >= mapDifficultyZonesCount) return 0;
  if (difficulty < 0 || difficulty >= RAIDS_DIFFICULTY_COUNT) return 0;
  if (mapDifficultyZones[zoneIdx].Difficulty == difficulty) return 0;

  mapDifficultyZones[zoneIdx].Difficulty = difficulty;
  DLOG(moby, "set zone %d difficulty to %d\n", zoneIdx, difficulty);
  return 1;
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlRewardBank(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  return rewardBankUpdate(target->RewardBank.Moby, target->RewardBank.Action,
    target->RewardBank.Field, target->RewardBank.Amount);
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlUpdateStat(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  s32 value = target->Stat.Value;
  if (target->Stat.ValueSource > 0) {
    int idx = target->Stat.ValueSource - 1;
    if (idx >= CONTROLLER_MAX_CONDITIONS) return 0;
    float source = ((struct ControllerPVar*)moby->PVar)->State.CounterValue[idx];
    if (source != source || source < -2147483648.0f || source >= 2147483648.0f) return 0;
    value = (s32)source;
  }
  return statsUpdate(target->Stat.StatIdx, target->Stat.Op, value);
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlStartTask(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  return bankStartTask(target->Contract.RuleIdx);
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlUpdateContractCount(Moby* moby, struct ControllerTarget* target)
{
#if RAIDS
  // use the literal value or read the counter on the host
  float value = target->Contract.Value;
  if (target->Contract.ValueSource == 1) {
    Moby* counterMoby = target->Contract.CounterMoby;
    if (!counterMoby || !counterMoby->PVar || mobyIsDestroyed(counterMoby) || counterMoby->OClass != COUNTER_MOBY_OCLASS)
      return 0;

    value = *(float*)counterMoby->PVar;
  } else if (target->Contract.ValueSource != 0) {
    return 0;
  }

  return bankUpdateContractCount(target->Contract.RuleIdx, target->Contract.Op, value);
#else
  return 0;
#endif
}

//--------------------------------------------------------------------------
int controllerControlUpdateCounter(Moby* moby, struct ControllerTarget* target)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  Moby* counterMoby = target->Counter.Moby;
  if (!counterMoby || !counterMoby->PVar || mobyIsDestroyed(counterMoby) || counterMoby->OClass != COUNTER_MOBY_OCLASS)
    return 0;
  
  float uValue = target->Counter.UpdateValue;
  if (target->Counter.CounterValueIdx > 0) uValue = pvars->State.CounterValue[target->Counter.CounterValueIdx-1];
  float* pValue = (float*)counterMoby->PVar;
  switch (target->Counter.UpdateType)
  {
    case CONTROLLER_COUNTER_SET: *pValue = uValue; break;
    case CONTROLLER_COUNTER_ADD: *pValue += uValue; break;
    case CONTROLLER_COUNTER_SUB: *pValue -= uValue; break;
    case CONTROLLER_COUNTER_MUL: *pValue *= uValue; break;
    case CONTROLLER_COUNTER_DIV: *pValue /= uValue; break;
    case CONTROLLER_COUNTER_MAX: *pValue = maxf(*pValue, uValue); break;
    case CONTROLLER_COUNTER_MIN: *pValue = minf(*pValue, uValue); break;
    default: return 0;
  }

  DLOG(moby, "set counter to %f (uvalue: %f)\n", *pValue, uValue);

  return 1;
}

//--------------------------------------------------------------------------
int controllerIterate(Moby* moby)
{
  int i;
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  int changed = 0;

  // use one timestamp for local targets and the iteration event
  if (controllerAmIOwner(moby))
    pvars->State.RemoteIterationTime = gameGetTime();

  for (i = 0; i < CONTROLLER_MAX_TARGETS; ++i) {
#if RAIDS
    if (MapConfig.State && (pvars->Targets[i].DifficultyMask & (1 << MapConfig.State->DifficultyStars)) == 0) continue;
#endif

    switch (pvars->Targets[i].TargetUpdateType) {
      case CONTROLLER_TARGET_UPDATE_TYPE_CUSTOM_FUNCTION: changed += controllerCustomTarget(moby, i); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_STATE: changed += controllerControlMobyState(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_STATE_FROM_COUNTER: changed += controllerControlMobyState(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_STATE_ADDITIVE: changed += controllerControlMobyState(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_ANIMATION: changed += controllerControlMobyAnimation(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_ENABLED: changed += controllerControlMobyEnabled(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_MOVE_CUBOID: changed += controllerControlCuboidMove(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_NPC_CONTROLLER_TARGET: changed += controllerControlNPCTarget(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_NPC_CONTROLLER_TARGET_TO_TRIGGERED: changed += controllerControlNPCTargetTriggered(moby, &pvars->Targets[i]); break;
#if RAIDS
      case CONTROLLER_TARGET_UPDATE_TYPE_NPC_DIALOG_SEQUENCE: changed += npcSetActiveDialogSequence(pvars->Targets[i].Moby.Moby, pvars->Targets[i].Moby.TargetSequenceMoby); break;
#endif
      case CONTROLLER_TARGET_UPDATE_TYPE_GIVE_PLAYER_AMMO: changed += controllerControlGivePlayerAmmo(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_GIVE_PLAYER_HEALTH: changed += controllerControlGivePlayerHealth(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_RESPAWN: changed += controllerControlRespawnPlayer(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_TELEPORT_PLAYER: changed += controllerControlTeleportPlayer(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_SET_PLAYER_RESPAWNING_ALLOWED: changed += controllerControlSetPlayerRespawningAllowed(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_COMPLETE_MISSION: changed += controllerControlCompleteMission(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_FAIL_MISSION: changed += controllerControlFailMission(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_SET_CHECKPOINT: changed += controllerControlMobySetCheckpoint(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_SET_AMMO_DROP_PROBABILITY: changed += controllerControlSetAmmoDropProbability(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_SET_REFILL_AMMO_COST_MULTIPLIER: changed += controllerControlSetRefillAmmoCostMultiplier(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_SET_MUSIC_TRACK: changed += controllerControlSetMusicTrack(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_CHALLENGE: changed += controllerControlUpdateChallenge(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_START_TASK: changed += controllerControlStartTask(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_CONTRACT_COUNT: changed += controllerControlUpdateContractCount(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_STAT: changed += controllerControlUpdateStat(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_REWARD_BANK: changed += controllerControlRewardBank(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_COUNTER: changed += controllerControlUpdateCounter(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_SET_ZONE_DIFFICULTY: changed += controllerControlSetZoneDifficulty(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_PLAY_DIALOG: changed += controllerControlPlayDialog(moby, &pvars->Targets[i]); break;
      case CONTROLLER_TARGET_UPDATE_TYPE_VOICEBOX_STOP_AFTER_CURRENT_AUDIO: changed += controllerControlVoiceboxStopAfterCurrentAudio(moby, &pvars->Targets[i]); break;
    }
  }
  
  pvars->State.Iterations++;
  return changed;
}

//--------------------------------------------------------------------------
void controllerOnStateChanged(Moby* moby)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;

  switch (moby->State)
  {
    case CONTROLLER_STATE_DEACTIVATED:
    case CONTROLLER_STATE_COMPLETED:
    {
      // reset runtime stats when deactivating
      memset(&pvars->State, 0, sizeof(pvars->State));
      break;
    }
    case CONTROLLER_STATE_IDLE:
    {
      break;
    }
    case CONTROLLER_STATE_ACTIVATED:
    {
      break;
    }
  }
}

//--------------------------------------------------------------------------
void controllerBroadcastNewState(Moby* moby, enum ControllerState state)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  if (pvars->NoSync) {
    pvars->Init = 1;
    mobySetState(moby, state, -1);
    return;
  }

	// create event
	GuberEvent * guberEvent = guberCreateEvent(moby, CONTROLLER_EVENT_SET_STATE);
  if (guberEvent) {
    guberEventWrite(guberEvent, &state, 4);
    
    // A queued state takes precedence over the default, even before it is received.
    pvars->Init = 1;
  }
}

//--------------------------------------------------------------------------
void controllerBroadcastIterate(Moby* moby)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  u32 triggeredByUid = guberGetUID(pvars->State.TriggeredByMoby);
  int time = pvars->State.RemoteIterationTime;

  if (pvars->NoSync) {
    return;
  }

	// create event
	GuberEvent * guberEvent = guberCreateEvent(moby, CONTROLLER_EVENT_ITERATE);
  if (guberEvent) {
    guberEventWrite(guberEvent, &pvars->State.Iterations, 4);
    guberEventWrite(guberEvent, &triggeredByUid, 4);
    guberEventWrite(guberEvent, &time, 4);

    int i;
    int mask = 0;
    for (i = 0; i < CONTROLLER_MAX_TARGETS; ++i) {
      if (pvars->Targets[i].TargetUpdateType == CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_COUNTER
          || pvars->Targets[i].TargetUpdateType == CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_STAT) {
        int idx = (pvars->Targets[i].TargetUpdateType == CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_STAT
          ? pvars->Targets[i].Stat.ValueSource : pvars->Targets[i].Counter.CounterValueIdx) - 1;
        if (idx < 0 || idx >= CONTROLLER_MAX_CONDITIONS) continue;
        int bit = 1 << idx;
        if (mask & bit) continue;

        guberEventWrite(guberEvent, &pvars->State.CounterValue[idx], 4);
        mask |= bit;
      }
    }

    DLOG(moby, "broadcast iterate triggeredby:%08X %08X\n", (u32)triggeredByUid, (u32)pvars->State.TriggeredByMoby);
  }
}

//--------------------------------------------------------------------------
void controllerUpdate(Moby* moby)
{
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;

  // initialize by sending first state
  if (!pvars->Init) {
    if (controllerAmIOwner(moby) && controllerInitialized) {
      controllerBroadcastNewState(moby, pvars->DefaultState);
    }
    
    return;
  }

  // detect when state was changed
  if ((moby->Triggers & 1) == 0) {
    controllerOnStateChanged(moby);
    moby->Triggers |= 1;
  }

  if (!controllerAmIOwner(moby)) return;
#if RAIDS
  // unsure if this is still necessary
  // if (!missionIsActive() && !isOnHubWorld()) return;
  // if (missionIsFailed()) return;
#endif
  if (moby->State == CONTROLLER_STATE_DEACTIVATED) return;
  if (moby->State == CONTROLLER_STATE_COMPLETED) return;

  // check if we've reached the iteration count
  if (pvars->Repeat > 0 && pvars->State.Iterations >= pvars->Repeat) {
    DLOG(moby, "controller %08X complete\n", (u32)moby);
    controllerBroadcastNewState(moby, CONTROLLER_STATE_COMPLETED);
    return;
  }

  // update triggers
  controllerUpdateTriggers(moby);

  // check if we should exit idle
  if (moby->State == CONTROLLER_STATE_IDLE && controllerAnyTriggerActivated(moby)) {
    DLOG(moby, "controller %08X exit idle\n", (u32)moby);
    controllerBroadcastNewState(moby, CONTROLLER_STATE_ACTIVATED);
  } else if (moby->State == CONTROLLER_STATE_ACTIVATED && !controllerAnyTriggerActivated(moby)) {
    DLOG(moby, "controller %08X idle\n", (u32)moby);
    controllerBroadcastNewState(moby, CONTROLLER_STATE_IDLE);
    return;
  } else if (moby->State != CONTROLLER_STATE_ACTIVATED) {
    if (pvars->CountNoTrigger) pvars->State.Iterations++;
    return;
  }

  // each iteration is broadcasted to everyone
  // but only if the iteration changed any target(s)
  // otherwise we assume the same would be true on other clients and skip broadcasting
  // this guarantees sync (for the most part)
  // at the cost of network bandwidth if configured to run every tick
  if (controllerIterate(moby)) {
    controllerBroadcastIterate(moby);
  }

  memset(pvars->State.DelayStartTime, 0, sizeof(pvars->State.DelayStartTime));
}

//--------------------------------------------------------------------------
void controllerOnGuberCreated(Moby* moby)
{
  int i;
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;

  moby->PUpdate = &controllerUpdate;
  moby->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;

  memset(&pvars->State, 0, sizeof(pvars->State));
  pvars->Init = 0;
  
  // update pvars target references
  for (i = 0; i < CONTROLLER_MAX_TARGETS; ++i) {
    DLOG(moby, "controller TargetUpdateType %d\n", pvars->Targets[i].TargetUpdateType);
    switch (pvars->Targets[i].TargetUpdateType)
    {
      case CONTROLLER_TARGET_UPDATE_TYPE_CUSTOM_FUNCTION:
      {
        pvars->Targets[i].Custom.Moby = mobyGetFromIdxOrNull((int)pvars->Targets[i].Custom.Moby);
        break;
      }
      case CONTROLLER_TARGET_UPDATE_TYPE_NPC_DIALOG_SEQUENCE:
      {
        pvars->Targets[i].Moby.Moby = mobyGetFromIdxOrNull((int)pvars->Targets[i].Moby.Moby);
        pvars->Targets[i].Moby.TargetSequenceMoby = mobyGetFromIdxOrNull((int)pvars->Targets[i].Moby.TargetSequenceMoby);
        break;
      }
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_STATE_FROM_COUNTER:
      {
        pvars->Targets[i].Moby.Moby = mobyGetFromIdxOrNull((int)pvars->Targets[i].Moby.Moby);
        pvars->Targets[i].Moby.CounterMoby = mobyGetFromIdxOrNull((int)pvars->Targets[i].Moby.CounterMoby);
        break;
      }
      case CONTROLLER_TARGET_UPDATE_TYPE_NPC_CONTROLLER_TARGET:
      case CONTROLLER_TARGET_UPDATE_TYPE_NPC_CONTROLLER_TARGET_TO_TRIGGERED:
      {
        pvars->Targets[i].Moby.NPCTargetMoby = mobyGetFromIdxOrNull((int)pvars->Targets[i].Moby.NPCTargetMoby);
        DLOG(moby, "controller %08X found npc target %d %08X\n", (u32)moby, i, (u32)pvars->Targets[i].Moby.NPCTargetMoby);
        // fall through to resolve the npc controller
      }
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_STATE:
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_ANIMATION:
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_ENABLED:
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_STATE_ADDITIVE:
      case CONTROLLER_TARGET_UPDATE_TYPE_MOBY_SET_CHECKPOINT:
      case CONTROLLER_TARGET_UPDATE_TYPE_VOICEBOX_STOP_AFTER_CURRENT_AUDIO:
      {
        pvars->Targets[i].Moby.Moby = mobyGetFromIdxOrNull((int)pvars->Targets[i].Moby.Moby);
        DLOG(moby, "controller %08X found moby target %d %08X\n", (u32)moby, i, (u32)pvars->Targets[i].Moby.Moby);
        break;
      }
      case CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_CONTRACT_COUNT:
      {
        if (pvars->Targets[i].Contract.ValueSource == 1)
          pvars->Targets[i].Contract.CounterMoby = mobyGetFromIdxOrNull((int)pvars->Targets[i].Contract.CounterMoby);
        break;
      }
      case CONTROLLER_TARGET_UPDATE_TYPE_REWARD_BANK:
      {
        pvars->Targets[i].RewardBank.Moby = mobyGetFromIdxOrNull((int)pvars->Targets[i].RewardBank.Moby);
        break;
      }
      case CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_COUNTER:
      {
        pvars->Targets[i].Counter.Moby = mobyGetFromIdxOrNull((int)pvars->Targets[i].Counter.Moby);
        DLOG(moby, "controller %08X found moby target %d %08X\n", (u32)moby, i, (u32)pvars->Targets[i].Counter.Moby);
        break;
      }
      default: break;
    }
  }

  for (i = 0; i < CONTROLLER_MAX_CONDITIONS; ++i) {
    if (pvars->Conditions[i].ConditionType == CONTROLLER_CONDITION_TYPE_NPC_TARGET_MOBY) {
      pvars->Conditions[i].NPCTargetMoby.TargetMoby = mobyGetFromIdxOrNull((int)pvars->Conditions[i].NPCTargetMoby.TargetMoby);
    }
    pvars->Conditions[i].Moby = mobyGetFromIdxOrNull((int)pvars->Conditions[i].Moby);
    pvars->Conditions[i].MobyUID = -1;
    if (pvars->Conditions[i].Moby) {
      pvars->Conditions[i].MobyUID = pvars->Conditions[i].Moby->UID;
    }
    DLOG(moby, "controller %08X found condition moby %d %08X\n", (u32)moby, i, (u32)pvars->Conditions[i].Moby);
  }
}

//--------------------------------------------------------------------------
int controllerHandleEvent_SetState(Moby* moby, GuberEvent* event)
{
  int state;
  if (!moby || !moby->PVar)
    return 0;

  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  
	// read event
	guberEventRead(event, &state, 4);
  pvars->Init = 1;
  mobySetState(moby, state, -1);
  return 0;
}

//--------------------------------------------------------------------------
int controllerHandleEvent_Iterate(Moby* moby, GuberEvent* event)
{
  if (!moby || !moby->PVar)
    return 0;

  u32 triggeredByUid;
  int time;
  struct ControllerPVar* pvars = (struct ControllerPVar*)moby->PVar;
  
	guberEventRead(event, &pvars->State.Iterations, 4);
	guberEventRead(event, &triggeredByUid, 4);
	guberEventRead(event, &time, 4);

  int i;
  int mask = 0;
  for (i = 0; i < CONTROLLER_MAX_TARGETS; ++i) {
    if (pvars->Targets[i].TargetUpdateType == CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_COUNTER
        || pvars->Targets[i].TargetUpdateType == CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_STAT) {
      int idx = (pvars->Targets[i].TargetUpdateType == CONTROLLER_TARGET_UPDATE_TYPE_UPDATE_STAT
        ? pvars->Targets[i].Stat.ValueSource : pvars->Targets[i].Counter.CounterValueIdx) - 1;
      if (idx < 0 || idx >= CONTROLLER_MAX_CONDITIONS) continue;
      int bit = 1 << idx;
      if (mask & bit) continue;

      guberEventRead(event, &pvars->State.CounterValue[idx], 4);
      mask |= bit;
    }
  }
  
  Guber* triggeredByGuber = guberGetObjectByUID(triggeredByUid);
  if (triggeredByGuber && triggeredByGuber->VTable && triggeredByGuber->VTable->GetMoby) {
    pvars->State.TriggeredByMoby = triggeredByGuber->VTable->GetMoby(triggeredByGuber);
  } else {
    pvars->State.TriggeredByMoby = NULL;
  }
  
	// iterate
  if (!controllerAmIOwner(moby)) {
    pvars->State.RemoteIterationTime = time;
    controllerIterate(moby);
  }

  DLOG(moby, "controller iterate %d triggeredby:%08X %08X %08X\n", pvars->State.Iterations, triggeredByUid, (u32)triggeredByGuber, (u32)pvars->State.TriggeredByMoby);
  return 0;
}

//--------------------------------------------------------------------------
struct Guber* controllerGetGuber(Moby* moby)
{
	if (moby->OClass == CONTROLLER_OCLASS && moby->PVar)
		return moby->Guber;
	
	return 0;
}

//--------------------------------------------------------------------------
int controllerHandleEvent(Moby* moby, GuberEvent* event)
{
	if (!moby || !event)
		return 0;

	if (isInGame() && !mobyIsDestroyed(moby) && moby->OClass == CONTROLLER_OCLASS && moby->PVar) {
		u32 upgradeEvent = event->NetEvent.EventID;

		switch (upgradeEvent)
		{
      case CONTROLLER_EVENT_SET_STATE: { return controllerHandleEvent_SetState(moby, event); }
      case CONTROLLER_EVENT_ITERATE: { return controllerHandleEvent_Iterate(moby, event); }
			default:
			{
				DLOG(moby, "unhandle controller event %d\n", upgradeEvent);
				break;
			}
		}
	}

	return 0;
}

//--------------------------------------------------------------------------
void controllerStart(void)
{
  controllerInitialized = 1;

  // cache values used for delta conditions
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {

    Player* player = playerGetFromIndex(i);
    controllerPlayerStateLast[i] = playerIsValid(player) ? player->PlayerState : -1;
    if (!playerIsValid(player)) continue;
    
#if RAIDS
    if (MapConfig.State) {
      memcpy(playerKillsLast[i], MapConfig.MapData->AllKills[i], sizeof(playerKillsLast[i]));
    }
#endif

    playerHealthLast[i] = player->Health;
  }
}

//--------------------------------------------------------------------------
void controllerInit(void)
{
  memset(controllerPlayerStateLast, 0xFF, sizeof(controllerPlayerStateLast));
#if RAIDS
  memset(playerKillsLast, 0, sizeof(playerKillsLast));
#endif

  Moby* temp = mobySpawn(CONTROLLER_OCLASS, 0);
  if (!temp)
    return;

  DPRINTF("controller target size %d\n", sizeof(struct ControllerTarget));
  DPRINTF("controller target moby offset %d\n", OFFSET_OF(struct ControllerTarget, Moby.Moby));

  // set vtable callbacks
  MobyFunctions* mobyFunctionsPtr = mobyGetFunctions(temp);
  if (mobyFunctionsPtr) {
    mapInstallMobyFunctions(mobyFunctionsPtr);
    DPRINTF("CONTROLLER oClass:%04X mClass:%02X func:%08X getGuber:%08X handleEvent:%08X\n", temp->OClass, temp->MClass, (u32)mobyFunctionsPtr, (u32)mobyFunctionsPtr->GetGuberObject, (u32)mobyFunctionsPtr->MobyEventHandler);
  }
  mobyDestroy(temp);
  
  // create gubers for controllers
  Moby* moby = mobyListGetStart();
	while ((moby = mobyFindNextByOClass(moby, CONTROLLER_OCLASS)))
	{
		if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct Guber* guber = guberGetOrCreateObjectByMoby(moby, -1, 1);
      DLOG(moby, "found controller %08X %08X\n", (u32)moby, (u32)guber);
      if (guber) {
        controllerOnGuberCreated(moby);
      }
    }

		++moby;
	}

  DPRINTF("controller pvar size %d\n", sizeof(struct ControllerPVar));
}
