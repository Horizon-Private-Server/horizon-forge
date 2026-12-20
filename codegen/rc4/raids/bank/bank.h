#ifndef RAIDS_BANK_H
#define RAIDS_BANK_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <tamtypes.h>
#include <stddef.h>
#include <libdl/moby.h>
#include <libdl/math.h>
#include <libdl/time.h>
#include <libdl/player.h>
#include <libdl/math3d.h>
#include "classes/classes.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
// inventory
#define BANK_MAX_ITEMS                 (64)
#define BANK_UPDATE_SIZE               (16)

// weapon mods
#define WILL_O_WISP_DAMAGE_MULT (0.2)
#define WILL_O_WISP_RADIUS_MULT (3.0)

// classes
#define BANK_MAX_CLASSES               (RAIDS_MAX_CLASSES)
#define BANK_MAX_CLASS_SKILLS          (RAIDS_MAX_CLASS_SKILLS)

// titles
#define BANK_TITLE_CAPACITY (128)

// contracts
#define BANK_MAX_CONTRACTS (3)
#define RAIDS_CONTRACT_MAX_RULES (16)
#define RAIDS_CONTRACT_LIFETIME_SECONDS (21600)

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
// inventory
enum RaidsItemTypes
{
  RAIDS_ITEM_NONE = 0,
  RAIDS_ITEM_WEAPON,
  RAIDS_ITEM_MISC,
};

// misc items
enum RaidsMiscItemType
{
  RAIDS_MISC_ITEM_NONE = 0,
  RAIDS_MISC_ITEM_DOUBLE_XP,
  RAIDS_MISC_ITEM_SALVAGERS_SIGNAL,
  RAIDS_MISC_ITEM_FORTUNES_FAVOR,
};

// shared timer and owned-count indices; independent of inventory item ids
// append types to preserve saved expiry keys
enum RaidsConsumableType
{
  RAIDS_CONSUMABLE_SALVAGERS_SIGNAL = 0,
  RAIDS_CONSUMABLE_FORTUNES_FAVOR = 1,
  RAIDS_CONSUMABLE_DOUBLE_XP = 2,
  RAIDS_CONSUMABLE_COUNT,
};

// append titles to preserve saved ids
enum RaidsPlayerTitle
{
  RAIDS_PLAYER_TITLE_NONE = 0,
  RAIDS_PLAYER_TITLE_BAD_WITH_MONEY = 1,
  RAIDS_PLAYER_TITLE_WILL_KILL_FOR_BOLTS = 2,
  RAIDS_PLAYER_TITLE_SUNK_COST_ENTHUSIAST = 3,
  RAIDS_PLAYER_TITLE_CORPORATE_LIABILITY = 4,
  RAIDS_PLAYER_TITLE_LOOT_GOBLIN = 5,
  RAIDS_PLAYER_TITLE_LEGALLY_A_WEAPON = 6,
  RAIDS_PLAYER_TITLE_MEGACORP_MIDDLE_MANAGER = 7,
  RAIDS_PLAYER_TITLE_WALKING_TAX_WRITE_OFF = 8,
  RAIDS_PLAYER_TITLE_TRUST_FUND_BABY = 9,
  RAIDS_PLAYER_TITLE_MORALLY_BANKRUPT = 10,
  RAIDS_PLAYER_TITLE_FINANCIALLY_UNSUPERVISED = 11,
  RAIDS_PLAYER_TITLE_SECRET_AGENT_CLANK = 12,
  RAIDS_PLAYER_TITLE_OOH_SHINY = 13,
  RAIDS_PLAYER_TITLE_TOO_MUCH_FREE_TIME = 14,
  RAIDS_PLAYER_TITLE_KING_LEVIATHAN_COMPLETIONIST = 15,
  RAIDS_PLAYER_TITLE_KING_LEVIATHAN_EXTERMINATOR = 16,
  RAIDS_PLAYER_TITLE_WARRANTY_VOIDER = 17,
  RAIDS_PLAYER_TITLE_UNLICENSED_ENGINEER = 18,
  RAIDS_PLAYER_TITLE_SKILL_ISSUE = 19,
  RAIDS_PLAYER_TITLE_MATERIAL_GIRL = 20,
  RAIDS_PLAYER_TITLE_COMPULSIVE_HOARDER = 21,
  RAIDS_PLAYER_TITLE_RNGS_FAVORITE_CHILD = 22,
  RAIDS_PLAYER_TITLE_THE_CHOSEN_ONE = 23,
  RAIDS_PLAYER_TITLE_BUILT_DIFFERENT = 24,
  RAIDS_PLAYER_TITLE_NO_LIFER = 25,
  RAIDS_PLAYER_TITLE_CHRONICALLY_ONLINE = 26,
  RAIDS_PLAYER_TITLE_GRASS_AVOIDER = 27,
  RAIDS_PLAYER_TITLE_CERTIFIED_BUTTON_MASHER = 28,
  RAIDS_PLAYER_TITLE_PROFESSIONALLY_UNQUALIFIED = 29,
  RAIDS_PLAYER_TITLE_PROBABLY_A_BOT = 30,
  RAIDS_PLAYER_TITLE_PUBLIC_NUISANCE = 31,
  RAIDS_PLAYER_TITLE_INSURANCE_NIGHTMARE = 32,
  RAIDS_PLAYER_TITLE_UNSUPERVISED_ADULT = 33,
  RAIDS_PLAYER_TITLE_COURTNEY_GEARS_NUMBER_ONE_FAN = 34,
  RAIDS_PLAYER_TITLE_CLANK_APOLOGIST = 35,
  RAIDS_PLAYER_TITLE_QWARKS_DEFENSE_ATTORNEY = 36,
  RAIDS_PLAYER_TITLE_AI_SLOP = 37,
  RAIDS_PLAYER_TITLE_DEFINITELY_HUMAN = 38,
  RAIDS_PLAYER_TITLE_DUCT_TAPE_ENGINEER = 39,
  RAIDS_PLAYER_TITLE_CERTIFIED_FIRE_HAZARD = 40,
  RAIDS_PLAYER_TITLE_WALKING_RECALL = 41,
  RAIDS_PLAYER_TITLE_UNINSURABLE = 42,
  RAIDS_PLAYER_TITLE_WARRANTY_CRIMINAL = 43,
  RAIDS_PLAYER_TITLE_FAILED_SUCCESSFULLY = 44,
  RAIDS_PLAYER_TITLE_TAX_EVADER = 45,
  RAIDS_PLAYER_TITLE_SLEEP_DEPRIVED = 46,
  RAIDS_PLAYER_TITLE_PART_TIME_HUMAN = 47,
  RAIDS_PLAYER_TITLE_COMMUNITY_PROBLEM = 48,
  RAIDS_PLAYER_TITLE_DISCOUNT_LOMBAX = 49,
  RAIDS_PLAYER_TITLE_DISPOSABLE_TALENT = 50,
  RAIDS_PLAYER_TITLE_SPONSORS_REGRET = 51,
  RAIDS_PLAYER_TITLE_RATINGS_LIABILITY = 52,
  RAIDS_PLAYER_TITLE_BARELY_SENTIENT = 53,
  RAIDS_PLAYER_TITLE_FACTORY_DEFECT = 54,
  RAIDS_PLAYER_TITLE_PREVIOUSLY_BANNED = 55,
  RAIDS_PLAYER_TITLE_THREE_BOLTS_IN_A_TRENCHCOAT = 56,
  RAIDS_PLAYER_TITLE_CATACROM_COMPLETIONIST = 57,
  RAIDS_PLAYER_TITLE_RNGESUS = 58,
  RAIDS_PLAYER_TITLE_NVIDIA_SHAREHOLDER = 59,
  RAIDS_PLAYER_TITLE_CIRCULAR_FINANCER = 60,
  RAIDS_PLAYER_TITLE_GRAVEYARD_BULLY = 61,
  RAIDS_PLAYER_TITLE_UNDERTAKER = 62,
  RAIDS_PLAYER_TITLE_COUNT
};

typedef char RaidsTitleMaskSizeCheck[RAIDS_PLAYER_TITLE_COUNT <= BANK_TITLE_CAPACITY ? 1 : -1];

enum RaidsItemRarity
{
  RAIDS_ITEM_RARITY_COMMON = 0,
  RAIDS_ITEM_RARITY_UNCOMMON,
  RAIDS_ITEM_RARITY_RARE,
  RAIDS_ITEM_RARITY_LEGENDARY,
  RAIDS_ITEM_RARITY_MYTHIC,
  RAIDS_ITEM_RARITY_COUNT,
};

enum RaidsInventoryItemNotify
{
  RAIDS_ITEM_NOTIFY_NONE = 0,
  RAIDS_ITEM_NOTIFY_NEW,
  RAIDS_ITEM_NOTIFY_FAV,
};

enum RaidsItemUpdateAction
{
  RAIDS_ITEM_UPDATE_NONE = 0,
  RAIDS_ITEM_UPDATE_SELL,
  RAIDS_ITEM_UPDATE_SET_NOTIFY,
  RAIDS_ITEM_UPDATE_EQUIP,
  RAIDS_ITEM_UPDATE_UNEQUIP,
  RAIDS_ITEM_UPDATE_UPGRADE,
  RAIDS_ITEM_UPDATE_DESTROY,
  RAIDS_ITEM_UPDATE_CONSUME_MATERIAL,
  RAIDS_ITEM_UPDATE_UPGRADE_FAILED,
};

// weapons
enum RaidsGadgetPaintSpecialMask
{
  RAIDS_GADGET_PAINTSPECIAL_NONE = 0,
  RAIDS_GADGET_PAINTSPECIAL_GLOW = 0x01,
  RAIDS_GADGET_PAINTSPECIAL_ADDITIVE = 0x02,
};

enum RaidsWeaponModType
{
  RAIDS_WEAPON_MOD_NONE = 0,
  RAIDS_WEAPON_MOD_NAPALM,
  RAIDS_WEAPON_MOD_TIME_BOMB,
  RAIDS_WEAPON_MOD_FREEZE,
  RAIDS_WEAPON_MOD_MINI_BOMB,
  RAIDS_WEAPON_MOD_MORPH,
  RAIDS_WEAPON_MOD_BRAINWASH,
  RAIDS_WEAPON_MOD_ACID,
  RAIDS_WEAPON_MOD_SHOCK,
  RAIDS_WEAPON_MOD_WILL_O_WISP,
  RAIDS_WEAPON_MOD_LIGHTFOOT,
  RAIDS_WEAPON_MOD_SLAG,
  RAIDS_WEAPON_MOD_COUNT
};

// contracts
enum RaidsContractType
{
  RAIDS_CONTRACT_KILL = 0,
  RAIDS_CONTRACT_CLEAR = 1,
  RAIDS_CONTRACT_TASK = 2,
};

enum RaidsContractFlags
{
  RAIDS_CONTRACT_COMPLETE = 0x01,
  RAIDS_CONTRACT_EXPIRED = 0x02,
  RAIDS_CONTRACT_CLAIMABLE = 0x04,
  RAIDS_CONTRACT_CLAIMED = 0x08,
  RAIDS_CONTRACT_SPEED_BONUS = 0x10,
  RAIDS_CONTRACT_TASK_STARTED = 0x20,
};

enum RaidsContractRequestFlags
{
  RAIDS_CONTRACT_REQUEST_PENDING = 0x02,
};

enum RaidsContractAction
{
  RAIDS_CONTRACT_ACTION_REROLL = 0,
  RAIDS_CONTRACT_ACTION_CLAIM = 1,
  RAIDS_CONTRACT_ACTION_DISMISS_EXPIRED = 3,
  RAIDS_CONTRACT_ACTION_CLAIM_PARTY_REWARDS = 4,
  RAIDS_CONTRACT_ACTION_PROCESS_ALL = 5,
  RAIDS_CONTRACT_ACTION_GET_STATUS = 6,
  RAIDS_CONTRACT_ACTION_REFRESH_EXPIRED = 7,
};

enum RaidsContractResult
{
  RAIDS_CONTRACT_RESULT_SUCCESS = 1,
  RAIDS_CONTRACT_RESULT_STATUS = 3,
  RAIDS_CONTRACT_RESULT_CLAIMED = 4,
  RAIDS_CONTRACT_RESULT_REFRESHED = 8,
};

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
// inventory
typedef struct RaidsInventoryItem
{
  char Type;
  char Notify;
  u8 Quality; // determines rarity + values on probability curve
  u32 Price;
  u32 Uid;

  union {
    struct {
      int Damage; // damage
      u8 GadgetId;
      u8 Paint : 4; // 0=none, 1=blue, etc (teams)
      u8 PaintSpecialMask : 4; // RaidsGadgetPaintSpecialMask
      u8 Proficiency; // what proficiency the item was created at (v1-v99)
      u8 CritChance; // 0-255 (0-100%) chance crit
      u8 ModType; // RaidsWeaponModType
      u8 ModQuality; // 0-255
      u8 AlphaModCounts[ALPHA_MOD_COUNT-1];
      u16 Upgrades;
    } WeaponData;

    struct {
      u32 Type; // RaidsMiscItemType
      u32 Count;
    } MiscData;
  };
} RaidsInventoryItem_t;

typedef char RaidsInventoryItemSizeCheck[sizeof(RaidsInventoryItem_t) == 32 ? 1 : -1];
typedef char RaidsInventoryWeaponDataOffsetCheck[offsetof(RaidsInventoryItem_t, WeaponData) == 12 ? 1 : -1];
typedef char RaidsInventoryUpgradesOffsetCheck[offsetof(RaidsInventoryItem_t, WeaponData.Upgrades) == 30 ? 1 : -1];
typedef char RaidsInventoryMiscDataOffsetCheck[offsetof(RaidsInventoryItem_t, MiscData) == 12 ? 1 : -1];

typedef struct RaidsPlayerInventoryPage
{
  RaidsInventoryItem_t Items[BANK_MAX_ITEMS];
  u32 Total;
  u16 TotalByFilter[9];
  u16 FilterHasNewMask;
  int RefreshLocalInventory;
  int Filter;
  int Page;
  int Sort;
  int HasFlag;
  long LastRequestTime;
} RaidsPlayerInventoryPage_t;

typedef struct RaidsPlayerEquippedInventory
{
  RaidsInventoryItem_t Items[WEAPON_SLOT_COUNT-1];
  int RefreshLocalInventory;
} RaidsPlayerEquippedInventory_t;

typedef char RaidsEquippedInventorySizeCheck[sizeof(RaidsPlayerEquippedInventory_t) == 260 ? 1 : -1];
typedef char RaidsEquippedInventoryRefreshOffsetCheck[offsetof(RaidsPlayerEquippedInventory_t, RefreshLocalInventory) == 256 ? 1 : -1];

struct RaidsGetBankRequest
{
  u32 DestAddress;
  u32 DestHasFlagAddress;
  u32 DestTimeFlagAddress;
  int Filter;
  int Page;
};

struct RaidsGetBankInventoryRequest
{
  u32 DestAddress;
  u32 DestHasFlagAddress;
  u32 DestTimeFlagAddress;
  int Filter;
  int Page;
  int Sort;
};

struct RaidsUpdateBankInventoryItemRequest
{
  RaidsInventoryItem_t Item;
  u32 RequestId;
  char Action;
};

typedef char RaidsInventoryUpdateLayoutCheck[sizeof(struct RaidsUpdateBankInventoryItemRequest) == 40 && offsetof(struct RaidsUpdateBankInventoryItemRequest, RequestId) == 32 && offsetof(struct RaidsUpdateBankInventoryItemRequest, Action) == 36 ? 1 : -1];

struct RaidsUpdateBankInventoryRequest
{
  int Index;
  int Count;
  RaidsInventoryItem_t Items[BANK_UPDATE_SIZE];
  char EquippedWeaponIdxs[WEAPON_SLOT_COUNT-1];
};

struct RaidsBankSetPlayerEquippedInventoryMsg
{
  int ClientId;
  RaidsPlayerEquippedInventory_t EquippedInventory;
};

// account progression
typedef struct RaidsPlayerAccount
{
  u128 OwnedTitles;
  u64 Experience;
  u64 ClassXp[BANK_MAX_CLASSES];
  double WeaponExperience;
  u64 Dreadpoints;
  u32 Bolts;
  int EquippedClass;
  u32 EquippedTitle;
} RaidsPlayerAccount_t;

struct RaidsGetBankAccountRequest
{
  u32 DestAddress;
  u32 DestHasFlagAddress;
  u32 DestTimeFlagAddress;
  u32 AccountSize;
};

struct RaidsBankSetPlayerAccountMsg
{
  int ClientId;
  int Level;
  u32 Bolts;
};

typedef char RaidsAccountSizeCheck[sizeof(RaidsPlayerAccount_t) == 96 ? 1 : -1];
typedef char RaidsAccountTitlesOffsetCheck[offsetof(RaidsPlayerAccount_t, OwnedTitles) == 0 && offsetof(RaidsPlayerAccount_t, EquippedTitle) == 88 ? 1 : -1];
typedef char RaidsAccountProgressOffsetCheck[offsetof(RaidsPlayerAccount_t, Experience) == 16 && offsetof(RaidsPlayerAccount_t, ClassXp) == 24 && offsetof(RaidsPlayerAccount_t, WeaponExperience) == 64 && offsetof(RaidsPlayerAccount_t, Dreadpoints) == 72 && offsetof(RaidsPlayerAccount_t, Bolts) == 80 && offsetof(RaidsPlayerAccount_t, EquippedClass) == 84 ? 1 : -1];

// classes
typedef struct RaidsPlayerClassProgress
{
  int ClassType;
  u8 PurchasedCellsMask[RAIDS_CLASS_GRID_BYTES];
} RaidsPlayerClassProgress_t;

typedef char RaidsClassProgressLayoutCheck[sizeof(RaidsPlayerClassProgress_t) == 60 && offsetof(RaidsPlayerClassProgress_t, PurchasedCellsMask) == 4 ? 1 : -1];

struct RaidsGetEquippedClassRequest
{
  u32 DestAddress;
  u32 DestHasFlagAddress;
  u32 DestTimeFlagAddress;
};

struct RaidsGetClassesRequest
{
  u32 DestAddress;
  u32 DestHasFlagAddress;
  u32 DestTimeFlagAddress;
  int Offset;
  int Count;
};

struct RaidsClassSkillRequest
{
  int ClassType;
  u16 CellIndex;
  u8 Purchased;
  u8 Reserved;
};

typedef char RaidsClassSkillRequestLayoutCheck[sizeof(struct RaidsClassSkillRequest) == 8 && offsetof(struct RaidsClassSkillRequest, CellIndex) == 4 && offsetof(struct RaidsClassSkillRequest, Purchased) == 6 ? 1 : -1];

struct RaidsResetClassSkillsRequest
{
  int ClassType;
};

typedef char RaidsResetClassSkillsRequestLayoutCheck[sizeof(struct RaidsResetClassSkillsRequest) == 4 ? 1 : -1];

struct RaidsBankSetPlayerEquippedClassMsg
{
  int ClientId;
  int AccountId;
  RaidsPlayerClassProgress_t EquippedClassProgress;
  u64 EquippedClassXp;
};

// contracts
typedef struct RaidsContractReward
{
  u32 Bolts;
  u32 PlayerXp;
  u32 WeaponXp;
  u32 ClassXp;
} RaidsContractReward_t;

typedef struct RaidsContractDifficulty
{
  u16 TargetTimeSeconds[5];
  u16 Reserved;
  RaidsContractReward_t TotalReward;
  float BonusRewardFactor;
} RaidsContractDifficulty_t;

// table records share this header, followed by their type's payload
struct RaidsContractRuleHeader
{
  u16 Type;
  u16 MobDefMask;
  char Name[32];
};

struct RaidsCountContractRule
{
  float XpMult;
  float BoltMult;
  float ClassXpMult;
  u16 MinCount;
  u16 MaxCount;
  u32 MinHeroLevel;
  u32 CountIncrement;
  float RewardRamp;
  float PartyHeroLevelRamp;
};

typedef struct RaidsContract
{
  u32 Uid;
  u32 OwnerAccountId;
  int RuleIndex;
  RaidsContractReward_t Reward;
  union {
    struct {
      u32 RequiredKills;
      u32 Kills;
    } Kill;

    struct {
      u32 TargetCount;
      u32 Count;
    } Task;

    struct {
      u32 CompletedTimeMs;
      u32 SpeedTargetMs;
      RaidsContractReward_t SpeedBonus;
      float BonusRewardFactor;
    } Completion;
  };
  u16 MobDefMask;
  u16 RemainingSeconds;
  u8 Type;
  u8 Flags;
  s8 CompletedDifficulty;
  s8 CompletedClassType;
  char Name[32];
} RaidsContract_t;

typedef struct RaidsContractPage
{
  u32 BoardId; // per-map id in owner's account, 0 if no board
  u32 OwnerAccountId;
  u32 Sequence; // host progress counter used to discard stale updates
  u32 RequestId; // echoed page request id used to discard stale responses
  u32 CompletedCount; // this player, independent of the displayed board owner
  u16 PendingCount; // total unclaimed rewards for this player across all maps
  u8 Difficulty;
  u8 Count;
  char MapFilename[64];
  char MapName[32];
  RaidsContract_t Contracts[BANK_MAX_CONTRACTS];
} RaidsContractPage_t;

struct RaidsGetContractsRequest
{
  u32 RequestId;
  u32 PartySize;
  u32 HostClientId;
  u16 PendingOffset;
  u8 Difficulty;
  u8 Flags;
  char MapFilename[64];
};

struct RaidsContractProgress
{
  u32 ContractUid;
  union {
    u32 Count;
    u32 CompletedTimeMs;
  };
  u8 Flags;
  s8 Difficulty;
  u8 PartySize;
  u8 Reserved;
};

struct RaidsUpdateContractStatsRequest
{
  u32 BoardId;
  u32 OwnerAccountId;
  u32 Sequence;
  u32 Count;
  u32 HostClientId;
  struct RaidsContractProgress Contracts[BANK_MAX_CONTRACTS];
};

struct RaidsContractProgressResponse
{
  struct RaidsUpdateContractStatsRequest Progress;
  u32 CompletedCount;
};

struct RaidsActionContractRequest
{
  u32 ContractUid;
  u32 OwnerAccountId;
  u32 RequestId;
  u32 Action;
  u32 HostClientId;
};

struct RaidsContractStatusResponse
{
  u32 RequestId;
  u32 ClaimableCount;
  u32 Result;
  u32 ExpiredCount;
  u32 CompletedCount;
};

typedef char RaidsContractStatusSizeCheck[sizeof(struct RaidsContractStatusResponse) == 20 ? 1 : -1];
typedef char RaidsContractRuleHeaderSizeCheck[sizeof(struct RaidsContractRuleHeader) == 36 ? 1 : -1];
typedef char RaidsCountContractRuleSizeCheck[sizeof(struct RaidsCountContractRule) == 32 ? 1 : -1];
typedef char RaidsContractRewardSizeCheck[sizeof(RaidsContractReward_t) == 16 ? 1 : -1];
typedef char RaidsContractDifficultySizeCheck[sizeof(RaidsContractDifficulty_t) == 32 ? 1 : -1];
typedef char RaidsContractSizeCheck[sizeof(RaidsContract_t) == 96 ? 1 : -1];
typedef char RaidsContractRuleIndexOffsetCheck[offsetof(RaidsContract_t, RuleIndex) == 8 && sizeof(((RaidsContract_t*)0)->RuleIndex) == 4 ? 1 : -1];
typedef char RaidsContractDataOffsetCheck[offsetof(RaidsContract_t, Kill) == 28 && offsetof(RaidsContract_t, Task) == 28 && offsetof(RaidsContract_t, Completion) == 28 ? 1 : -1];
typedef char RaidsContractNameOffsetCheck[offsetof(RaidsContract_t, Name) == 64 ? 1 : -1];
typedef char RaidsContractPageSizeCheck[sizeof(RaidsContractPage_t) == 408 ? 1 : -1];
typedef char RaidsContractPageCompletedCountOffsetCheck[offsetof(RaidsContractPage_t, CompletedCount) == 16 ? 1 : -1];
typedef char RaidsContractRequestSizeCheck[sizeof(struct RaidsGetContractsRequest) == 80 ? 1 : -1];
typedef char RaidsContractProgressEntrySizeCheck[sizeof(struct RaidsContractProgress) == 12 ? 1 : -1];
typedef char RaidsContractProgressDataOffsetCheck[offsetof(struct RaidsContractProgress, Count) == 4 && offsetof(struct RaidsContractProgress, CompletedTimeMs) == 4 ? 1 : -1];
typedef char RaidsContractProgressSizeCheck[sizeof(struct RaidsUpdateContractStatsRequest) == 56 ? 1 : -1];
typedef char RaidsContractProgressResponseSizeCheck[sizeof(struct RaidsContractProgressResponse) == 60 ? 1 : -1];
typedef char RaidsContractActionSizeCheck[sizeof(struct RaidsActionContractRequest) == 20 ? 1 : -1];

// map progression
struct RaidsBankMapStats
{
  int Invalid;
  int CollectiblesCount;
  u32 CollectiblesMask;
  int ChallengesCount;
  u32 ChallengesMask;
  float PercentageComplete;
  u32 BestTimeMsPerDifficulty[5];
  char MapFilename[64];
};

struct RaidsBankGetMapStatsRequest
{
  u32 ResponseAddress;
  int CollectiblesCount;
  int ChallengesCount;
  int MissionType;
  char MapFilename[64];
  char MapName[32];
};

struct RaidsBankSetMapStatsRequest
{
  int CollectiblesCount;
  u32 CollectiblesMask;
  int ChallengesCount;
  u32 ChallengesMask;
  char MapFilename[64];
};

// consumable effects
// remaining durations are snapshots of server-owned expiry deadlines
typedef struct RaidsPlayerConsumables
{
  u32 Revision;
  u32 RemainingMs[RAIDS_CONSUMABLE_COUNT];
} RaidsPlayerConsumables_t;

typedef char RaidsConsumablesSizeCheck[sizeof(RaidsPlayerConsumables_t) == (1 + RAIDS_CONSUMABLE_COUNT) * sizeof(u32) ? 1 : -1];

// local bank
typedef struct RaidsPlayerBank
{
  RaidsPlayerAccount_t Account;
  RaidsPlayerClassProgress_t EquippedClassProgress;
  RaidsPlayerEquippedInventory_t EquippedInventory;
  RaidsContractPage_t ContractPage;
  RaidsPlayerConsumables_t Consumables;
} RaidsPlayerBank_t;

//--------------------------------------------------------------------------
// bank vtable and function types
//--------------------------------------------------------------------------
// local bank
typedef RaidsPlayerBank_t* (*BankGetLocalBank_func)(void);

// inventory
typedef void (*BankGetItemName_func)(RaidsInventoryItem_t* item, char* buf, int bufSize);
typedef enum RaidsItemRarity (*BankGetRarityFromQuality_func)(int quality);
typedef void (*BankRequestInventoryFromServer_func)(RaidsPlayerInventoryPage_t* inventory, int filter, int page, int sort);
typedef void (*BankSendInventoryItemToServer_func)(RaidsInventoryItem_t* item, enum RaidsItemUpdateAction action);
typedef void (*BankRequestEquippedInventoryFromServer_func)(void);
typedef int (*BankGetHasEquippedInventory_func)(void);
typedef int (*BankHasPendingEquippedInventoryRequest_func)(void);

// weapons
typedef RaidsInventoryItem_t* (*BankGetEquippedWeaponFromGadgetBox_func)(GadgetBox* gbox, int gadgetId);
typedef enum RaidsItemRarity (*BankGetEquippedWeaponModRarity_func)(int playerId, int gadgetId, enum RaidsWeaponModType modType);
typedef double (*BankGetWeaponXP_func)(void);
typedef double (*BankAddWeaponXP_func)(double amt);

// account progression
typedef void (*BankRequestAccountFromServer_func)(void);
typedef void (*BankSendAccountToServer_func)(void);
typedef int (*BankHasPendingAccountAction_func)(void);
typedef int (*BankGetHasAccount_func)(void);
typedef int (*BankHasPendingAccountRequest_func)(void);
typedef u64 (*BankGetXP_func)(void);
typedef u64 (*BankAddXP_func)(u64 amt);
typedef int (*BankGetLevel_func)(void);
typedef u32 (*BankGetBolts_func)(void);
typedef u32 (*BankAddBolts_func)(u32 amt);
typedef int (*BankSpendBolts_func)(u32 amount);
typedef int (*BankReserveBolts_func)(u32 amount);
typedef int (*BankReturnReservedBolts_func)(u32 amount);

// classes
typedef RaidsPlayerClassProgress_t* (*BankGetPlayerEquippedClass_func)(int playerId);
typedef int (*BankGetPlayerClassSkillRank_func)(int playerId, enum RaidsClassSkillId skillId);
typedef float (*BankGetPlayerClassSkillMultiplier_func)(int playerId, enum RaidsClassSkillId skillId);
typedef int (*BankGetPlayerTemporaryClassSkillPoints_func)(int playerId, enum RaidsClassSkillId skillId);
typedef int (*BankSetPlayerTemporaryClassSkillPoints_func)(int playerId, enum RaidsClassSkillId skillId, int points);
typedef int (*BankAddPlayerTemporaryClassSkillPoints_func)(int playerId, enum RaidsClassSkillId skillId, int points);
typedef void (*BankResetPlayerTemporaryClassSkillPoints_func)(int playerId);
typedef void (*BankRequestEquippedClassProgressFromServer_func)(void);
typedef void (*BankRequestAllClassProgressFromServer_func)(void);
typedef int (*BankSpendClassSkillPoint_func)(int cellIndex);
typedef int (*BankResetClassSkills_func)(void);
typedef int (*BankGetHasEquippedClassProgress_func)(void);
typedef int (*BankHasPendingEquippedClassProgressRequest_func)(void);
typedef int (*BankGetHasAllClassProgress_func)(void);
typedef int (*BankHasPendingAllClassProgressRequest_func)(void);
typedef u64 (*BankGetClassXP_func)(int classType);
typedef u64 (*BankAddDreadpoints_func)(u64 amount, int classType);
typedef int (*BankGetClassLevel_func)(RaidsPlayerClassProgress_t* playerClass, u64 xp);
typedef const RaidsClassDef_t* (*BankGetClassDefinition_func)(int classType);
typedef char* (*BankGetClassName_func)(int classType, int level);

// contracts
typedef void (*BankRequestContractsFromServer_func)(void);
typedef void (*BankSendContractStatsToServer_func)(void);
typedef int (*BankGetHasContracts_func)(void);
typedef int (*BankHasPendingContractsRequest_func)(void);

// map progression
typedef void (*BankRequestMapStats_func)(char* mapFilename, char* mapName, struct RaidsBankMapStats* dest, int missionType);

// shared by map code and the patch runtime
struct BankVTable
{
  // bank, class and inventory access
  BankGetLocalBank_func GetLocalBank;
  BankGetPlayerEquippedClass_func GetPlayerEquippedClass;
  BankGetClassName_func GetClassName;
  BankGetPlayerClassSkillRank_func GetPlayerClassSkillRank;
  BankGetPlayerClassSkillMultiplier_func GetPlayerClassSkillMultiplier;
  BankGetPlayerTemporaryClassSkillPoints_func GetPlayerTemporaryClassSkillPoints;
  BankSetPlayerTemporaryClassSkillPoints_func SetPlayerTemporaryClassSkillPoints;
  BankAddPlayerTemporaryClassSkillPoints_func AddPlayerTemporaryClassSkillPoints;
  BankResetPlayerTemporaryClassSkillPoints_func ResetPlayerTemporaryClassSkillPoints;
  BankGetItemName_func GetItemName;
  BankGetRarityFromQuality_func GetRarityFromQuality;
  BankGetEquippedWeaponModRarity_func GetEquippedWeaponModRarity;
  BankGetEquippedWeaponFromGadgetBox_func GetEquippedWeaponFromGadgetBox;

  // server requests
  BankRequestInventoryFromServer_func RequestInventoryFromServer;
  BankSendInventoryItemToServer_func SendInventoryItemToServer;
  BankRequestEquippedInventoryFromServer_func RequestEquippedInventoryFromServer;
  BankRequestAccountFromServer_func RequestAccountFromServer;
  BankSendAccountToServer_func SendAccountToServer;
  BankRequestEquippedClassProgressFromServer_func RequestEquippedClassProgressFromServer;
  BankRequestAllClassProgressFromServer_func RequestAllClassProgressFromServer;
  BankSpendClassSkillPoint_func SpendClassSkillPoint;
  BankResetClassSkills_func ResetClassSkills;
  BankRequestContractsFromServer_func RequestContractsFromServer;
  BankSendContractStatsToServer_func SendContractStatsToServer;
  BankRequestMapStats_func RequestMapStats;

  // request state
  BankGetHasEquippedInventory_func GetHasEquippedInventory;
  BankHasPendingEquippedInventoryRequest_func HasPendingEquippedInventoryRequest;
  BankGetHasAccount_func GetHasAccount;
  BankHasPendingAccountRequest_func HasPendingAccountRequest;
  BankGetHasEquippedClassProgress_func GetHasEquippedClassProgress;
  BankHasPendingEquippedClassProgressRequest_func HasPendingEquippedClassProgressRequest;
  BankGetHasAllClassProgress_func GetHasAllClassProgress;
  BankHasPendingAllClassProgressRequest_func HasPendingAllClassProgressRequest;
  BankGetHasContracts_func GetHasContracts;
  BankHasPendingContractsRequest_func HasPendingContractsRequest;

  // account, weapon and class progression
  BankGetXP_func GetXP;
  BankAddXP_func AddXP;
  BankGetLevel_func GetLevel;
  BankGetBolts_func GetBolts;
  BankAddBolts_func AddBolts;
  BankGetWeaponXP_func GetWeaponXP;
  BankAddWeaponXP_func AddWeaponXP;
  BankGetClassXP_func GetClassXP;
  BankAddDreadpoints_func AddDreadpoints;
  BankGetClassLevel_func GetClassLevel;
  BankGetClassDefinition_func GetClassDefinition;

  // map unload must wait for account replies before saving
  BankHasPendingAccountAction_func HasPendingAccountAction;

  // wallet transactions
  BankSpendBolts_func SpendBolts;
  BankReserveBolts_func ReserveBolts;
  BankReturnReservedBolts_func ReturnReservedBolts;
};

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
// lifecycle
void bankInit(void);
void bankStart(void);
void bankTick(void);
void bankCleanup(void);

// local bank
RaidsPlayerBank_t* bankGetLocalBank(void);

// inventory
int bankGetHasEquippedInventory(void);
int bankHasPendingEquippedInventoryRequest(void);
int bankItemIsWeapon(RaidsInventoryItem_t* item);
int bankItemIsMisc(RaidsInventoryItem_t* item);
int bankCanUseItem(RaidsInventoryItem_t* item);
// returns a frame texture override, or zero to use the caller's default icon
int bankGetItemTexIdOverride(RaidsInventoryItem_t* item);
void bankGetItemName(RaidsInventoryItem_t* item, char* buf, int bufSize);
enum RaidsItemRarity bankGetRarityFromQuality(int quality);
void bankRequestInventoryFromServer(RaidsPlayerInventoryPage_t* inventory, int filter, int page, int sort);
void bankSendInventoryItemToServer(RaidsInventoryItem_t* item, enum RaidsItemUpdateAction action);
void bankRequestEquippedInventoryFromServer(void);
void bankBroadcastEquippedInventory(void);
int bankEquipItem(RaidsInventoryItem_t* item);
int bankUnequipItem(RaidsInventoryItem_t* item);
int bankSellItem(RaidsInventoryItem_t* item);
int bankGetPlayerIdxFromGadgetBox(GadgetBox* gbox);
RaidsPlayerEquippedInventory_t* bankGetEquippedFromGadgetBox(GadgetBox* gbox);

// weapons
double bankGetWeaponXP(void);
double bankAddWeaponXP(double amount);
int bankGetWeaponProficiency(void);
float bankGetWeaponProficiencyProgress(void);
float bankGetWeaponDamage(RaidsInventoryItem_t* item);
float bankGetGadgetDamage(GadgetBox* gbox, int gadgetId, int damageType, int multiplier);
float bankGetGadgetRefireRate(int gadgetId, int speedModCount);
int bankGetEquipSlotFromGadgetId(int gadgetId);
RaidsInventoryItem_t* bankGetLocalEquippedWeapon(int gadgetId);
RaidsInventoryItem_t* bankGetEquippedWeaponFromGadgetBox(GadgetBox* gbox, int gadgetId);
enum RaidsItemRarity bankGetEquippedWeaponModRarity(int playerId, int gadgetId, enum RaidsWeaponModType modType);
u32 bankGetWeaponOmegaModColor(RaidsInventoryItem_t* item);

// account progression
int bankGetHasAccount(void);
int bankHasPendingAccountRequest(void);
// includes title/consumable status requests; account loads use the request helper above
int bankHasPendingAccountAction(void);
// spendable balance; account snapshots retain the full balance including local reservations
u32 bankGetBolts(void);
u32 bankAddBolts(u32 amount);
// spends only available funds and reports spending; callers save their completed transaction
int bankSpendBolts(u32 amount);
// reports one locally completed roll; invalid or unaffordable attempts must not call this
void bankRecordWeaponUpgrade(int successful);
// holds funds locally without saving or reporting progression; callers release each hold once
int bankReserveBolts(u32 amount);
// releases a hold without reporting earnings or spending; return then spend to commit
int bankReturnReservedBolts(u32 amount);
u64 bankGetXP(void);
u64 bankAddXP(u64 amount);
int bankGetLevel(void);
float bankGetLevelProgress(void);
void bankBroadcastAccount(void);
void bankRequestAccountFromServer(void);
// saves requested during an account action flush after its reply is reconciled
void bankSendAccountToServer(void);
void bankRequestAccountReset(void);

// classes
int bankGetHasEquippedClassProgress(void);
int bankHasPendingEquippedClassProgressRequest(void);
int bankGetHasAllClassProgress(void);
int bankHasPendingAllClassProgressRequest(void);
void bankCacheEquippedClassProgress(void);
void bankRequestEquippedClassProgressFromServer(void);
void bankRequestAllClassProgressFromServer(void);
void bankBroadcastEquippedClassProgress(void);
u64 bankAddDreadpoints(u64 amount, int classType);
u64 bankGetClassXP(int classType);
u64 bankGetPlayerClassXP(int playerId, int classType);
u64 bankGetClassXpForLevel(RaidsPlayerClassProgress_t* playerClass, int level);
int bankGetClassLevel(RaidsPlayerClassProgress_t* playerClass, u64 xp);
// full class level (0-30); Roman numerals repeat within each display tier
char* bankGetClassLevelSuffix(int level);
int bankGetClassSkillPoints(RaidsPlayerClassProgress_t* playerClass);
RaidsPlayerClassProgress_t* bankGetPlayerEquippedClass(int playerId);
int bankGetPlayerClassSkillRank(int playerId, enum RaidsClassSkillId skillId);
int bankGetClassSkillRank(RaidsPlayerClassProgress_t* playerClass, enum RaidsClassSkillId skillId);
float bankGetClassSkillStrength(RaidsPlayerClassProgress_t* playerClass, enum RaidsClassSkillId skillId);
float bankGetPlayerClassSkillMultiplier(int playerId, enum RaidsClassSkillId skillId);
int bankGetPlayerTemporaryClassSkillPoints(int playerId, enum RaidsClassSkillId skillId);
int bankSetPlayerTemporaryClassSkillPoints(int playerId, enum RaidsClassSkillId skillId, int points);
int bankAddPlayerTemporaryClassSkillPoints(int playerId, enum RaidsClassSkillId skillId, int points);
void bankResetPlayerTemporaryClassSkillPoints(int playerId);
float bankGetPlayerClassSkillStrength(int playerId, enum RaidsClassSkillId skillId);
int bankClassCellIsPurchased(RaidsPlayerClassProgress_t* playerClass, int cellIndex);
int bankClassSkillIsUnlocked(RaidsPlayerClassProgress_t* playerClass, int skillIdx);
int bankClassIsUnlocked(RaidsPlayerClassProgress_t* playerClass);
int bankSetClassSkillPurchased(int cellIndex, int purchased);
int bankSpendClassSkillPoint(int cellIndex);
int bankResetClassSkills(void);
int bankGetClassWeaponMaxRarity(RaidsPlayerClassProgress_t* playerClass, int weaponSlot);
int bankGetPlayerClassByIdx(int idx, RaidsPlayerClassProgress_t* out);
int bankFindPlayerClass(int classType, RaidsPlayerClassProgress_t* out);

// contracts
int bankContractsReadyForMap(void);
u32* bankGetContractCountValue(RaidsContract_t* contract);
u32 bankGetContractTargetCount(RaidsContract_t* contract);
int bankContractMatchesRules(RaidsContract_t* contract, unsigned int mask);
RaidsContract_t* bankGetContractForRule(int ruleIdx);
RaidsContract_t* bankGetTaskContract(int ruleIdx);
int bankStartTask(int ruleIdx);
int bankUpdateContractCount(int ruleIdx, int op, float value);
int bankGetHasContracts(void);
int bankHasPendingContractsRequest(void);
void bankRequestContractsFromServer(void);
void bankSendContractStatsToServer(void);
void bankSelectContractMap(char* filename, int difficulty, int pendingOffset);
void bankSelectPendingContracts(int offset);
int bankContractsIsPendingPage(void);
int bankContractActionPending(void);
int bankProcessContracts(void);
int bankGetHasContractStatus(void);
u32 bankGetContractClaimableCount(void);
u32 bankGetContractExpiredCount(void);
void bankClaimContract(RaidsContract_t* contract);
void bankDismissExpiredContract(RaidsContract_t* contract);
#if DEBUG
void bankRerollContract(RaidsContract_t* contract);
#endif
void bankContractsInit(void);
void bankContractsTick(void);
void bankContractsCleanup(void);

// map progression
void bankRequestMapStats(char* mapFilename, char* mapName, struct RaidsBankMapStats* dest, int missionType);
void bankSendMapStats(struct RaidsBankMapStats* mapStats);

#endif // RAIDS_BANK_H
