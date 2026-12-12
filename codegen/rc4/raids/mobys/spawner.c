/***************************************************
 * FILENAME :		spawner.c
 * 
 * DESCRIPTION :
 * 		Handles logic for the spawners.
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
#include <libdl/guber.h>
#include <libdl/string.h>
#include <libdl/stdlib.h>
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
#include "utils.h"
#include "common.h"
#include "shared.h"
#include "mobys/spawner.h"
#include "mobs/mob.h"
#include "pathfind.h"
#include "game.h"

#if DEBUG
#define DLOG(moby, format, ...) if (((struct SpawnerPVar*)moby->PVar)->Log) { DPRINTF("uid:%d " format, (moby)->UID, ##__VA_ARGS__); }
#else
#define DLOG(moby, format, ...) 
#endif

int spawnerInitialized = 0;
int spawnerInitializedTicks = 0;
int spawnerNumLastActive = 0;
int spawnerNumActive = 0;
u32 spawnerSpawnPressureTicks = 0;
u32 spawnerSuspendDespawnTicks = 0;
Moby* spawnerSuspendPendingMoby = NULL;
float spawnerMinClosestDistToPlayerSqr = -1;
float spawnerMaxClosestDistToPlayerSqr = 0;
int spawnerSpawnRequestsCount = 0;
struct SpawnerSpawnRequest spawnerSpawnRequests[SPAWNER_MAX_SPAWN_REQUESTS];

u32 spawnerSaveStateListUidCounter = 0;
int spawnerSaveStateFreeHead = SPAWNER_SAVESTATE_NONE;
int spawnerSaveStateOldest = SPAWNER_SAVESTATE_NONE;
int spawnerSaveStateNewest = SPAWNER_SAVESTATE_NONE;
// loaded data initializes the pointer even before Init; raw maps do not clear bss
struct SpawnerSavedStateItem* spawnerSaveStateList __attribute__((section(".data"))) = NULL;

int spawnerIsPointNearPlayer(VECTOR position, float radius);
float spawnerGetDespawnRadius(Moby* moby);

//--------------------------------------------------------------------------
struct SpawnerSavedStateItem* spawnerSaveStateGet(int idx)
{
  if (!spawnerSaveStateList) return NULL;
  if (idx < 0 || idx >= SPAWNER_SAVESTATE_CAPACITY) return NULL;
  return &spawnerSaveStateList[idx];
}

//--------------------------------------------------------------------------
void spawnerSaveStateApplyMob(struct SpawnerSavedStateItem* item, Moby* spawner, Moby* mob)
{
  struct SpawnerPVar* spawnerPVars = (struct SpawnerPVar*)spawner->PVar;
  struct MobPVar* mobPVars = (struct MobPVar*)mob->PVar;

  // update with mob data
  item->Spawner = spawner;
  item->MobParamIdx = mobPVars->MobVars.Userdata; // stores mob spawner's MobParamIdx
  item->Health = mobPVars->MobVars.Health;
  item->Action = mobPVars->MobVars.Action;
  vector_copy(item->Position, mob->Position);
  item->Yaw = mob->Rotation[2];
}

//--------------------------------------------------------------------------
void spawnerSaveStateLink(int idx)
{
  struct SpawnerSavedStateItem* item = spawnerSaveStateGet(idx);
  if (!item) return;

  item->PrevIdx = spawnerSaveStateNewest;
  item->NextIdx = SPAWNER_SAVESTATE_NONE;

  struct SpawnerSavedStateItem* newest = spawnerSaveStateGet(spawnerSaveStateNewest);
  if (newest)
    newest->NextIdx = idx;
  else
    spawnerSaveStateOldest = idx;

  spawnerSaveStateNewest = idx;
}

//--------------------------------------------------------------------------
void spawnerSaveStateUnlink(int idx)
{
  struct SpawnerSavedStateItem* item = spawnerSaveStateGet(idx);
  if (!item) return;

  struct SpawnerSavedStateItem* next = spawnerSaveStateGet(item->NextIdx);
  struct SpawnerSavedStateItem* previous = spawnerSaveStateGet(item->PrevIdx);
  if (next) {
    next->PrevIdx = item->PrevIdx;
  } else {
    spawnerSaveStateNewest = item->PrevIdx;
  }

  if (previous) {
    previous->NextIdx = item->NextIdx;
  } else {
    spawnerSaveStateOldest = item->NextIdx;
  }

  // reset
  item->NextIdx = -1;
  item->PrevIdx = -1;
}

//--------------------------------------------------------------------------
void spawnerSaveStateAddMob(Moby* moby, Moby* mobMoby)
{
  if (!spawnerSaveStateList) return;
  if (!gameAmIHost()) return;
  if (moby->State == SPAWNER_STATE_COMPLETED || moby->State == SPAWNER_STATE_DEACTIVATED || moby->State == SPAWNER_STATE_RESETTING) return;

  int idx = spawnerSaveStateFreeHead;
  struct SpawnerSavedStateItem* item = spawnerSaveStateGet(idx);

  if (item) {
    spawnerSaveStateFreeHead = item->NextIdx;
  } else {
    idx = spawnerSaveStateOldest;
    item = spawnerSaveStateGet(idx);
    if (!item) return;

    spawnerSaveStateUnlink(idx);
  }

  item->Uid = ++spawnerSaveStateListUidCounter;
  spawnerSaveStateApplyMob(item, moby, mobMoby);
  spawnerSaveStateLink(idx);
}

//--------------------------------------------------------------------------
int spawnerSaveStateFind(Moby* moby, int mobParamIdx)
{
  if (!spawnerSaveStateList) return SPAWNER_SAVESTATE_NONE;
  // find despawn item registered to this spawner with mobParamIdx
  // make sure that it fits the required spawner player distance rules for respawn
  // give some extra distance so that mob doesn't immediately despawn if player is passing by radius
  float radius = spawnerGetDespawnRadius(moby) * 0.8f;
  int idx;

  for (idx = spawnerSaveStateOldest;
       idx != SPAWNER_SAVESTATE_NONE;
       idx = spawnerSaveStateList[idx].NextIdx) {
    struct SpawnerSavedStateItem* item = spawnerSaveStateGet(idx);
    if (!item) break;

    if (item->Spawner != moby) continue;
    if (item->MobParamIdx != mobParamIdx) continue;

    // leave distant entries saved and keep searching
    if (!spawnerIsPointNearPlayer(item->Position, radius)) continue;

    return idx;
  }

  return SPAWNER_SAVESTATE_NONE;
}

//--------------------------------------------------------------------------
void spawnerSaveStateConsume(int idx)
{
  struct SpawnerSavedStateItem* item = spawnerSaveStateGet(idx);
  if (!item) return;
  spawnerSaveStateUnlink(idx);

  item->Spawner = NULL;
  item->NextIdx = spawnerSaveStateFreeHead;
  spawnerSaveStateFreeHead = idx;
}

//--------------------------------------------------------------------------
// spawning callbacks can replace a saved state before its request finishes
void spawnerSaveStateConsumeIfMatches(int idx, u32 uid)
{
  struct SpawnerSavedStateItem* item = spawnerSaveStateGet(idx);
  if (item && item->Spawner && item->Uid == uid) spawnerSaveStateConsume(idx);
}

//--------------------------------------------------------------------------
void spawnerSaveStateClear(Moby* moby)
{
  if (!spawnerSaveStateList) return;
  int idx = spawnerSaveStateOldest;
  while (idx != SPAWNER_SAVESTATE_NONE) {
    struct SpawnerSavedStateItem* item = spawnerSaveStateGet(idx);
    if (!item) break;
    int nextIdx = item->NextIdx;
    if (item->Spawner == moby)
      spawnerSaveStateConsume(idx);
    idx = nextIdx;
  }
}

//--------------------------------------------------------------------------
int spawnerGetDifficultyStars(Moby* moby)
{
  if (!MapConfig.State) return 0;
  if (!missionIsOpenWorld()) return MapConfig.State->DifficultyStars;

  // use the first difficulty zone containing the spawner
  int i;
  for (i = 0; i < mapDifficultyZonesCount; ++i) {
    int cuboidIdx = mapDifficultyZones[i].CuboidIdx;
    if (cuboidIdx < 0) continue;

    SpawnPoint* cuboid = spawnPointGet(cuboidIdx);
    if (!cuboid) continue;

    if (spawnPointIsPointInside(cuboid, moby->Position, NULL)) {
      return mapDifficultyZones[i].Difficulty;
    }
  }

  return MapConfig.State->DifficultyStars;
}

//--------------------------------------------------------------------------
struct RaidsPartyScaling* spawnerGetPartyScaling(Moby* moby)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;

  if (pvars->PartyScalingMode == SPAWNER_PARTY_SCALING_DISABLED) return NULL;
  return pvars->PartyScalingMode == SPAWNER_PARTY_SCALING_CUSTOM ? &pvars->PartyScaling : &MapConfig.PartyScaling;
}

//--------------------------------------------------------------------------
float spawnerGetPartyWeight(struct RaidsPartyScaling* scaling)
{
  if (!scaling || !MapConfig.State || scaling->Ramp <= 0) return 0;

  int partySize = MapConfig.State->MissionPartySize;
  if (partySize < 1) partySize = 1;
  if (partySize > 5) partySize = 5;

  float t = (partySize - 1) / 4.0f;
  return scaling->Ramp == 1 ? t : powf(t, scaling->Ramp);
}

//--------------------------------------------------------------------------
int spawnerScaleCount(int count, float factor)
{
  float scaled = count * factor;
  if (scaled >= 2147483520.0f) return 0x7fffffff;
  if (scaled <= 0) return 0;

  return (int)(scaled + 0.5f);
}

//--------------------------------------------------------------------------
struct SpawnerSpawnConfig spawnerGetConfig(Moby* moby)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  int difficultyStars = spawnerGetDifficultyStars(moby);
  struct SpawnerSpawnConfig config = pvars->Config[difficultyStars];
  struct RaidsPartyScaling* scaling = spawnerGetPartyScaling(moby);
  float weight = spawnerGetPartyWeight(scaling);
  if (!scaling || weight == 0) return config;

  // scale the wave goal without changing the base difficulty config
  if (scaling->Count != 1) {
    int originalCount = config.NumMobsToSpawn;
    config.NumMobsToSpawn = spawnerScaleCount(originalCount, 1 + (scaling->Count - 1) * weight);

    if (config.NumMobsToSpawn > originalCount) {
      // respect finite per-type limits so the wave can still finish
      int i;
      int capacity = 0;
      int unlimited = 0;
      for (i = 0; i < SPAWNER_MAX_MOB_TYPES; ++i) {
        struct SpawnerMobParams* mobParams = &pvars->SpawnableMobParam[i];
        if (mobParams->MobParamIdx < 0 || mobParams->Probability <= 0
            || !(mobParams->StarsMask & (1 << difficultyStars))) continue;

        if (mobParams->MaxCanSpawnOrUnlimited <= 0) {
          unlimited = 1;
          break;
        }

        capacity = safeAddS32(capacity, mobParams->MaxCanSpawnOrUnlimited);
      }

      if (!unlimited && config.NumMobsToSpawn > capacity) config.NumMobsToSpawn = capacity;
    }
  }

  config.SpawnRateMultiplier *= 1 + (scaling->Rate - 1) * weight;

  // preserve unlimited limits and keep positive limits within the mob budget
  if (config.MaxSpawnedAtOnce > 0) {
    int limit = spawnerScaleCount(config.MaxSpawnedAtOnce, 1 + (scaling->AliveLimit - 1) * weight);
    if (limit < 1) limit = 1;
    if (limit > MAX_MOBS_ALIVE) limit = MAX_MOBS_ALIVE;
    config.MaxSpawnedAtOnce = limit;
  }

  return config;
}

//--------------------------------------------------------------------------
float spawnerGetDespawnRadius(Moby* moby)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  if (pvars->DespawnRadius <= 0) return SPAWNER_SPAWN_NEAR_DISTANCE;
  return pvars->DespawnRadius;
}

//--------------------------------------------------------------------------
void spawnerRequestSpawn(Moby* moby, struct MobCreateArgs* args)
{
  int idx = spawnerSpawnRequestsCount;
  float despawnRadius = spawnerGetDespawnRadius(moby);

  // replace this spawner's pending request even when the queue is full
  int j;
  for (j = 0; j < spawnerSpawnRequestsCount; ++j) {
    if (spawnerSpawnRequests[j].Spawner == moby) {
      idx = j;
      break;
    }
  }

  // should iterate requests and replace the spawner the furthest from any player
  if (idx >= SPAWNER_MAX_SPAWN_REQUESTS) {
    for (idx = 0; idx < SPAWNER_MAX_SPAWN_REQUESTS; ++idx) {
      if (!spawnerIsPointNearPlayer(spawnerSpawnRequests[idx].SpawnArgs.Position, despawnRadius*0.8))
        break;
    }
  }

  if (idx >= SPAWNER_MAX_SPAWN_REQUESTS) return;

  spawnerSpawnRequests[idx].Spawner = moby;
  spawnerSpawnRequests[idx].Time = gameGetTime();
  memcpy(&spawnerSpawnRequests[idx].SpawnArgs, args, sizeof(spawnerSpawnRequests[idx].SpawnArgs));
  if (idx == spawnerSpawnRequestsCount) spawnerSpawnRequestsCount++;
}

//--------------------------------------------------------------------------
int spawnerIsValidCuboidRoamIdx(void* userdata, int index)
{
  Moby* moby = (Moby*)userdata;
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  return pvars->RoamableCuboidIds[index] >= 0;
}

//--------------------------------------------------------------------------
int spawnerIsValidCuboidSpawnIdx(void* userdata, int index)
{
  Moby* moby = (Moby*)userdata;
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  return pvars->SpawnCuboidIds[index] >= 0;
}

//--------------------------------------------------------------------------
int spawnerIsValidMobSpawnIdx(void* userdata, int index)
{
  Moby* moby = (Moby*)userdata;
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  return pvars->SpawnableMobParam[index].MobParamIdx >= 0 && pvars->SpawnableMobParam[index].Probability > 0;
}

//--------------------------------------------------------------------------
int spawnerDestroyMob(Moby* moby, Moby* mobMoby, u32 userdata, int markAsKilled, int saveState)
{
  struct MobPVar* mobPVars = (struct MobPVar*)mobMoby->PVar;
  if (mobPVars->MobVars.Destroy || mobPVars->MobVars.Destroyed) return 0;

  GuberEvent* event = guberCreateEvent(mobMoby, MOB_EVENT_DESTROY);
  if (!event) return 0;

  char killedByPlayerId = markAsKilled ? -1 : saveState ? MOB_DESTROY_PLAYER_ID_DESPAWN : MOB_DESTROY_PLAYER_ID_REMOVED;
  char sourceId = -1;
  guberEventWrite(event, &killedByPlayerId, sizeof(killedByPlayerId));
  guberEventWrite(event, &sourceId, sizeof(sourceId));
  mobPVars->MobVars.Destroy = markAsKilled ? MOB_DESTROY_UNCREDITED : saveState ? MOB_DESTROY_DESPAWN : MOB_DESTROY_REMOVED;
  mobPVars->MobVars.DestroyPending = 1;
  return 1;
}

//--------------------------------------------------------------------------
void spawnerGetRandomPointInCuboid(SpawnPoint* cuboid, VECTOR outPos)
{
  // determine where to spawn mob
  outPos[0] = randRange(-1, 1);
  outPos[1] = randRange(-1, 1);
  outPos[2] = 1;
  vector_apply(outPos, outPos, cuboid->M0);
}

//--------------------------------------------------------------------------
int spawnerGetRandomSpawnPoint(Moby* moby, int mobParamsIdx, VECTOR outPos, float* outYaw)
{
  VECTOR pos = {0,0,3,0};
  VECTOR dt;
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;

  // compute random yaw
  float randYaw = randRange(pvars->Emission.YawRandomMin, pvars->Emission.YawRandomMax) * MATH_PI;
  float yawOff = pvars->Emission.InvertRotation ? MATH_PI : 0;

  // try and get random spawn cuboid
  // if none exist, return position/yaw of the spawner itself
  int selSpawnIdx = selectRandomIndex(SPAWNER_MAX_SPAWN_CUBOIDS, moby, spawnerIsValidCuboidSpawnIdx);
  if (selSpawnIdx < 0) {
    vector_copy(outPos, moby->Position);
    *outYaw = clampAngle((moby->Rotation[2] + randYaw) + yawOff);
    if (pvars->Emission.YawFaceCuboidIdx >= 0) {
      SpawnPoint* faceCuboid = spawnPointGet(pvars->Emission.YawFaceCuboidIdx);
      vector_subtract(dt, &faceCuboid->M0[12], outPos);
      *outYaw = clampAngle(atan2f(dt[1], dt[0]) + randYaw + yawOff);
    }
    return 1;
  }

  int cuboidIdx = pvars->SpawnCuboidIds[selSpawnIdx];
  if (cuboidIdx < 0) return 0;

  // get cuboid
  SpawnPoint* cuboid = spawnPointGet(cuboidIdx);

  // determine where to spawn mob
  spawnerGetRandomPointInCuboid(cuboid, pos);

  if (outPos) vector_copy(outPos, pos);
  if (outYaw) {
    *outYaw = clampAngle((cuboid->M1[14] + randYaw) + yawOff);
    
    // consider getting closest point in cuboid to outPos
    if (pvars->Emission.YawFaceCuboidIdx >= 0) {
      SpawnPoint* faceCuboid = spawnPointGet(pvars->Emission.YawFaceCuboidIdx);
      vector_subtract(dt, &faceCuboid->M0[12], outPos);
      *outYaw = clampAngle(atan2f(dt[1], dt[0]) + randYaw + yawOff);
    }
  }

  return 1;
}

//--------------------------------------------------------------------------
int spawnerSpawn(Moby* moby, int mobParamsIdx, int fromUid)
{
  if (moby->State == SPAWNER_STATE_RESETTING || moby->State == SPAWNER_STATE_SUSPENDED) return 0;
  if (!MapConfig.Functions.ModeTryCreateMobFunc) return 0;

  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  struct SpawnerMobParams* mobParams = &pvars->SpawnableMobParam[mobParamsIdx];
  struct MobSpawnParams* mobSpawnParams = &MapConfig.MobSpawnParams[mobParams->MobParamIdx];

  struct MobCreateArgs args = {
    .SpawnParamsIdx = mobParams->MobParamIdx,
    .Behavior = mobParams->MobBehavior,
    .Parent = moby,
    .Userdata = mobParamsIdx,
    .HealthMultiplier = mobParams->HealthMultiplier,
    .DamageMultiplier = mobParams->DamageMultiplier,
    .SpeedMultiplier = mobParams->SpeedMultiplier,
    .DifficultyStars = spawnerGetDifficultyStars(moby),
    .Config = &mobSpawnParams->Config,
    .SpawnFromUID = fromUid,
    .StartHealth = 0, // use default
    .StartAction = 0, // use default
  };

  // apply party scaling to spawned mobs stats
  struct RaidsPartyScaling* scaling = spawnerGetPartyScaling(moby);
  float weight = spawnerGetPartyWeight(scaling);
  if (scaling && weight > 0) {
    args.HealthMultiplier *= 1 + (scaling->Health - 1) * weight;
    args.DamageMultiplier *= 1 + (scaling->Damage - 1) * weight;
    args.SpeedMultiplier *= 1 + (scaling->Speed - 1) * weight;
  }

  if (spawnerGetRandomSpawnPoint(moby, mobParamsIdx, args.Position, &args.Yaw)) {
    spawnerRequestSpawn(moby, &args);
    DLOG(moby, "request spawn %d\n", gameGetTime());
    return 1;
    // if (MapConfig.Functions.ModeTryCreateMobFunc(&args)) {
    //   pvars->State.NumSpawned[mobParamsIdx]++;
    //   pvars->State.NumTotalSpawned++;
    //   return 1;
    // }
  }

  return 0;
}

//--------------------------------------------------------------------------
int spawnerSpawnRandom(Moby* moby)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  struct SpawnerSpawnConfig config = spawnerGetConfig(moby);
  int difficultyStars = spawnerGetDifficultyStars(moby);

  if (config.SpawnRateMultiplier <= 0.000001)
    return 0;

  int spawnerMobIdx = selectRandomIndex(SPAWNER_MAX_MOB_TYPES, moby, &spawnerIsValidMobSpawnIdx);
  if (spawnerMobIdx < 0) return 0;
  
  struct SpawnerMobParams* mobParams = &pvars->SpawnableMobParam[spawnerMobIdx];
  if (mobParams->MobParamIdx < 0 || mobParams->Probability <= 0)
    return 0;

  if (mobParams->MaxCanSpawnOrUnlimited > 0 && pvars->State.NumSpawned[spawnerMobIdx] >= mobParams->MaxCanSpawnOrUnlimited)
    return 0;

  if (MapConfig.State && mobParams->MaxCanAliveAtOnce > 0 && mobParams->MaxCanAliveAtOnce <= pvars->State.NumAlive[spawnerMobIdx])
    return 0;

  if (MapConfig.State && (mobParams->StarsMask & (1 << difficultyStars)) == 0)
    return 0;

  if (pvars->State.Cooldown[spawnerMobIdx] > 0)
    return 0;

  if (!rollChance(mobParams->Probability))
    return 0;

  // spawn
  if (spawnerSpawn(moby, spawnerMobIdx, -1)) {
    // set the next cooldown using the current population
    float spawnRate = config.SpawnRateMultiplier;
    if (config.MinAlive > 0 && pvars->State.NumTotalAlive < config.MinAlive
        && config.UnderMinSpawnRateMultiplier > 1) {
      spawnRate *= config.UnderMinSpawnRateMultiplier;
    }
    pvars->State.Cooldown[spawnerMobIdx] = mobParams->CooldownTicks / spawnRate;
    return 1;
  }

  return 0;
}

//--------------------------------------------------------------------------
int spawnerIsCompleted(Moby* moby)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  struct SpawnerSpawnConfig config = spawnerGetConfig(moby);

  if (missionIsComplete()) return 1;
  return pvars->State.NumTotalKilled >= config.NumMobsToSpawn;
}

//--------------------------------------------------------------------------
int spawnerCanSpawn(Moby* moby)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  struct SpawnerSpawnConfig config = spawnerGetConfig(moby);

  // if (MapConfig.State) {
  //   int totalAlive = MapConfig.State->MobStats.TotalAlive; // + MapConfig.State->MobStats.TotalSpawning;
  //   if (totalAlive >= MAX_MOBS_ALIVE_REAL) return 0;
  // }
  
  //DLOG(moby, "%d/%d %d/%d\n", pvars->State.NumTotalSpawned, config.NumMobsToSpawn, pvars->State.NumTotalAlive, config.MaxSpawnedAtOnce);
  return moby->State == SPAWNER_STATE_ACTIVATED
      && !spawnerIsCompleted(moby)
      && pvars->State.NumTotalSpawned < config.NumMobsToSpawn
      && (config.MaxSpawnedAtOnce == 0 || pvars->State.NumTotalAlive < config.MaxSpawnedAtOnce);
}

//--------------------------------------------------------------------------
int spawnerIsPlayerNear(Moby* moby)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;

  // player is near
  float despawnRadiusSqr = powf(spawnerGetDespawnRadius(moby), 2);
  if (pvars->State.ClosestPlayerDistSqr < despawnRadiusSqr)
    return 1;

  // player is inside spawn cuboid
  int i,j;
  Player** players = playerGetAll();
  for (j = 0; j < GAME_MAX_PLAYERS; ++j) {
    Player* player = players[j];
    if (!playerIsValid(player)) continue;

    for (i = 0; i < SPAWNER_MAX_SPAWN_CUBOIDS; ++i) {
        
      int cuboidIdx = pvars->SpawnCuboidIds[i];
      if (cuboidIdx < 0) continue;

      // get cuboid
      SpawnPoint* cuboid = spawnPointGet(cuboidIdx);
      if (spawnPointIsPointInside(cuboid, player->PlayerPosition, NULL))
        return 1;
    }
  }

  return 0;
}

//--------------------------------------------------------------------------
void spawnerOnStateChanged(Moby* moby)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;

  switch (moby->State)
  {
    case SPAWNER_STATE_SUSPENDED:
    case SPAWNER_STATE_RESETTING:
    {
      // cancel queued spawns, keeping counts until destruction finishes
      int i, count = 0;
      for (i = 0; i < spawnerSpawnRequestsCount; ++i) {
        if (spawnerSpawnRequests[i].Spawner != moby) {
          spawnerSpawnRequests[count++] = spawnerSpawnRequests[i];
        }
      }
      spawnerSpawnRequestsCount = count;
      if (moby->State == SPAWNER_STATE_RESETTING) spawnerSaveStateClear(moby);
      break;
    }
    case SPAWNER_STATE_COMPLETED:
    case SPAWNER_STATE_DEACTIVATED:
    {
      // reset runtime stats when deactivating
      memset(&pvars->State, 0, sizeof(pvars->State));
      spawnerSaveStateClear(moby);
      break;
    }
    case SPAWNER_STATE_ACTIVATED:
    {
      break;
    }
  }

}

//--------------------------------------------------------------------------
void spawnerBroadcastNewState(Moby* moby, enum SpawnerState state)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;

	// create event
	GuberEvent * guberEvent = guberCreateEvent(moby, SPAWNER_EVENT_SET_STATE);
  if (guberEvent) {
    guberEventWrite(guberEvent, &state, 4);

    // A queued state takes precedence over the default, even before it is received.
    pvars->Init = 1;
  }
}

//--------------------------------------------------------------------------
void spawnerUpdate(Moby* moby)
{
  int i;
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;

  // initialize by sending first state
  if (!pvars->Init) {
    if (gameAmIHost() && spawnerInitialized) {
      spawnerBroadcastNewState(moby, pvars->DefaultState ? SPAWNER_STATE_ACTIVATED : SPAWNER_STATE_DEACTIVATED);
    }
    
    return;
  }

  // detect when state was changed
  if ((moby->Triggers & 1) == 0) {
    spawnerOnStateChanged(moby);
    moby->Triggers |= 1;
  }

  for (i = 0; i < SPAWNER_MAX_MOB_TYPES; ++i) {
    decTimerU32(&pvars->State.Cooldown[i]);
  }

  if (!gameAmIHost()) return;

  // retain saved mobs and progress until reactivated
  if (moby->State == SPAWNER_STATE_SUSPENDED) return;

  // wait for existing mobs and in-flight spawn events before returning to off
  if (moby->State == SPAWNER_STATE_RESETTING) {
    if (pvars->State.NumTotalAlive > 0) return;

    Moby* child = mobyListGetStart();
    Moby* end = mobyListGetEnd();
    for (; child < end; ++child) {
      if (child->PParent == moby && !mobyIsDestroyed(child) && mobyIsMob(child)) return;
    }

    spawnerBroadcastNewState(moby, SPAWNER_STATE_DEACTIVATED);
    return;
  }

  // add delay after game loads before spawners start spawning
  // to try and mitigate lag/crashing at the start
  if (spawnerInitializedTicks) return;

  // check if completed
  if (moby->State != SPAWNER_STATE_DEACTIVATED && moby->State != SPAWNER_STATE_COMPLETED && spawnerIsCompleted(moby)) {
    DLOG(moby, "spawner %08X completed\n", (u32)moby);
    spawnerBroadcastNewState(moby, SPAWNER_STATE_COMPLETED);
    return;
  }

  // allow map-controlled encounters on hubs and minigames
  if (!missionIsActive() && !isOnHubWorld() && !missionIsMinigame()) return;
  if (moby->State != SPAWNER_STATE_ACTIVATED) return;

  // update closest player dist
  float closestDistSqr = 10000000.0;
  Player** players = playerGetAll();
  VECTOR dt;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = players[i];
    if (!playerIsValid(player)) continue;

    vector_subtract(dt, player->PlayerPosition, moby->Position);
    float distSqr = vector_sqrmag(dt);
    if (distSqr < closestDistSqr) {
      closestDistSqr = distSqr;
    }
  }

  pvars->State.PlayerIsNear = spawnerIsPlayerNear(moby);

  // spawn
  spawnerNumActive++;
  if (spawnerCanSpawn(moby)) {
    
    // 
    pvars->State.ClosestPlayerDistSqr = closestDistSqr;
    if (spawnerMinClosestDistToPlayerSqr < 0 || closestDistSqr < spawnerMinClosestDistToPlayerSqr)
      spawnerMinClosestDistToPlayerSqr = closestDistSqr;
    if (closestDistSqr > spawnerMaxClosestDistToPlayerSqr)
      spawnerMaxClosestDistToPlayerSqr = closestDistSqr;

    if (spawnerSpawnRandom(moby)) {
      
    }
  }
}

//--------------------------------------------------------------------------
void spawnerOnChildMobUpdate(Moby* moby, Moby* childMoby, u32 userdata)
{
	struct MobPVar* childPVars = (struct MobPVar*)childMoby->PVar;
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  int i;

  // force path graph
  childPVars->MobVars.MoveVars.PathGraphIdx = pvars->PathGraphIdx;

  // only the owner can request a replacement or remove an active child
  if (!mobAmIOwner(childMoby) || childPVars->MobVars.Destroy || childPVars->MobVars.RespawnPending) return;

  // suspended children wait for the host's throttled despawn event
  if (moby->State == SPAWNER_STATE_SUSPENDED) {
    return;
  }

  // destroy if spawner has completed or is resetting
  if (moby->State == SPAWNER_STATE_COMPLETED || moby->State == SPAWNER_STATE_RESETTING) {
    spawnerDestroyMob(moby, childMoby, userdata, 1, 0);
    return;
  }

  // check if mob has left habitable cuboids
  // if no habitable cuboids are defined, then this will do nothing
  int notInside = 0;
  for (i = 0; i < SPAWNER_MAX_HABITABLE_CUBOIDS; ++i) {
    int cuboidIdx = pvars->HabitableCuboidIds[i];
    if (cuboidIdx < 0) continue;

    SpawnPoint* cuboid = spawnPointGet(cuboidIdx);
    if (spawnPointIsPointInside(cuboid, childMoby->Position, NULL)) {
      notInside = 0;
      break;
    }

    notInside = 1;
  }

  // if spawner is idled and we're not inside a habitable cuboid, despawn
  if (moby->State != SPAWNER_STATE_ACTIVATED && notInside) {
    spawnerDestroyMob(moby, childMoby, userdata, 0, 0);
    return;
  }

  // keep the old child until a replacement has actually spawned
  if (childPVars->MobVars.Respawn) {
    // pass to mob
    // let mob override respawn logic
    if (!childPVars->VTable->OnRespawn || childPVars->VTable->OnRespawn(childMoby)) {
      spawnerSpawn(moby, userdata, guberGetUID(childMoby));
    } else {
      childPVars->MobVars.Respawn = 0;
    }
  } else if (notInside) {
    // respawn if not in habitable cuboid
    if (!childPVars->VTable->OnRespawn || childPVars->VTable->OnRespawn(childMoby)) {
      spawnerSpawn(moby, userdata, guberGetUID(childMoby));
    }
  }

}

//--------------------------------------------------------------------------
void spawnerOnChildMobSpawned(Moby* moby, Moby* childMoby, u32 userdata, int fromThisClient)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  if (userdata >= SPAWNER_MAX_MOB_TYPES) return;
  if (moby->State == SPAWNER_STATE_COMPLETED || moby->State == SPAWNER_STATE_DEACTIVATED) return;

  // the creating client already reserved these counts on successful creation
  if (!fromThisClient) {
    pvars->State.NumSpawned[userdata]++;
    pvars->State.NumTotalSpawned++;
    pvars->State.NumAlive[userdata]++;
    pvars->State.NumTotalAlive++;
  }
  DLOG(moby, "MOB%d: %d spawned %08X (%d/%d)\n", userdata, gameGetTime(), (u32)childMoby, pvars->State.NumSpawned[userdata], pvars->State.NumTotalSpawned + pvars->State.NumTotalKilled);
}

//--------------------------------------------------------------------------
void spawnerOnChildMobDestroyed(Moby* moby, Moby* childMoby, u32 userdata)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  struct MobPVar* childPVars = childMoby->PVar;
  if (userdata >= SPAWNER_MAX_MOB_TYPES) return;
  if (childMoby == spawnerSuspendPendingMoby) spawnerSuspendPendingMoby = NULL;

  // terminal states already cleared the encounter's counters
  if (moby->State == SPAWNER_STATE_COMPLETED || moby->State == SPAWNER_STATE_DEACTIVATED) return;

  pvars->State.NumTotalAlive--;
  pvars->State.NumAlive[userdata]--;
  if (childPVars->MobVars.Destroy == MOB_DESTROY_DESPAWN || childPVars->MobVars.Destroy == MOB_DESTROY_REMOVED) {
    if (childPVars->MobVars.Destroy == MOB_DESTROY_DESPAWN)
      spawnerSaveStateAddMob(moby, childMoby);
    pvars->State.NumTotalSpawned--;
    pvars->State.NumSpawned[userdata]--;
  } else {
    pvars->State.NumTotalKilled++;
    pvars->State.NumKilled[userdata]++;
  }

  DLOG(moby, "SPAWNER %08X: ONDESTROY %08X (spawned:%d alive:%d killed:%d)\n", (u32)moby, (u32)childMoby, pvars->State.NumTotalSpawned, pvars->State.NumTotalAlive, pvars->State.NumTotalKilled);
  //DLOG(moby, "DESTROY MOB%d: spawned:%d alive:%d killed:%d\n", userdata, pvars->State.NumSpawned[userdata], pvars->State.NumAlive[userdata], pvars->State.NumKilled[userdata]);
  //DLOG(moby, "SPAWNER %d/%d\n", pvars->State.NumTotalKilled, pvars->NumMobsToSpawn);
}

//--------------------------------------------------------------------------
int spawnerOnChildIsTargetInAggroZone(Moby* moby, Moby* childMoby, u32 userdata, Moby* target)
{
  int i;
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;

  for (i = 0; i < SPAWNER_MAX_AGGRO_CUBOIDS; ++i) {
    int cuboidIdx = pvars->AggroCuboidIds[i];
    if (cuboidIdx < 0) continue;

    SpawnPoint* cuboid = spawnPointGet(cuboidIdx);
    if (spawnPointIsPointInside(cuboid, target->Position, NULL)) {
      return 1;
    }
  }

  return 0;
}

//--------------------------------------------------------------------------
int spawnerOnChildConsiderRoamTarget(Moby* moby, Moby* childMoby, u32 userdata, VECTOR targetPosition)
{
  int i;
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;

  // check if target is in a roam cuboids
  // if no roam cuboids are defined, then check habitable cuboids
  int hasRoamCuboid = 0;
  for (i = 0; i < SPAWNER_MAX_ROAMABLE_CUBOIDS; ++i) {
    int cuboidIdx = pvars->RoamableCuboidIds[i];
    if (cuboidIdx < 0) continue;

    SpawnPoint* cuboid = spawnPointGet(cuboidIdx);
    if (spawnPointIsPointInside(cuboid, targetPosition, NULL)) {
      return 1;
    }

    hasRoamCuboid = 1;
  }

  // check if target is in a habitable cuboids
  // if no habitable cuboids are defined, then return 1
  int hasHabitableCuboid = 0;
  if (!hasRoamCuboid) {
    for (i = 0; i < SPAWNER_MAX_HABITABLE_CUBOIDS; ++i) {
      int cuboidIdx = pvars->HabitableCuboidIds[i];
      if (cuboidIdx < 0) continue;

      SpawnPoint* cuboid = spawnPointGet(cuboidIdx);
      if (spawnPointIsPointInside(cuboid, targetPosition, NULL)) {
        return 1;
      }

      hasHabitableCuboid = 1;
    }
  }

  // allow any if no roam/habitable cuboids defined
  return !hasRoamCuboid && !hasHabitableCuboid;
}

//--------------------------------------------------------------------------
void spawnerOnChildGetRandomRoamTarget(Moby* moby, Moby* childMoby, VECTOR outPosition)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  struct MobPVar* childPVars = (struct MobPVar*)childMoby->PVar;
  struct PathGraph* path = pathGetMobyPathGraph(childMoby, &childPVars->MobVars.MoveVars);
  if (mobAmIOwner(childMoby)) {

    // select random roamable cuboid
    int selSpawnIdx = selectRandomIndex(SPAWNER_MAX_ROAMABLE_CUBOIDS, moby, spawnerIsValidCuboidRoamIdx);
    if (path && path->NumNodes > 0 && selSpawnIdx < 0) {

      int r = rand(path->NumNodes);
      int count = 0;

      // try and find a node thats in a habitable cuboid
      while (count < path->NumNodes && !spawnerOnChildConsiderRoamTarget(moby, childMoby, childPVars->MobVars.Userdata, path->Nodes[r])) {
        r = (r + 1) % path->NumNodes;
        ++count;
      }

      pathGetNodePosition(path, r, 0, outPosition);
      return;
    }

    int cuboidIdx = pvars->RoamableCuboidIds[selSpawnIdx];
    if (cuboidIdx < 0) return;

    // get cuboid
    SpawnPoint* cuboid = spawnPointGet(cuboidIdx);

    // determine where to spawn mob
    spawnerGetRandomPointInCuboid(cuboid, outPosition);
    //outPosition[2] += 3;
  }
}

//--------------------------------------------------------------------------
void spawnerOnGuberCreated(Moby* moby)
{
  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;

  moby->PUpdate = &spawnerUpdate;
  moby->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;

  memset(&pvars->State, 0, sizeof(pvars->State));
  pvars->Init = 0;

  // 
  struct Guber* guber = guberGetObjectByMoby(moby);
  ((GuberMoby*)guber)->TeamNum = 10;

  // print pvars
  #if PRINT_SPAWNER_PVARS
    int i;
    DLOG(moby, "Configs\n");
    for (i = 0; i < RAIDS_DIFFICULTY_COUNT; ++i) {
      DLOG(moby, " [%d].NumMobsToSpawn=%d\n", i, pvars->Config[i].NumMobsToSpawn);
      DLOG(moby, " [%d].SpawnRateMultiplier=%f\n", i, pvars->Config[i].SpawnRateMultiplier);
      DLOG(moby, " [%d].MinAlive=%d\n", i, pvars->Config[i].MinAlive);
      DLOG(moby, " [%d].UnderMinSpawnRateMultiplier=%f\n", i, pvars->Config[i].UnderMinSpawnRateMultiplier);
    }
    DLOG(moby, "PathGraphIdx=%d\n", pvars->PathGraphIdx);
    DLOG(moby, "SpawnCuboidIds\n");
    for (i = 0; i < SPAWNER_MAX_SPAWN_CUBOIDS; ++i) { DLOG(moby, " [%d]=%d\n", i, pvars->SpawnCuboidIds[i]); }
    DLOG(moby, "SpawnableMobParam\n");
    for (i = 0; i < SPAWNER_MAX_MOB_TYPES; ++i) {
      DLOG(moby, " [%d].MobParamIdx=%d\n", i, pvars->SpawnableMobParam[i].MobParamIdx);
      DLOG(moby, " [%d].Probability=%f\n", i, pvars->SpawnableMobParam[i].Probability);
      DLOG(moby, " [%d].HealthMultiplier=%f\n", i, pvars->SpawnableMobParam[i].HealthMultiplier);
      DLOG(moby, " [%d].DamageMultiplier=%f\n", i, pvars->SpawnableMobParam[i].DamageMultiplier);
      DLOG(moby, " [%d].SpeedMultiplier=%f\n", i, pvars->SpawnableMobParam[i].SpeedMultiplier);
      DLOG(moby, " [%d].MaxCanSpawnOrUnlimited=%d\n", i, pvars->SpawnableMobParam[i].MaxCanSpawnOrUnlimited);
    }
  #endif
}

//--------------------------------------------------------------------------
int spawnerHandleEvent_SetState(Moby* moby, GuberEvent* event)
{
  int state;
  if (!moby || !moby->PVar)
    return 0;

  struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
  
	// read event
	guberEventRead(event, &state, 4);
  pvars->Init = 1;
  mobySetState(moby, state, -1);
  return 0;
}

//--------------------------------------------------------------------------
struct Guber* spawnerGetGuber(Moby* moby)
{
	if (moby->OClass == SPAWNER_OCLASS && moby->PVar)
		return moby->Guber;
	
	return 0;
}

//--------------------------------------------------------------------------
int spawnerHandleEvent(Moby* moby, GuberEvent* event)
{
	if (!moby || !event)
		return 0;

	if (isInGame() && !mobyIsDestroyed(moby) && moby->OClass == SPAWNER_OCLASS && moby->PVar) {
		u32 upgradeEvent = event->NetEvent.EventID;

		switch (upgradeEvent)
		{
      case SPAWNER_EVENT_SET_STATE: { return spawnerHandleEvent_SetState(moby, event); }
			default:
			{
				DLOG(moby, "unhandle spawner event %d\n", upgradeEvent);
				break;
			}
		}
	}

	return 0;
}

//--------------------------------------------------------------------------
int spawnerIsPointNearPlayer(VECTOR position, float radius)
{
  VECTOR dt;
  float radiusSqr = radius * radius;
  Player** players = playerGetAll();

  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* p = players[i];
    if (!playerIsValid(p) || playerIsDead(p)) continue;

    vector_subtract(dt, p->PlayerPosition, position);
    float sqrDist = vector_sqrmag(dt);
    if (sqrDist <= radiusSqr) return 1;
  }

  return 0;
}

//--------------------------------------------------------------------------
void spawnerTryDespawnMob(Moby* moby, float maxMobsAllocatedPerSpawner)
{
  if (!MapConfig.State) return;

  Moby** mobs = MapConfig.State->AllMobsSorted;
  if (!mobs) return;

  int i;
  Moby* furthest = NULL;
  float furthestDistSqr = 0;
  for (i = 0; i < MapConfig.State->AllMobsSortedCount; ++i)
  {
    Moby* mob = mobs[i];
    if (!mob || !mobyIsMob(mob) || mobyIsDestroyed(mob)) continue;
  
    Moby* parent = mob->PParent;
    if (parent && parent->OClass == SPAWNER_OCLASS) {
      if (parent->State == SPAWNER_STATE_SUSPENDED) continue;

      struct SpawnerPVar* parentPVars = (struct SpawnerPVar*)parent->PVar;
      struct MobPVar* mobPVars = (struct MobPVar*)mob->PVar;
      if (mobPVars->MobVars.Destroy) continue;

      // use self despawn radius if mob is owned by calling spawner
      // reject mob if spawner doesn't allow despawning its own mobs
      float despawnRadius = spawnerGetDespawnRadius(parent);
      if (parent == moby) {
        if (parentPVars->SelfDespawnRadius <= 0) continue;
        despawnRadius = parentPVars->SelfDespawnRadius;
      }

      float distFromPlayerSqr = mobPVars->MobVars.ClosestDistToPlayer;
      if (distFromPlayerSqr > furthestDistSqr) {
        float despawnRadiusSqr = despawnRadius * despawnRadius;
        if (distFromPlayerSqr > despawnRadiusSqr) {
          furthest = mob;
          furthestDistSqr = mobPVars->MobVars.ClosestDistToPlayer;
        }
      }
    }
  }

  // destroy furthest
  if (furthest) {
    struct MobPVar* mobPVars = (struct MobPVar*)furthest->PVar;
    if (spawnerDestroyMob(furthest->PParent, furthest, mobPVars->MobVars.Userdata, 0, 1)) {
      spawnerSpawnPressureTicks = TPS * 2;
      // int totalAlive = MapConfig.State ? (MapConfig.State->MobStats.TotalAlive + MapConfig.State->MobStats.TotalSpawning) : 0;
      // DPRINTF("despawning mob %08X (%04X) from spawner %d for spawner %d (alive:%d spawning:%d)\n", furthest, furthest->OClass, furthest->PParent->UID, moby->UID, MapConfig.State->MobStats.TotalAlive, MapConfig.State->MobStats.TotalSpawning);
    }
  }
}

//--------------------------------------------------------------------------
void spawnerDespawnSuspendedMob(void)
{
  if (!gameAmIHost() || !MapConfig.State || !MapConfig.State->AllMobsSorted) return;

  // share one despawn interval across all suspended spawners
  decTimerU32(&spawnerSuspendDespawnTicks);

  // wait for the previous event before selecting another child
  Moby* pending = spawnerSuspendPendingMoby;
  if (pending && !mobyIsDestroyed(pending)) return;
  spawnerSuspendPendingMoby = NULL;

  if (spawnerSuspendDespawnTicks) return;

  // find a live child of a suspended spawner
  Moby** mobs = MapConfig.State->AllMobsSorted;
  int i;
  for (i = 0; i < MapConfig.State->AllMobsSortedCount; ++i) {
    Moby* child = mobs[i];
    if (!child || mobyIsDestroyed(child) || !mobyIsMob(child)
        || !child->PVar || !child->Guber) continue;

    Moby* parent = child->PParent;
    if (!parent || mobyIsDestroyed(parent) || !parent->PVar || parent->OClass != SPAWNER_OCLASS
        || parent->State != SPAWNER_STATE_SUSPENDED) continue;

    struct MobPVar* pvars = child->PVar;
    if (pvars->MobVars.Destroy || pvars->MobVars.Destroyed) continue;

    if (spawnerDestroyMob(parent, child, pvars->MobVars.Userdata, 0, 1)) {
      spawnerSuspendPendingMoby = child;
      spawnerSuspendDespawnTicks = SPAWNER_SUSPEND_DESPAWN_INTERVAL_TICKS;
    }

    return;
  }
}

//--------------------------------------------------------------------------
int spawnerTryCreateMob(Moby* moby, struct MobCreateArgs* args)
{
  struct SpawnerPVar* pvars = moby->PVar;
  struct MobPVar* oldPVars = NULL;
  if (moby->State == SPAWNER_STATE_COMPLETED || moby->State == SPAWNER_STATE_DEACTIVATED
      || moby->State == SPAWNER_STATE_RESETTING || moby->State == SPAWNER_STATE_SUSPENDED) return 0;
  if (args->Userdata >= SPAWNER_MAX_MOB_TYPES) return 0;
  if (!MapConfig.Functions.ModeTryCreateMobFunc) return 0;

  if (args->SpawnFromUID != -1) {
    GuberMoby* oldGuber = (GuberMoby*)guberGetObjectByUID(args->SpawnFromUID);
    Moby* oldMoby = oldGuber ? oldGuber->Moby : NULL;
    if (!oldMoby || mobyIsDestroyed(oldMoby) || !oldMoby->PVar || oldMoby->PParent != moby || !mobAmIOwner(oldMoby)) return 0;

    oldPVars = oldMoby->PVar;
    if (oldPVars->MobVars.Destroy || oldPVars->MobVars.Destroyed || oldPVars->MobVars.RespawnPending) return 0;
  }

  if (!MapConfig.Functions.ModeTryCreateMobFunc(args)) return 0;

  // reserve capacity until this client's spawn event arrives
  pvars->State.NumSpawned[args->Userdata]++;
  pvars->State.NumTotalSpawned++;
  pvars->State.NumAlive[args->Userdata]++;
  pvars->State.NumTotalAlive++;
  if (oldPVars) oldPVars->MobVars.RespawnPending = 1;
  return 1;
}

//--------------------------------------------------------------------------
void spawnerStart(void)
{
  decTimerU32(&spawnerInitializedTicks);
  spawnerDespawnSuspendedMob();

  // keep distant spawns blocked until there is sustained spare capacity
  int totalAlive = MapConfig.State ? (MapConfig.State->MobStats.TotalAlive + MapConfig.State->MobStats.TotalSpawning) : 0;
  if (totalAlive >= MAX_MOBS_ALIVE_REAL * 0.9f
      || (spawnerSpawnPressureTicks && totalAlive >= MAX_MOBS_ALIVE_REAL * 0.75f)) {
    spawnerSpawnPressureTicks = TPS * 2;
  } else {
    decTimerU32(&spawnerSpawnPressureTicks);
  }

  spawnerInitialized = 1;
  spawnerNumLastActive = spawnerNumActive;
  spawnerNumActive = 0;
  //int hasDespawnedThisTick = 0;
  struct SpawnerSpawnRequest deferredRequests[SPAWNER_MAX_SPAWN_REQUESTS];
  int deferredRequestsCount = 0;

  int i;
  int countHasPlayerIsNear = 0;
  for (i = 0; i < spawnerSpawnRequestsCount; ++i) {
    struct SpawnerSpawnRequest* request = &spawnerSpawnRequests[i];
    Moby* moby = request->Spawner;
    struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
    
    if (pvars->State.PlayerIsNear) {
      countHasPlayerIsNear += 1;
    }
  }

  for (i = 0; i < spawnerSpawnRequestsCount; ++i) {
    int totalAlive = MapConfig.State ? (MapConfig.State->MobStats.TotalAlive + MapConfig.State->MobStats.TotalSpawning) : 0;
    if (totalAlive >= MAX_MOBS_ALIVE_REAL * 0.9f)
      spawnerSpawnPressureTicks = TPS * 2;
    int restrictSpawning = spawnerSpawnPressureTicks > 0;
    struct SpawnerSpawnRequest* request = &spawnerSpawnRequests[i];
    Moby* moby = request->Spawner;
    struct SpawnerPVar* pvars = (struct SpawnerPVar*)moby->PVar;
    struct MobCreateArgs mobCreateArgs;
    memcpy(&mobCreateArgs, &request->SpawnArgs, sizeof(struct MobCreateArgs));

    if (moby->State == SPAWNER_STATE_RESETTING || moby->State == SPAWNER_STATE_SUSPENDED) continue;

    // respawn mob bypasses spawn logic
    int isRespawn = mobCreateArgs.SpawnFromUID != -1;
    if (isRespawn) {
      spawnerTryCreateMob(moby, &mobCreateArgs);
      continue;
    }

    // Queued requests may outlive the conditions that allowed them to spawn.
    struct SpawnerMobParams* mobParams = &pvars->SpawnableMobParam[mobCreateArgs.Userdata];
    if (!spawnerCanSpawn(moby)) continue;
    if (mobParams->MaxCanSpawnOrUnlimited > 0 && pvars->State.NumSpawned[mobCreateArgs.Userdata] >= mobParams->MaxCanSpawnOrUnlimited)
      continue;
    if (mobParams->MaxCanAliveAtOnce > 0 && pvars->State.NumAlive[mobCreateArgs.Userdata] >= mobParams->MaxCanAliveAtOnce)
      continue;

    // check priority
    float priority = (pvars->State.ClosestPlayerDistSqr - spawnerMinClosestDistToPlayerSqr) / ((spawnerMaxClosestDistToPlayerSqr-spawnerMinClosestDistToPlayerSqr) + 1);
    int spawn = !restrictSpawning || rollChance(1.0f - priority);
    if (!spawn) {
      DLOG(request->Spawner, "spawn %d failed, spawn restricted and low priority (%f of [%f - %f] => priority:%f)\n"
      , mobCreateArgs.Userdata
      , pvars->State.ClosestPlayerDistSqr
      , spawnerMinClosestDistToPlayerSqr
      , spawnerMaxClosestDistToPlayerSqr
      , priority);

      continue;
    }

    // check for existing despawned save state that can be resurrected
    u32 saveStateUid = 0;
    int saveStateIdx = spawnerSaveStateFind(moby, mobCreateArgs.Userdata);
    struct SpawnerSavedStateItem* savedState = spawnerSaveStateGet(saveStateIdx);
    if (savedState) {
      saveStateUid = savedState->Uid;

      vector_copy(mobCreateArgs.Position, savedState->Position);
      mobCreateArgs.Yaw = savedState->Yaw;
      mobCreateArgs.StartHealth = savedState->Health;
      mobCreateArgs.StartAction = savedState->Action;
    }

    // only admit nearby spawns while the mob budget is under pressure
    float despawnRadius = spawnerGetDespawnRadius(moby) * 0.8;
    int isSpawnNearPlayer = spawnerIsPointNearPlayer(mobCreateArgs.Position, despawnRadius);
    if (restrictSpawning && !isSpawnNearPlayer) {
          DLOG(request->Spawner, "spawn %d failed, need delete mob (isSpawnNearPlayer:%d)\n"
            , mobCreateArgs.Userdata
            , isSpawnNearPlayer);
      continue;
    }

    // we need to despawn other mobs
    if (totalAlive >= MAX_MOBS_ALIVE_REAL) {

      //if (pvars->State.PlayerIsNear)
      if (isSpawnNearPlayer) {
        spawnerTryDespawnMob(moby, MAX_MOBS_ALIVE_REAL / (float)countHasPlayerIsNear);
        
        totalAlive = MapConfig.State ? (MapConfig.State->MobStats.TotalAlive + MapConfig.State->MobStats.TotalSpawning) : 0;
        if (totalAlive >= MAX_MOBS_ALIVE_REAL) {
          DLOG(request->Spawner, "spawn %d failed, couldn't make room (totalAlive:%d/%d)\n"
            , mobCreateArgs.Userdata
            , totalAlive
            , MAX_MOBS_ALIVE_REAL);
          continue;
        }
      } else {
        DLOG(request->Spawner, "spawn %d failed, not near player and not enough room (totalAlive:%d/%d)\n"
          , mobCreateArgs.Userdata
          , totalAlive
          , MAX_MOBS_ALIVE_REAL);
        continue;
      }
    }
    
    //DPRINTF("spawning mob %04X for spawner %d (alive:%d spawning:%d)\n", MapConfig.MobSpawnParams[mobCreateArgs.SpawnParamsIdx].OClass, moby->UID, MapConfig.State->MobStats.TotalAlive, MapConfig.State->MobStats.TotalSpawning);

    // don't spawn
    //if (countHasPlayerIsNear && !pvars->State.PlayerIsNear)
    //  continue;

    // check for walkable ground
    VECTOR spawnFrom, spawnTo, up={0,0,0.1,0}, down = {0,0,-30,0};
    vector_add(spawnFrom, mobCreateArgs.Position, up);
    vector_add(spawnTo, mobCreateArgs.Position, down);
    if (!CollLine_Fix(spawnFrom, spawnTo, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, NULL, NULL)) {
      memcpy(&deferredRequests[deferredRequestsCount], request, sizeof(struct SpawnerSpawnRequest));
      deferredRequestsCount++;
      DLOG(request->Spawner, "spawn %d failed, could not find any ground (pos:(%.2f,%.2f,%.2f))\n"
        , mobCreateArgs.Userdata
        , mobCreateArgs.Position[0]
        , mobCreateArgs.Position[1]
        , mobCreateArgs.Position[2]);

      // if savestate is not above walkable ground, discard it
      spawnerSaveStateConsumeIfMatches(saveStateIdx, saveStateUid);
      continue;
    }

    // verify point is walkable
    if (!mobCollisionIdIsWalkable(CollLine_Fix_GetHitCollisionId())) {
      memcpy(&deferredRequests[deferredRequestsCount], request, sizeof(struct SpawnerSpawnRequest));
      deferredRequestsCount++;
      DLOG(request->Spawner, "spawn %d failed, could not find good ground (colId:%2X)\n"
        , mobCreateArgs.Userdata
        , CollLine_Fix_GetHitCollisionId());

      // if savestate is not above walkable ground, discard it
      spawnerSaveStateConsumeIfMatches(saveStateIdx, saveStateUid);
      continue;
    }

    // check ground slope
    VECTOR groundNormal, tangent, groundUp = {0,0,1,0};
    vector_normalize(groundNormal, CollLine_Fix_GetHitNormal());
    float groundSlope = acosf(vector_innerproduct(groundUp, groundNormal));
    float maxSlope = (35*MATH_DEG2RAD);
    if (fabsf(groundSlope) > maxSlope) {
      memcpy(&deferredRequests[deferredRequestsCount], request, sizeof(struct SpawnerSpawnRequest));
      deferredRequestsCount++;
      DLOG(request->Spawner, "spawn %d failed, could not find good ground (slope:%f > %f)\n"
        , mobCreateArgs.Userdata
        , groundSlope
        , maxSlope);

      // if savestate is not above walkable ground, discard it
      spawnerSaveStateConsumeIfMatches(saveStateIdx, saveStateUid);
      continue;
    }

    vector_add(mobCreateArgs.Position, CollLine_Fix_GetHitPosition(), up);
    if (spawnerTryCreateMob(moby, &mobCreateArgs)) {
      DLOG(moby, "spawned %d\n", gameGetTime());

      // end the burst for every mob type once the minimum is reached
      struct SpawnerSpawnConfig config = spawnerGetConfig(moby);
      if (config.MinAlive > 0 && pvars->State.NumTotalAlive == config.MinAlive
          && config.UnderMinSpawnRateMultiplier > 1 && config.SpawnRateMultiplier > 0.000001) {
        int j;
        for (j = 0; j < SPAWNER_MAX_MOB_TYPES; ++j) {
          u32 cooldown = pvars->SpawnableMobParam[j].CooldownTicks / config.SpawnRateMultiplier;
          if (pvars->State.Cooldown[j] < cooldown)
            pvars->State.Cooldown[j] = cooldown;
        }
      }

      // consume savestate after successful spawn
      spawnerSaveStateConsumeIfMatches(saveStateIdx, saveStateUid);
    }
  }

  memcpy(spawnerSpawnRequests, deferredRequests, deferredRequestsCount * sizeof(struct SpawnerSpawnRequest));
  spawnerSpawnRequestsCount = deferredRequestsCount;
  spawnerMinClosestDistToPlayerSqr = -1;
  spawnerMaxClosestDistToPlayerSqr = 1;
}

//--------------------------------------------------------------------------
void spawnerInit(void)
{
  int i;
  spawnerCleanup();
  spawnerInitialized = 0;
  spawnerInitializedTicks = 0;

  memset(spawnerSpawnRequests, 0, sizeof(spawnerSpawnRequests));
  spawnerSpawnRequestsCount = 0;

  spawnerSuspendDespawnTicks = 0;
  spawnerSuspendPendingMoby = NULL;

  // init despawn list
  spawnerSaveStateListUidCounter = 0;
  int saveStateBytes = sizeof(*spawnerSaveStateList) * SPAWNER_SAVESTATE_CAPACITY;
  spawnerSaveStateList = malloc(saveStateBytes);
  if (spawnerSaveStateList) {
    memset(spawnerSaveStateList, 0, saveStateBytes);
    spawnerSaveStateFreeHead = 0;
    for (i = 0; i < SPAWNER_SAVESTATE_CAPACITY; ++i) {
      spawnerSaveStateList[i].PrevIdx = SPAWNER_SAVESTATE_NONE;
      spawnerSaveStateList[i].NextIdx = (i < (SPAWNER_SAVESTATE_CAPACITY - 1)) ? i + 1 : SPAWNER_SAVESTATE_NONE;
    }
  } else {
    printf("Unable to allocate spawner saved states (%d bytes)\n", saveStateBytes);
  }


  Moby* temp = mobySpawn(SPAWNER_OCLASS, 0);
  if (!temp)
    return;

  // set vtable callbacks
  MobyFunctions* mobyFunctionsPtr = mobyGetFunctions(temp);
  if (mobyFunctionsPtr) {
    mapInstallMobyFunctions(mobyFunctionsPtr);
    DPRINTF("SPAWNER oClass:%04X mClass:%02X func:%08X getGuber:%08X handleEvent:%08X\n", temp->OClass, temp->MClass, (u32)mobyFunctionsPtr, (u32)mobyFunctionsPtr->GetGuberObject, (u32)mobyFunctionsPtr->MobyEventHandler);
  }
  mobyDestroy(temp);
  
  // create gubers for spawners
  Moby* moby = mobyListGetStart();
	while ((moby = mobyFindNextByOClass(moby, SPAWNER_OCLASS)))
	{
		if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct Guber* guber = guberGetOrCreateObjectByMoby(moby, -1, 1);
      DLOG(moby, "found spawner %08X %08X\n", (u32)moby, (u32)guber);
      if (guber) {
        spawnerOnGuberCreated(moby);
      }
    }

		++moby;
	}

  spawnerInitializedTicks = TPS;
  DPRINTF("spawner pvar size %d\n", sizeof(struct SpawnerPVar));
}

//--------------------------------------------------------------------------
void spawnerCleanup(void)
{
  if (spawnerSaveStateList) free(spawnerSaveStateList);
  spawnerSaveStateList = NULL;
  spawnerSaveStateFreeHead = SPAWNER_SAVESTATE_NONE;
  spawnerSaveStateOldest = SPAWNER_SAVESTATE_NONE;
  spawnerSaveStateNewest = SPAWNER_SAVESTATE_NONE;
}
