#ifndef RAIDS_INTEROP_H
#define RAIDS_INTEROP_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <stddef.h>
#include <tamtypes.h>
#include <libdl/player.h>
#include <libdl/guber.h>

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
enum RaidsProgressionReward
{
  RAIDS_PROGRESSION_HERO_XP = 0,
  RAIDS_PROGRESSION_DREAD_POINTS = 1,
  RAIDS_PROGRESSION_BOLTS_EARNED = 2,
  RAIDS_PROGRESSION_BOLTS_SPENT = 3,
  RAIDS_PROGRESSION_UPGRADE_SUCCESS = 4,
  RAIDS_PROGRESSION_UPGRADE_FAILED = 5,
};

struct MobSpawnEventArgs;
struct MobCreateArgs;
struct MobDamageEventArgs;
enum MobDamageSource;

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct RaidsPlayerStats
{
  float Speed;
  float MaxHealth;
};

// local calculation only; damage is quantized once when the event is sent
struct RaidsPlayerDamageContext
{
  Player* Attacker;
  Moby* Source;
  Moby* Target;
  int WeaponId;
  int DamageSource; // enum MobDamageSource
  float Damage;
  float CritChance;
  float CritMultiplier;
  int IsCritical;
  u32 DamageFlags;
};

//--------------------------------------------------------------------------
// callback typedefs
//--------------------------------------------------------------------------
typedef void (*ModePushDamageBubble_func)(VECTOR position, float randomRadius, float damage, int isLocal, int team, float popScale, char suffix);
typedef long (*ModeGetAmmoRefillCost_func)(Player* player);
typedef void (*ModeBeginWorldHop_func)(char* mapFilename, int difficulty, int cost, int delayMs);
typedef void (*ModePopulateSpawnArgs_func)(struct MobSpawnEventArgs* output, struct MobCreateArgs* args);
typedef void (*ModeRegisterNpc_func)(Moby* moby);
typedef int (*ModeOnGuberEvent_func)(Moby* moby, GuberEvent* event);
typedef struct Guber* (*ModeOnGetGuber_func)(Moby* moby);
typedef int (*ModeTryCreateMob_func)(struct MobCreateArgs* args);
typedef void (*ModeRequestLoot_func)(int gadgetId);
typedef void (*ModeOnMissionComplete_func)(int cuboidIdx);
typedef void (*ModeOnMissionFail_func)(void);
typedef void (*ModeProcessPlayerDamage_func)(Moby* target, Moby* source, float* damage, u32* damageFlags);
typedef void (*ModeDrawHud_func)(void);
typedef void (*ModeProgressionReward_func)(int kind, u64 amount);
typedef void (*ModeProgressionContracts_func)(u32 completed);

typedef int (*MapOnMobCreate_func)(struct MobCreateArgs* args);
typedef void (*MapOnMobSpawned_func)(Moby* moby, int spawnFromUID, int fromThisClient);
typedef void (*MapOnMobUpdate_func)(Moby* moby);
typedef void (*MapOnMobDamaged_func)(Moby* moby, struct MobDamageEventArgs* args);
typedef void (*MapOnMobKilled_func)(Moby* moby, int killedByPlayerId, enum MobDamageSource source);
typedef void (*MapOnMobDestroyed_func)(Moby* moby);
typedef void (*MapFrameTick_func)(void);
typedef void (*MapModifyPlayerStats_func)(Player* player, struct RaidsPlayerStats* stats);
typedef void (*MapOnPlayerUpdate_func)(Player* player);
typedef void (*MapOnPlayerDied_func)(Player* player);
typedef void (*MapOnPlayerRevived_func)(Player* player);
typedef void (*MapModifyPlayerCritChance_func)(struct RaidsPlayerDamageContext* context);
typedef void (*MapModifyPlayerCritDamage_func)(struct RaidsPlayerDamageContext* context);
typedef void (*MapFinalizePlayerDamage_func)(struct RaidsPlayerDamageContext* context);
typedef void (*MapMobAfterDamage_func)(Moby* moby, struct MobDamageEventArgs* args, float appliedDamage);
typedef void (*MapMobBlowCorn_func)(Moby* moby, int bangles);
typedef void (*MapOnTrackerDrawHud_func)(float x, float y);
typedef void (*MapSpawnBoltReward_func)(VECTOR position, u32 amount, int difficulty);
typedef void (*MapPayoutBoltRewardsForWorldHop_func)(void);
typedef void (*MapOnPlayerDamaged_func)(Player* player, float healthLost);
typedef void (*MapPushSnack_func)(char* string, int ticksAlive, int localPlayerIdx);

//--------------------------------------------------------------------------
// interop table
//--------------------------------------------------------------------------
struct RaidsInteropTable
{
  // mode: populated by the shared patch
  ModePushDamageBubble_func ModePushDamageBubbleFunc;
  ModeGetAmmoRefillCost_func ModeGetAmmoRefillCostFunc;
  ModeBeginWorldHop_func ModeBeginWorldHopFunc;
  ModePopulateSpawnArgs_func ModePopulateSpawnArgsFunc;
  ModeRegisterNpc_func ModeRegisterNpcFunc;
  ModeOnGuberEvent_func ModeOnGuberEventFunc;
  ModeOnGetGuber_func ModeOnGetGuberFunc;
  ModeTryCreateMob_func ModeTryCreateMobFunc;
  ModeRequestLoot_func ModeRequestLootFunc;
  ModeOnMissionComplete_func ModeOnMissionCompleteFunc;
  ModeOnMissionFail_func ModeOnMissionFailFunc;
  ModeProcessPlayerDamage_func ModeProcessPlayerDamageFunc;
  ModeDrawHud_func ModeDrawHudFunc;
  ModeProgressionReward_func ModeProgressionRewardFunc;
  ModeProgressionContracts_func ModeProgressionContractsFunc;

  // map: populated by the loaded map
  MapOnMobCreate_func OnMobCreateFunc;
  MapOnMobSpawned_func OnMobSpawnedFunc;
  MapOnMobUpdate_func OnMobUpdateFunc;
  MapOnMobDamaged_func OnMobDamagedFunc;
  MapOnMobKilled_func OnMobKilledFunc;
  MapOnMobDestroyed_func OnMobDestroyedFunc;
  MapFrameTick_func OnFrameTickFunc;
  MapModifyPlayerStats_func ModifyPlayerStatsFunc;
  MapOnPlayerUpdate_func OnPlayerUpdateFunc;
  MapOnPlayerDied_func OnPlayerDiedFunc;
  MapOnPlayerRevived_func OnPlayerRevivedFunc;
  MapModifyPlayerCritChance_func ModifyPlayerCritChanceFunc;
  MapModifyPlayerCritDamage_func ModifyPlayerCritDamageFunc;
  MapFinalizePlayerDamage_func FinalizePlayerDamageFunc;
  MapMobAfterDamage_func MobAfterDamageFunc;
  MapMobBlowCorn_func MobBlowCornFunc;
  MapOnTrackerDrawHud_func OnTrackerDrawHudFunc;
  MapSpawnBoltReward_func SpawnBoltRewardFunc;
  MapPayoutBoltRewardsForWorldHop_func PayoutBoltRewardsForWorldHopFunc;
  MapOnPlayerDamaged_func OnPlayerDamagedFunc;
  MapPushSnack_func PushSnackFunc;

  // reserved for future callbacks
  void* PlaceholderForFutureUseFuncs[15];
};

//--------------------------------------------------------------------------
// layout checks
//--------------------------------------------------------------------------
typedef char RaidsInteropPointerSizeCheck[sizeof(void*) == 4 ? 1 : -1];
typedef char RaidsInteropSizeCheck[sizeof(struct RaidsInteropTable) == 204 ? 1 : -1];
typedef char RaidsInteropMapOffsetCheck[offsetof(struct RaidsInteropTable, OnMobCreateFunc) == 60 ? 1 : -1];
typedef char RaidsInteropPlayerDamageOffsetCheck[offsetof(struct RaidsInteropTable, ModeProcessPlayerDamageFunc) == 44 ? 1 : -1];
typedef char RaidsInteropDrawHudOffsetCheck[offsetof(struct RaidsInteropTable, ModeDrawHudFunc) == 48 ? 1 : -1];
typedef char RaidsInteropMobBlowCornOffsetCheck[offsetof(struct RaidsInteropTable, MobBlowCornFunc) == 120 ? 1 : -1];
typedef char RaidsInteropTrackerHudOffsetCheck[offsetof(struct RaidsInteropTable, OnTrackerDrawHudFunc) == 124 ? 1 : -1];
typedef char RaidsInteropSpawnBoltRewardOffsetCheck[offsetof(struct RaidsInteropTable, SpawnBoltRewardFunc) == 128 ? 1 : -1];
typedef char RaidsInteropPayoutBoltRewardsOffsetCheck[offsetof(struct RaidsInteropTable, PayoutBoltRewardsForWorldHopFunc) == 132 ? 1 : -1];
typedef char RaidsInteropPlayerDamagedOffsetCheck[offsetof(struct RaidsInteropTable, OnPlayerDamagedFunc) == 136 ? 1 : -1];
typedef char RaidsInteropPushSnackOffsetCheck[offsetof(struct RaidsInteropTable, PushSnackFunc) == 140 ? 1 : -1];
typedef char RaidsInteropProgressionRewardOffsetCheck[offsetof(struct RaidsInteropTable, ModeProgressionRewardFunc) == 52 ? 1 : -1];
typedef char RaidsInteropProgressionContractsOffsetCheck[offsetof(struct RaidsInteropTable, ModeProgressionContractsFunc) == 56 ? 1 : -1];
typedef char RaidsInteropReservedOffsetCheck[offsetof(struct RaidsInteropTable, PlaceholderForFutureUseFuncs) == 144 ? 1 : -1];

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
void mapDrawHud(void);
void interopInit(void);
void interopCleanup(void);

#endif // RAIDS_INTEROP_H
