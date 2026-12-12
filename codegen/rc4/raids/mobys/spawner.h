#ifndef RAIDS_SPAWNER_H
#define RAIDS_SPAWNER_H

#include <stddef.h>
#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/math.h>
#include <libdl/time.h>
#include <libdl/player.h>
#include <libdl/math3d.h>
#include "mobs/mob.h"
#include "game.h"

#define SPAWNER_OCLASS                        (0x4001)
#define SPAWNER_MAX_SPAWN_CUBOIDS             (4)
#define SPAWNER_MAX_HABITABLE_CUBOIDS         (4)
#define SPAWNER_MAX_AGGRO_CUBOIDS             (4)
#define SPAWNER_MAX_ROAMABLE_CUBOIDS          (4)
#define SPAWNER_MAX_MOB_TYPES                 (8)

#define SPAWNER_MAX_SPAWN_REQUESTS            (40)
#define SPAWNER_SPAWN_NEAR_DISTANCE           (100)

#define SPAWNER_SAVESTATE_CAPACITY (512)
#define SPAWNER_SAVESTATE_NONE     (-1)

#define SPAWNER_SUSPEND_DESPAWN_INTERVAL_TICKS  (2)

enum SpawnerEventType {
	SPAWNER_EVENT_SPAWN,
  SPAWNER_EVENT_SET_STATE,
};

enum SpawnerState {
	SPAWNER_STATE_DEACTIVATED,
	SPAWNER_STATE_PAUSED,
	SPAWNER_STATE_ACTIVATED,
	SPAWNER_STATE_RESETTING,
  SPAWNER_STATE_SUSPENDED,
	SPAWNER_STATE_COMPLETED = 127,
};

enum SpawnerPartyScalingMode {
  SPAWNER_PARTY_SCALING_MAP_DEFAULT = 0,
  SPAWNER_PARTY_SCALING_CUSTOM = 1,
  SPAWNER_PARTY_SCALING_DISABLED = 2,
};

struct SpawnerSpawnRequest
{
  Moby* Spawner;
  int Time;
  struct MobCreateArgs SpawnArgs;
};

struct SpawnerSavedStateItem
{
  VECTOR Position;
  Moby* Spawner;
  int MobParamIdx;
  int Action;
  float Health;
  float Yaw;

  // 
  u32 Uid;
  int PrevIdx;
  int NextIdx;
};

struct SpawnerSpawnConfig
{
  int NumMobsToSpawn;
  float SpawnRateMultiplier;
  u8 MaxSpawnedAtOnce; // 0=MAX
  int MinAlive;
  float UnderMinSpawnRateMultiplier;
};

struct SpawnerMobParams
{
  int MobParamIdx;
  float Probability;
  float HealthMultiplier;
  float DamageMultiplier;
  float SpeedMultiplier;
  int MaxCanSpawnOrUnlimited;
  int MaxCanAliveAtOnce;
  int CooldownTicks;
  char StarsMask;
  char MobBehavior;
};

struct SpawnerRuntimeState
{
  float ClosestPlayerDistSqr;
  int PlayerIsNear;
  int NumTotalSpawned;
  int NumTotalAlive;
  int NumTotalKilled;
  u32 Cooldown[SPAWNER_MAX_MOB_TYPES];
  int NumSpawned[SPAWNER_MAX_MOB_TYPES];
  int NumAlive[SPAWNER_MAX_MOB_TYPES];
  int NumKilled[SPAWNER_MAX_MOB_TYPES];
};

struct SpawnerEmitConfig
{
  float YawRandomMin;
  float YawRandomMax;
  int YawFaceCuboidIdx;
  char InvertRotation;
};

struct SpawnerPVar
{
  int Init;
  char DefaultState;
  char Log;
  int SpawnCuboidIds[SPAWNER_MAX_SPAWN_CUBOIDS];
  int HabitableCuboidIds[SPAWNER_MAX_HABITABLE_CUBOIDS];
  int AggroCuboidIds[SPAWNER_MAX_AGGRO_CUBOIDS];
  int RoamableCuboidIds[SPAWNER_MAX_ROAMABLE_CUBOIDS];
  int PathGraphIdx;
  float DespawnRadius;
  float SelfDespawnRadius;
  struct SpawnerEmitConfig Emission;
  struct SpawnerSpawnConfig Config[RAIDS_DIFFICULTY_COUNT];
  struct SpawnerMobParams SpawnableMobParam[SPAWNER_MAX_MOB_TYPES];
  struct SpawnerRuntimeState State;
  enum SpawnerPartyScalingMode PartyScalingMode;
  struct RaidsPartyScaling PartyScaling;
};

typedef char SpawnerSelfDespawnRadiusOffsetCheck[offsetof(struct SpawnerPVar, SelfDespawnRadius) == 80 ? 1 : -1];
typedef char SpawnerSpawnConfigSizeCheck[sizeof(struct SpawnerSpawnConfig) == 20 ? 1 : -1];
typedef char SpawnerMobParamsOffsetCheck[offsetof(struct SpawnerPVar, SpawnableMobParam) == 200 ? 1 : -1];
typedef char SpawnerPartyScalingOffsetCheck[offsetof(struct SpawnerPVar, PartyScalingMode) == 636 ? 1 : -1];
typedef char SpawnerPVarSizeCheck[sizeof(struct SpawnerPVar) == 668 ? 1 : -1];

void spawnerBroadcastNewState(Moby* moby, enum SpawnerState state);
void spawnerOnChildMobUpdate(Moby* moby, Moby* childMoby, u32 userdata);
void spawnerOnChildMobDestroyed(Moby* moby, Moby* childMoby, u32 userdata);
void spawnerOnChildMobSpawned(Moby* moby, Moby* childMoby, u32 userdata, int fromThisClient);
int spawnerOnChildIsTargetInAggroZone(Moby* moby, Moby* childMoby, u32 userdata, Moby* target);
int spawnerOnChildConsiderRoamTarget(Moby* moby, Moby* childMoby, u32 userdata, VECTOR targetPosition);
void spawnerOnChildGetRandomRoamTarget(Moby* moby, Moby* childMoby, VECTOR outPosition);
struct Guber* spawnerGetGuber(Moby* moby);
int spawnerHandleEvent(Moby* moby, GuberEvent* event);
void spawnerStart(void);
void spawnerInit(void);
void spawnerCleanup(void);

#endif // RAIDS_SPAWNER_H
