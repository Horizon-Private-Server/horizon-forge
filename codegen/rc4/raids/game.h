#ifndef RAIDS_GAME_H
#define RAIDS_GAME_H

#include <tamtypes.h>
#include <libdl/player.h>
#include <libdl/math3d.h>
#include "messageid.h"
#include "bank/bank.h"

#define MAP_CONFIG_MAGIC                      (0xDEADBEEF)

#define RAIDS_HUB_MAPFILENAME                 ("raids_hub")
#define RAIDS_MAX_EXDATA_SIZE                 (2048)

#define TPS																		(60)

#define NPC_MOBY_OCLASS                       (0x4006)
#define COUNTER_MOBY_OCLASS                   (0x400F)

#define GRAVITY_MAGNITUDE                     (15 * MATH_DT)

#define RAIDS_DAMAGE_FLAG_SLAG                (0x08000000)
#define RAIDS_DAMAGE_FLAG_SUPER_CRITICAL      (0x10000000)
#define RAIDS_DAMAGE_FLAG_CRITICAL            (0x20000000)
#define RAIDS_DAMAGE_FLAG_SHORT_FREEZE        (0x40000000)
#define RAIDS_DAMAGE_FLAG_FORCE_KNOCKBACK     (0x80000000)

#define RAIDS_DAMAGE_BUBBLE_CRIT_POP_SCALE       (0.125f)
#define RAIDS_DAMAGE_BUBBLE_SUPER_CRIT_POP_SCALE (0.25f)

#define MOBS_PLAY_SOUND_COOLDOWN              (10)
#define MOBS_PLAY_SOUND_COOLDOWN_MAX_SOUNDIDS (20)

#define MAX_MOBS_BASE													(10)
#define MAX_MOBS_ROUND_WEIGHT									(10)
#define MAX_MOBS_ALIVE											  (50)
#define MAX_MOBS_ALIVE_BUFFER									(10)
#define MAX_MOBS_ALIVE_REAL									  (MAX_MOBS_ALIVE - MAX_MOBS_ALIVE_BUFFER)

#define MOB_TARGET_DIST_IN_SIGHT_IGNORE_PATH 	(100)
#define MOB_MOVE_SKIP_TICKS                   (8)
#define MOB_MOVE_SKIP_TICKS_LOWPRIORITY       (16)
#define MOB_MAX_STUCK_COUNTER_FOR_NEW_PATH    (3)

#define MOB_SHORT_FREEZE_DURATION_TICKS       (60)
#define MOB_SHORT_FREEZE_SPEED_FACTOR         (0.15)

#define MOB_SPAWN_SEMI_NEAR_PLAYER_PROBABILITY 		(1)
#define MOB_SPAWN_NEAR_PLAYER_PROBABILITY 				(0.25)
#define MOB_SPAWN_AT_PLAYER_PROBABILITY 					(0.01)
#define MOB_SPAWN_NEAR_HEALTHBOX_PROBABILITY 			(0.1)

#define MOB_SPAWN_BURST_MIN_DELAY							(1 * 60)
#define MOB_SPAWN_BURST_MAX_DELAY							(10 * 60)
#define MOB_SPAWN_BURST_MIN										(3)
#define MOB_SPAWN_BURST_MAX										(10)
#define MOB_SPAWN_BURST_MAX_INC_PER_ROUND			(1)
#define MOB_SPAWN_BURST_MIN_INC_PER_ROUND			(0)

#define MOB_AUTO_DIRTY_COOLDOWN_TICKS			    (60 * 5)

#define MOB_BASE_SPEED											  (3)
#define MOB_JUMP_MOVE_SPEED                   (10)

#define MAX_MOB_AMMO_DROPS                    (10)
#define MOB_SPECIAL_MUTATION_PROBABILITY		  (0.005)
#define MOB_SPECIAL_MUTATION_BASE_COST			  (200)
#define MOB_SPECIAL_MUTATION_REL_COST			    (1.0)

#if PAYDAY
#define MOB_BASE_BOLTS											  (1000000)
#else
#define MOB_BASE_BOLTS											  (220)
#endif

#define MOB_POSTFX_ACID_COLOR                 (0x00008000)
#define MOB_POSTFX_FREEZE_COLOR               (0x00808000)
#define MOB_POSTFX_SLAG_COLOR                 (0x00800080)
#define MOB_POSTFX_FACTOR                     (0.9)
#define MOB_POSTFX_SLAG_NON_SLAG_DMG_MULT     (2.0f)
#define MOB_POSTFX_SLAG_DMG_MULT              (0.5f)
#define MOB_POSTFX_ACID_DUR_TICKS             (TPS * 5)
#define MOB_POSTFX_ACID_FREQ_TICKS            ((int)(TPS * 0.75))
#define MOB_POSTFX_ACID_DMG_PERC              (0.05)
#define MOB_POSTFX_FREEZE_DUR_TICKS           (TPS * 5)
#define MOB_POSTFX_FREEZE_FACTOR              (0.15)
#define MOB_POSTFX_NAPALM_DMG_PERC            (0.25)
#define MOB_POSTFX_MINIBOMB_DMG_PERC          (0.50)

#define JACKPOT_BOLTS													(50)
#define XP_ALPHAMOD_XP												(10)
#define NANOLEECH_HEALTH											(5)
#define NANOLEECH_CHANCE											(0.01)

#define LEVELUP_MAX_PROF_LEVEL                (98)
#define LEVELUP_MAX_PLAYER_LEVEL              (98)
#define LEVELUP_PLAYER_LINEAR_FACTOR          (100)
#define LEVELUP_PLAYER_STEP_FACTOR            (50)
#define LEVELUP_PLAYER_STEP_EVERY             (10)
#define LEVELUP_PLAYER_INCREMENT_AMOUNT       (25)
#define LEVELUP_CHALLENGE_INCREMENT_AMOUNT    (25)

#define PLAYER_BASE_REVIVE_TICKS					    (60 * TPS)
#define PLAYER_MIN_REVIVE_TICKS					      (10 * TPS)
#define PLAYER_REVIVE_COST_PER_REVIVE_TICKS		(10 * TPS)
#define PLAYER_TIME_TO_REVIVE_TICKS		        (5 * TPS)
#define PLAYER_REVIVE_MAX_DIST								(2.5)
#define PLAYER_REVIVE_COOLDOWN_TICKS					(120)
#define PLAYER_KNOCKBACK_BASE_POWER						(3.0)
#define PLAYER_KNOCKBACK_BASE_TICKS						(10)
#define PLAYER_COLL_RADIUS          					(0.5)

#define PLAYER_LEVEL_HEALTH_FACTOR            (10)
#define PLAYER_LEVEL_DAMAGE_FACTOR            (0.04)
#define PLAYER_LEVEL_WRENCH_DAMAGE            (10)

#define DAMAGE_BUBBLE_MAX_COUNT               (16)

#define MAX_MOB_SPAWN_PARAMS                  (16)
#define MAX_MOB_COMPLEXITY_DRAWN              (7500)
#define MAX_MOB_COMPLEXITY_DRAWN_DZO          (MAX_MOB_COMPLEXITY_DRAWN * 1)
#define MOB_COMPLEXITY_SKIN_FACTOR            (500)
#define MAX_MOB_COMPLEXITY_MIN                (1000)
#define MOB_COMPLEXITY_LOD_FACTOR             (500)
#define MOB_MAX_FLINCH_PROBABILITY            (0.25)

#define GAME_DEFAULT_AMMO_DROP_CHANCE         (0.03f)
#define GAME_DEFAULT_LOOT_DROP_CHANCE         (0.005)

enum GameNetMessage
{
	CUSTOM_MSG_MOB_UNRELIABLE_MSG = CUSTOM_MSG_ID_GAME_MODE_START,
  CUSTOM_MSG_BEGIN_WORLD_HOP,
  CUSTOM_MSG_WORLD_HOP_MISSING_MAP,
  CUSTOM_MSG_SET_PLAYER_EQUIPPED_INVENTORY,
  CUSTOM_MSG_SET_PLAYER_ACCOUNT,
  CUSTOM_MSG_SET_MISSION_FAILED,
  CUSTOM_MSG_USE_LIFE,
  CUSTOM_MSG_SET_PLAYER_EQUIPPED_CLASS_PROGRESS,
  CUSTOM_MSG_WALLWALK_STATE,
  CUSTOM_MSG_SKILL_POWERUP_STATE,
  CUSTOM_MSG_PARTY_MEMBER,
  CUSTOM_MSG_ANNOUNCER_EXCHANGE,
  CUSTOM_MSG_SET_TEMPORARY_CLASS_SKILLS,
  CUSTOM_MSG_SKILL_SHIELD_FX,
};

enum RaidsCustomMenus
{
  RAIDS_CUSTOM_MENU_NONE = 0,
  RAIDS_CUSTOM_MENU_INVENTORY,
  RAIDS_CUSTOM_MENU_LEVELSELECT,
  RAIDS_CUSTOM_MENU_STORE,
  RAIDS_CUSTOM_MENU_SKILLS,
  RAIDS_CUSTOM_MENU_UPGRADE,
  RAIDS_CUSTOM_MENU_CONTRACTS,
  RAIDS_CUSTOM_MENU_WELCOME,
  RAIDS_CUSTOM_MENU_DEBUG,
  RAIDS_CUSTOM_MENU_SETTINGS,
  RAIDS_CUSTOM_MENU_TITLES,
  RAIDS_CUSTOM_MENU_RESERVED_FOR_MAP = 100,
};

enum RaidsDifficultys
{
  RAIDS_DIFFICULTY_1STAR = 0,
  RAIDS_DIFFICULTY_2STAR,
  RAIDS_DIFFICULTY_3STAR,
  RAIDS_DIFFICULTY_4STAR,
  RAIDS_DIFFICULTY_5STAR,
  RAIDS_DIFFICULTY_COUNT
};

enum RaidsMissionStatus
{
  RAIDS_MISSION_ACTIVE = 0,
  RAIDS_MISSION_FAILED = 1,
  RAIDS_MISSION_COMPLETED = 2,
};

enum RaidsMissionTypes
{
  RAIDS_MISSION_HUB = 0,
  RAIDS_MISSION_OPEN_WORLD = 1,
  RAIDS_MISSION_RAID = 2,
  RAIDS_MISSION_MINIGAME = 3,
};

enum MobDamageSource
{
  MOB_DAMAGE_SOURCE_UNKNOWN = 0,
  MOB_DAMAGE_SOURCE_WRENCH,
  MOB_DAMAGE_SOURCE_DUAL_VIPERS,
  MOB_DAMAGE_SOURCE_MAGMA_CANNON,
  MOB_DAMAGE_SOURCE_ARBITER,
  MOB_DAMAGE_SOURCE_FUSION_RIFLE,
  MOB_DAMAGE_SOURCE_MINE_LAUNCHER,
  MOB_DAMAGE_SOURCE_B6_OBLITERATOR,
  MOB_DAMAGE_SOURCE_SCORPION_FLAIL,
  MOB_DAMAGE_SOURCE_HOLOSHIELD,
  MOB_DAMAGE_SOURCE_PUMA,
  MOB_DAMAGE_SOURCE_HOVERBIKE,
  MOB_DAMAGE_SOURCE_LANDSTALKER,
  MOB_DAMAGE_SOURCE_HOVERSHIP,
  MOB_DAMAGE_SOURCE_COUNT
};

#include "interop.h"

struct RaidsBankMapStats;
struct MobConfig;

struct RaidsPlayerState
{
  u32 Bolts;
	int Level;
	int Kills;
	int Deaths;
};

struct RaidsPlayer
{
	float MinSqrDistFromMob;
	float MaxSqrDistFromMob;
  float LastHealth;
	struct RaidsPlayerState State;
  RaidsPlayerEquippedInventory_t Inventory;
  int TicksSinceHealthChanged;
  u16 RevivingPlayerTicks;
	u8 ActionCooldownTicks;
	u8 MessageCooldownTicks;
	char IsLocal;
	char IsDead;
	char IsDoublePoints;
	char IsDoubleXP;
  char LastEquipslots[3];
	char HealthBarStrBuf[8];
  RaidsPlayerClassProgress_t EquippedClassProgress;
  u64 EquippedClassXp;
};

struct RaidsMobStats
{
	int MobsDrawnCurrent;
	int MobsDrawnLast;
	int MobsDrawGameTime;
  int TotalSpawning;
  int TotalAlive;
  int TotalSpawned;
  int NumSpawnedThisRound[MAX_MOB_SPAWN_PARAMS];
  u8 NumAlive[MAX_MOB_SPAWN_PARAMS];
};

enum RaidsUserSettingsFlags
{
  RAIDS_USER_SETTINGS_AMMO_DROP_POPUPS = 0x01,
  RAIDS_USER_SETTINGS_CONTRACT_PROGRESS_BARS = 0x02,
  RAIDS_USER_SETTINGS_KILL_XP_POPUPS = 0x04,
  RAIDS_USER_SETTINGS_ANNOUNCER_COMMENTARY_DISABLED = 0x08,
  RAIDS_USER_SETTINGS_FAST_DIALOGUE = 0x10,
  RAIDS_USER_SETTINGS_BOLT_MOBYS_DISABLED = 0x20,
};

typedef struct RaidsUserSettings
{
  u8 MapLod;
  u8 MobLod;
  u8 Flags;
} RaidsUserSettings_t;

typedef char RaidsUserSettingsSizeCheck[sizeof(RaidsUserSettings_t) == 3 ? 1 : -1];

struct RaidsHubState
{
  char HasShownWelcomePopup;
};

struct RaidsInventoryMenuState
{
  int HasState;
  int SelectedIdx;
  int FilterIdx;
  int PageIdx;
  int SortIdx;
};

struct RaidsContractsMenuState
{
  char MapFilename[64];
  int Difficulty;
};

typedef char RaidsContractsMenuStateSizeCheck[sizeof(struct RaidsContractsMenuState) == 68 ? 1 : -1];

struct RaidsState
{
	int InitializedTime;
  int MapBaseComplexity;
  RaidsUserSettings_t* Settings; // patch-owned buffer, updated by map code
  struct RaidsMobStats MobStats;
  Moby** AllMobsSorted;
  int AllMobsSortedCount;
	struct RaidsPlayer PlayerStates[GAME_MAX_PLAYERS];
  struct RaidsHubState Hub;
  struct RaidsInventoryMenuState InventoryMenu;
  struct RaidsContractsMenuState ContractsMenu;
  int ClientsReady;
	int MenuOpen;
  int OnHubWorld;
	struct RaidsPlayer* LocalPlayerState;
	int GameOver;
  int MissionType;
  int MissionStatus;
  int MissionStartTime;
  int MissionCompleteTime;
  int LivesLeft;
	int WinningTeam;
	int ActivePlayerCount;
	int AlivePlayerCount;
  int TicksWithNoLivingPlayers;
	int IsHost;
  float AmmoDropChance;
  float AmmoRefillCostMultiplier;
  int DifficultyStars;
  int DesiredMusicTrack;
  int PendingWorldHopAtTime;
  int PendingWorldHopDifficultyStars;
  CustomMapDef_t* PendingWorldHopMapDef;
  CustomMapDef_t* CurrentMapDef;
  struct RaidsBankMapStats CurrentMapStats;
  int MissionPartySize;
	char NumTeams;
  char DesiredMusicTrackSkipTransition;
  char DesiredMusicTrackForce;
  char DesiredMusicTrackLoop;
  u8 ContractsRefreshed; // session state survives world hops
};

struct RaidsMapData
{
  int AllKills[GAME_MAX_PLAYERS][MOB_DAMAGE_SOURCE_COUNT-1][MAX_MOB_SPAWN_PARAMS];
};

struct RaidsPartyScaling
{
  float Ramp;
  float Count;
  float Rate;
  float AliveLimit;
  float Health;
  float Damage;
  float Speed;
};

struct RaidsMapConfig
{
  u32 Magic;
  int ClientsReady;
  struct RaidsState* State;
  struct MobSpawnParams* MobSpawnParams;
  int MobSpawnParamsCount;
  int* TrackWhitelist;
  int TrackWhitelistCount;
  int TrackWhitelistEnabled;
  struct BankVTable* BankVTable;
  struct RaidsMapData* MapData;
  int ClassXpRewards[RAIDS_DIFFICULTY_COUNT];
  float MobBoltsMultiplier;
  float MobXpMultiplier;

  struct RaidsPartyScaling PartyScaling;
  struct RaidsInteropTable Functions;
};

struct RaidsDifficultyZone
{
  int CuboidIdx;
  int Difficulty;
  char Name[32];
  int ShowEntryOverlay;
};

struct RaidsCustomMapExtraData
{
  int RaidsVersion;
  int MissionType;
  int MinPlayerLevel;
  int CollectiblesCount;
  int ChallengesCount;
  int Cost[5];
  char Author[32];
  char Description[256];
  u16 ContractRulesOffset;
  u16 ContractRulesCount;
  u16 StatsOffset;
  u16 StatsCount;
  char* Challenges[0]; // array of char* tuples, for challenge name & description
};

typedef char RaidsExtraDataSizeCheck[sizeof(struct RaidsCustomMapExtraData) == 336 ? 1 : -1];

struct RaidsGameData
{
	u32 Version;
	u64 Points[GAME_MAX_PLAYERS];
	int Kills[GAME_MAX_PLAYERS];
	int Deaths[GAME_MAX_PLAYERS];
};

struct Guber* getGuber(Moby* moby);
int handleEvent(Moby* moby, GuberEvent* event);

extern struct RaidsDifficultyZone mapDifficultyZones[];
extern int mapDifficultyZonesCount;

#endif // RAIDS_GAME_H
