#include <libdl/game.h>
#include <libdl/gamesettings.h>
#include <libdl/math.h>
#include <libdl/net.h>
#include <libdl/player.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/utils.h>

#include "bank/bankinternal.h"
#include "game.h"
#include "utils.h"
#include "classes/skills.h"
#include "common.h"
#include "interop.h"

#define BANK_TEMPORARY_SKILL_BATCH_SIZE          (60)

struct BankTemporaryClassSkillUpdate
{
  int AccountId;
  s16 SkillPoints;
  u8 PlayerId;
  u8 SkillId;
};

struct BankTemporaryClassSkillsMsg
{
  int MapLoadTime;
  int ClientId;
  int Count;
  struct BankTemporaryClassSkillUpdate Updates[BANK_TEMPORARY_SKILL_BATCH_SIZE];
};

typedef char BankTemporaryClassSkillsMsgSizeCheck[sizeof(struct BankTemporaryClassSkillsMsg) <= 504 ? 1 : -1];

// map-owned adjustments; never copied into saved class progression
struct BankTemporaryClassSkillsState
{
  int Initialized;
  int MapLoadTime;
  int AccountIds[GAME_MAX_PLAYERS];
  int KnownAccountIds[GAME_MAX_PLAYERS];
  int LastClientsReady;
  s16 SkillPoints[GAME_MAX_PLAYERS][RAIDS_CLASS_SKILL_COUNT];
  u8 Dirty[GAME_MAX_PLAYERS][RAIDS_CLASS_SKILL_COUNT];
  u8 LocallyWritten[GAME_MAX_PLAYERS][RAIDS_CLASS_SKILL_COUNT];
} bankTemporaryClassSkills;

RaidsPlayerClassProgress_t bankLocalPlayerClassProgress[BANK_MAX_CLASSES] = {};

int bankHasEquippedClassProgress = 0;
int bankHasAllClassProgress = 0;
long bankLastEquippedClassProgressRequestTime = 0;
long bankLastAllClassProgressRequestTime = 0;

struct {
  float CurveMultiplier;
  u16 ValidLevels;
  u64 Xp[RAIDS_CLASS_MAX_LEVEL + 1];
} bankClassXpCache[BANK_MAX_CLASSES];

struct {
  u64 Xp;
  float CurveMultiplier;
  int Level;
  char Valid;
} bankClassLevelCache[BANK_MAX_CLASSES];

struct {
  u64 Xp;
  int Valid;
} bankClassXpNotification[BANK_MAX_CLASSES];

struct {
  RaidsPlayerClassProgress_t* PlayerClass;
  RaidsPlayerClassProgress_t Snapshot;
  const RaidsClassDef_t* Definition;
  int Level;
  int Connected;
  u8 Ranks[BANK_MAX_CLASS_SKILLS];
} bankClassSkillCache[GAME_MAX_PLAYERS + 1];
int bankClassNextSkillCacheIdx = 0;

int bankGetClassSkillRankAtLevel(RaidsPlayerClassProgress_t* playerClass, enum RaidsClassSkillId skillId, int level);

//--------------------------------------------------------------------------
int bankPrepareTemporaryClassSkills(int playerId)
{
  GameSettings* gs = gameGetSettings();
  if (!MapConfig.State || !gs || playerId < 0 || playerId >= GAME_MAX_PLAYERS) return 0;

  // discard adjustments from the previous world
  if (!bankTemporaryClassSkills.Initialized || bankTemporaryClassSkills.MapLoadTime != gs->GameLoadStartTime) {
    memset(&bankTemporaryClassSkills, 0, sizeof(bankTemporaryClassSkills));
    bankTemporaryClassSkills.Initialized = 1;
    bankTemporaryClassSkills.MapLoadTime = gs->GameLoadStartTime;
  }

  int accountId = (s8)gs->PlayerClients[playerId] >= 0 ? gs->PlayerAccountIds[playerId] : 0;

  // a reused player slot must not inherit the previous player's adjustments
  if (bankTemporaryClassSkills.AccountIds[playerId] != accountId) {
    memset(bankTemporaryClassSkills.SkillPoints[playerId], 0, sizeof(bankTemporaryClassSkills.SkillPoints[playerId]));
    memset(bankTemporaryClassSkills.Dirty[playerId], 0, sizeof(bankTemporaryClassSkills.Dirty[playerId]));
    memset(bankTemporaryClassSkills.LocallyWritten[playerId], 0, sizeof(bankTemporaryClassSkills.LocallyWritten[playerId]));
    bankTemporaryClassSkills.AccountIds[playerId] = accountId;
  }

  return accountId > 0;
}

//--------------------------------------------------------------------------
int bankGetPlayerTemporaryClassSkillPoints(int playerId, enum RaidsClassSkillId skillId)
{
  if (!skillsIsValid(skillId) || !bankPrepareTemporaryClassSkills(playerId)) return 0;
  return bankTemporaryClassSkills.SkillPoints[playerId][skillId];
}

//--------------------------------------------------------------------------
int bankSetPlayerTemporaryClassSkillPoints(int playerId, enum RaidsClassSkillId skillId, int points)
{
  if (!skillsIsValid(skillId) || points < -32768 || points > 32767
      || !bankPrepareTemporaryClassSkills(playerId)) return 0;
  if (bankTemporaryClassSkills.SkillPoints[playerId][skillId] == points) return 0;

  // repeated writes before the next tick publish only the final value
  bankTemporaryClassSkills.SkillPoints[playerId][skillId] = points;
  bankTemporaryClassSkills.Dirty[playerId][skillId] = 1;
  bankTemporaryClassSkills.LocallyWritten[playerId][skillId] = 1;
  return 1;
}

//--------------------------------------------------------------------------
int bankAddPlayerTemporaryClassSkillPoints(int playerId, enum RaidsClassSkillId skillId, int points)
{
  s64 total = (s64)bankGetPlayerTemporaryClassSkillPoints(playerId, skillId) + points;
  if (total < -32768 || total > 32767) return 0;
  return bankSetPlayerTemporaryClassSkillPoints(playerId, skillId, total);
}

//--------------------------------------------------------------------------
void bankResetPlayerTemporaryClassSkillPoints(int playerId)
{
  int skillId;
  for (skillId = 1; skillId < RAIDS_CLASS_SKILL_COUNT; ++skillId)
    bankSetPlayerTemporaryClassSkillPoints(playerId, skillId, 0);
}

//--------------------------------------------------------------------------
int bankOnSetTemporaryClassSkillsRemote(void* connection, void* data)
{
  struct BankTemporaryClassSkillsMsg msg;
  int headerSize = sizeof(msg) - sizeof(msg.Updates);
  memcpy(&msg, data, headerSize);
  if (msg.Count < 0 || msg.Count > BANK_TEMPORARY_SKILL_BATCH_SIZE) return headerSize;
  int size = headerSize + msg.Count * sizeof(msg.Updates[0]);

  GameSettings* gs = gameGetSettings();
  if (!gs || msg.MapLoadTime != gs->GameLoadStartTime || msg.ClientId == gameGetMyClientId()) return size;

  memcpy(msg.Updates, (char*)data + headerSize, size - headerSize);

  int i;
  for (i = 0; i < msg.Count; ++i) {
    struct BankTemporaryClassSkillUpdate* update = &msg.Updates[i];
    int playerId = update->PlayerId;
    int skillId = update->SkillId;
    if (!skillsIsValid(skillId) || !bankPrepareTemporaryClassSkills(playerId)
        || update->AccountId != bankTemporaryClassSkills.AccountIds[playerId]) continue;

    // map code chooses the writer; received values are never echoed back
    bankTemporaryClassSkills.SkillPoints[playerId][skillId] = update->SkillPoints;
    bankTemporaryClassSkills.Dirty[playerId][skillId] = 0;
    bankTemporaryClassSkills.LocallyWritten[playerId][skillId] = 0;
  }

  return size;
}

//--------------------------------------------------------------------------
int bankSendTemporaryClassSkillBatch(struct BankTemporaryClassSkillsMsg* msg, void* connection)
{
  if (!msg->Count) return 1;

  int size = sizeof(*msg) - sizeof(msg->Updates) + msg->Count * sizeof(msg->Updates[0]);
  if (netBroadcastCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection,
      CUSTOM_MSG_SET_TEMPORARY_CLASS_SKILLS, size, msg) != 0) return 0;

  int i;
  for (i = 0; i < msg->Count; ++i)
    bankTemporaryClassSkills.Dirty[msg->Updates[i].PlayerId][msg->Updates[i].SkillId] = 0;

  msg->Count = 0;
  return 1;
}

//--------------------------------------------------------------------------
void bankFlushTemporaryClassSkills(void)
{
  int playerId, skillId;
  int resend = 0;
  for (playerId = 0; playerId < GAME_MAX_PLAYERS; ++playerId) {
    if (bankPrepareTemporaryClassSkills(playerId)
        && bankTemporaryClassSkills.KnownAccountIds[playerId] != bankTemporaryClassSkills.AccountIds[playerId]) resend = 1;
    bankTemporaryClassSkills.KnownAccountIds[playerId] = bankTemporaryClassSkills.AccountIds[playerId];
  }

  void* connection = netGetDmeServerConnection();
  if (!MapConfig.State || !gameGetSettings() || !bankTemporaryClassSkills.Initialized) return;
  if (MapConfig.State->ClientsReady && !bankTemporaryClassSkills.LastClientsReady) resend = 1;
  bankTemporaryClassSkills.LastClientsReady = MapConfig.State->ClientsReady;

  // republish this client's writes when another player joins or finishes loading
  if (resend) {
    for (playerId = 0; playerId < GAME_MAX_PLAYERS; ++playerId) {
      for (skillId = 1; skillId < RAIDS_CLASS_SKILL_COUNT; ++skillId)
        bankTemporaryClassSkills.Dirty[playerId][skillId] |= bankTemporaryClassSkills.LocallyWritten[playerId][skillId];
    }
  }

  if (!connection || gameGetMyClientId() < 0) return;

  struct BankTemporaryClassSkillsMsg msg = {
    .MapLoadTime = bankTemporaryClassSkills.MapLoadTime,
    .ClientId = gameGetMyClientId()
  };
  for (playerId = 0; playerId < GAME_MAX_PLAYERS; ++playerId) {
    for (skillId = 1; skillId < RAIDS_CLASS_SKILL_COUNT; ++skillId) {
      if (!bankTemporaryClassSkills.Dirty[playerId][skillId]) continue;

      struct BankTemporaryClassSkillUpdate* update = &msg.Updates[msg.Count++];
      update->AccountId = bankTemporaryClassSkills.AccountIds[playerId];
      update->PlayerId = playerId;
      update->SkillId = skillId;
      update->SkillPoints = bankTemporaryClassSkills.SkillPoints[playerId][skillId];

      if (msg.Count == BANK_TEMPORARY_SKILL_BATCH_SIZE && !bankSendTemporaryClassSkillBatch(&msg, connection)) return;
    }
  }

  bankSendTemporaryClassSkillBatch(&msg, connection);
}

//--------------------------------------------------------------------------
int bankOnSetPlayerEquippedClassRemote(void * connection, void * data)
{
  struct RaidsBankSetPlayerEquippedClassMsg msg;
  memcpy(&msg, data, sizeof(msg));

  struct RaidsState* state = MapConfig.State;
  GameSettings* gs = gameGetSettings();
  if (!state || !gs || msg.ClientId < 0 || msg.AccountId <= 0 || !classesGetDefinition(msg.EquippedClassProgress.ClassType)) return sizeof(msg);
  if (msg.ClientId == gameGetMyClientId()) return sizeof(msg);

  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if ((s8)gs->PlayerClients[i] != msg.ClientId || gs->PlayerAccountIds[i] != msg.AccountId) continue;

    struct RaidsPlayer* playerState = &state->PlayerStates[i];
    memcpy(&playerState->EquippedClassProgress, &msg.EquippedClassProgress, sizeof(playerState->EquippedClassProgress));
    playerState->EquippedClassXp = msg.EquippedClassXp;
  }
  return sizeof(msg);
}

//--------------------------------------------------------------------------
void bankBroadcastEquippedClassProgress(void)
{
  if (!bankHasAccount || !bankHasEquippedClassProgress || bankHasPendingEquippedClassProgressRequest() || !classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType)) return;

  Player* player = playerGetFromSlot(0);
  if (!player) return;

  GameSettings* gs = gameGetSettings();
  void* connection = netGetDmeServerConnection();
  if (!gs || !connection) return;

  struct RaidsBankSetPlayerEquippedClassMsg msg = {
    .ClientId = gameGetMyClientId(),
    .AccountId = gs->PlayerAccountIds[player->PlayerId],
    .EquippedClassXp = bankGetClassXP(bankLocalBank.EquippedClassProgress.ClassType)
  };
  memcpy(&msg.EquippedClassProgress, &bankLocalBank.EquippedClassProgress, sizeof(msg.EquippedClassProgress));
  netBroadcastCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, CUSTOM_MSG_SET_PLAYER_EQUIPPED_CLASS_PROGRESS, sizeof(msg), &msg);
}

//--------------------------------------------------------------------------
int bankGetHasEquippedClassProgress(void)
{
  return bankHasEquippedClassProgress;
}

//--------------------------------------------------------------------------
int bankHasPendingEquippedClassProgressRequest(void)
{
  long dtMs = (timerGetSystemTime() - bankLastEquippedClassProgressRequestTime) / SYSTEM_TIME_TICKS_PER_MS;
  return bankLastEquippedClassProgressRequestTime && dtMs < (2*TIME_SECOND);
}

//--------------------------------------------------------------------------
int bankGetHasAllClassProgress(void)
{
  return bankHasAllClassProgress;
}

//--------------------------------------------------------------------------
int bankHasPendingAllClassProgressRequest(void)
{
  long dtMs = (timerGetSystemTime() - bankLastAllClassProgressRequestTime) / SYSTEM_TIME_TICKS_PER_MS;
  return bankLastAllClassProgressRequestTime && dtMs < (2*TIME_SECOND);
}

//--------------------------------------------------------------------------
void bankCacheEquippedClassProgress(void)
{
  // Preserve confirmed allocations before the response buffer is refreshed.
  if (bankHasEquippedClassProgress && !bankHasPendingEquippedClassProgressRequest() && classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType)) {
    if (bankHasAllClassProgress) {
      int i;
      for (i = 0; i < BANK_MAX_CLASSES; ++i) {
        if (bankLocalPlayerClassProgress[i].ClassType == bankLocalBank.EquippedClassProgress.ClassType)
          memcpy(&bankLocalPlayerClassProgress[i], &bankLocalBank.EquippedClassProgress, sizeof(RaidsPlayerClassProgress_t));
      }
    }
    Player* player = playerGetFromSlot(0);
    if (MapConfig.State && playerIsValid(player)) {
      struct RaidsPlayer* playerState = &MapConfig.State->PlayerStates[player->PlayerId];
      memcpy(&playerState->EquippedClassProgress, &bankLocalBank.EquippedClassProgress, sizeof(RaidsPlayerClassProgress_t));
      playerState->EquippedClassXp = bankGetClassXP(bankLocalBank.EquippedClassProgress.ClassType);
    }
  }
}

//--------------------------------------------------------------------------
void bankRequestEquippedClassProgressFromServer(void)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  bankLastEquippedClassProgressRequestTime = timerGetSystemTime();
  bankHasEquippedClassProgress = 0;
  struct RaidsGetEquippedClassRequest msg = {
    .DestAddress = (u32)&bankLocalBank.EquippedClassProgress,
    .DestHasFlagAddress = (u32)&bankHasEquippedClassProgress,
    .DestTimeFlagAddress = (u32)&bankLastEquippedClassProgressRequestTime
  };
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_GET_RAIDS_EQUIPPED_CLASS_PROGRESS_REQUEST, sizeof(msg), &msg);
  DPRINTF("request equipped class progress\n");
}

//--------------------------------------------------------------------------
void bankRequestAllClassProgressFromServer(void)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  bankLastAllClassProgressRequestTime = timerGetSystemTime();
  bankHasAllClassProgress = 0;
  struct RaidsGetClassesRequest msg = {
    .DestAddress = (u32)&bankLocalPlayerClassProgress[0],
    .DestHasFlagAddress = (u32)&bankHasAllClassProgress,
    .DestTimeFlagAddress = (u32)&bankLastAllClassProgressRequestTime,
    .Offset = 0,
    .Count = BANK_MAX_CLASSES
  };
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_GET_RAIDS_ALL_CLASS_PROGRESS_REQUEST, sizeof(msg), &msg);
  DPRINTF("request classes\n");
}

//--------------------------------------------------------------------------
int bankGetClassWeaponMaxRarityAtLevel(RaidsPlayerClassProgress_t* playerClass, int weaponSlot, int level, int playerId)
{
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def || weaponSlot < 0 || weaponSlot >= COUNT_OF(def->WeaponMaxRarities)) return -1;
  int rarity = def->WeaponMaxRarities[weaponSlot];
  enum RaidsClassSkillId skillId = skillsGetWeaponRaritySkillId(weaponSlot);
  int points = bankGetClassSkillRankAtLevel(playerClass, skillId, level)
    + bankGetPlayerTemporaryClassSkillPoints(playerId, skillId);
  rarity += points > 0 ? points : 0;
  return rarity > RAIDS_ITEM_RARITY_MYTHIC ? RAIDS_ITEM_RARITY_MYTHIC : rarity;
}

//--------------------------------------------------------------------------
int bankGetClassWeaponMaxRarity(RaidsPlayerClassProgress_t* playerClass, int weaponSlot)
{
  if (!bankHasAccount || !playerClass) return -1;
  int level = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
  return bankGetClassWeaponMaxRarityAtLevel(playerClass, weaponSlot, level, -1);
}

//--------------------------------------------------------------------------
int bankClassCanUseItem(RaidsPlayerClassProgress_t* playerClass, RaidsInventoryItem_t* item, int level, int playerId)
{
  if (bankItemIsMisc(item)) return 1;
  if (!bankItemIsWeapon(item)) return 0;
  int maxRarity = bankGetClassWeaponMaxRarityAtLevel(playerClass, bankGetEquipSlotFromGadgetId(item->WeaponData.GadgetId), level, playerId);
  return maxRarity >= 0 && bankGetRarityFromQuality(item->Quality) <= maxRarity;
}

//--------------------------------------------------------------------------
u64 bankGetClassXpForLevel(RaidsPlayerClassProgress_t* playerClass, int level)
{
  // Class levels and cumulative XP thresholds both use levels 0-10.
  if (level <= 0) return 0;
  if (level > RAIDS_CLASS_MAX_LEVEL) level = RAIDS_CLASS_MAX_LEVEL;
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def || playerClass->ClassType < 0 || playerClass->ClassType >= BANK_MAX_CLASSES) return 0;

  // keep the original thresholds without repeating software double arithmetic
  int idx = playerClass->ClassType;
  if (bankClassXpCache[idx].CurveMultiplier != def->ExperienceCurveMultiplier) {
    bankClassXpCache[idx].CurveMultiplier = def->ExperienceCurveMultiplier;
    bankClassXpCache[idx].ValidLevels = 0;
  }
  if (!(bankClassXpCache[idx].ValidLevels & (1 << level))) {
    bankClassXpCache[idx].Xp[level] = (u64)((10.0 * level * level * level * level + 250.0 * level) * (double)def->ExperienceCurveMultiplier);
    bankClassXpCache[idx].ValidLevels |= 1 << level;
  }
  return bankClassXpCache[idx].Xp[level];
}

//--------------------------------------------------------------------------
int bankGetClassLevel(RaidsPlayerClassProgress_t* playerClass, u64 xp)
{
  // A class starts at level 0 and earns one point for each level gained.
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def || playerClass->ClassType < 0 || playerClass->ClassType >= BANK_MAX_CLASSES) return 0;
  int idx = playerClass->ClassType;
  if (bankClassLevelCache[idx].Valid && bankClassLevelCache[idx].Xp == xp && bankClassLevelCache[idx].CurveMultiplier == def->ExperienceCurveMultiplier)
    return bankClassLevelCache[idx].Level;

  int level = 0;
  while (level < RAIDS_CLASS_MAX_LEVEL) {
    u64 nextXp = bankGetClassXpForLevel(playerClass, level + 1);
    if (xp < nextXp) break;
    ++level;
  }
  bankClassLevelCache[idx].Xp = xp;
  bankClassLevelCache[idx].CurveMultiplier = def->ExperienceCurveMultiplier;
  bankClassLevelCache[idx].Level = level;
  bankClassLevelCache[idx].Valid = 1;
  return level;
}

//--------------------------------------------------------------------------
u64 bankGetClassXP(int classType)
{
  if (!bankHasAccount || classType < 0 || classType >= BANK_MAX_CLASSES) return 0;
  return bankLocalBank.Account.ClassXp[classType];
}

//--------------------------------------------------------------------------
u64 bankGetPlayerClassXP(int playerId, int classType)
{
  struct RaidsState* state = MapConfig.State;
  GameSettings* gs = gameGetSettings();
  if (!state || !gs || playerId < 0 || playerId >= GAME_MAX_PLAYERS
      || classType < 0 || classType >= BANK_MAX_CLASSES || (s8)gs->PlayerClients[playerId] < 0) return 0;
  Player* localPlayer = playerGetFromSlot(0);
  if (localPlayer && localPlayer->PlayerId == playerId) return bankGetClassXP(classType);
  struct RaidsPlayer* playerState = &state->PlayerStates[playerId];
  if (playerState->EquippedClassProgress.ClassType != classType) return 0;
  return playerState->EquippedClassXp;
}

//--------------------------------------------------------------------------
int bankGetClassSkillPoints(RaidsPlayerClassProgress_t* playerClass)
{
  if (!bankHasAccount || !playerClass || !classesGetDefinition(playerClass->ClassType)) return 0;
  int points = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
  int i;
  for (i = 0; i < BANK_MAX_CLASS_SKILLS; ++i) points -= playerClass->Skills[i].AppliedRank;
  return points > 0 ? points : 0;
}

//--------------------------------------------------------------------------
u64 bankAddDreadpoints(u64 amount, int classType)
{
  if (!bankHasAccount || classType < 0 || classType >= BANK_MAX_CLASSES || !classesGetDefinition(classType)) return 0;
  // count the full award before applying the class xp cap
  u64 dreadpointsBefore = bankLocalBank.Account.Dreadpoints;
  bankLocalBank.Account.Dreadpoints = safeAddU64(bankLocalBank.Account.Dreadpoints, amount);
  bankProgressionReward(RAIDS_PROGRESSION_DREAD_POINTS, bankLocalBank.Account.Dreadpoints - dreadpointsBefore);

  RaidsPlayerClassProgress_t playerClass = { .ClassType = classType };
  u64 xp = bankGetClassXP(classType);
  u64 maxXp = bankGetClassXpForLevel(&playerClass, RAIDS_CLASS_MAX_LEVEL);
  if (!amount || xp >= maxXp) return bankLocalBank.Account.Dreadpoints;
  int level = bankGetClassLevel(&playerClass, xp);
  if (amount > maxXp - xp) amount = maxXp - xp;
  bankLocalBank.Account.ClassXp[classType] = xp + amount;

  int nextLevel = bankGetClassLevel(&playerClass, bankLocalBank.Account.ClassXp[classType]);
  if (nextLevel > level) bankSendAccountToServer();
  return bankLocalBank.Account.Dreadpoints;
}

//--------------------------------------------------------------------------
char* bankGetClassLevelSuffix(int level)
{
  static char* suffixes[] = { "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X" };
  if (level == 0) return "";
  if (level < 0 || level > COUNT_OF(suffixes)) return "--";
  return suffixes[level - 1];
}

//--------------------------------------------------------------------------
RaidsPlayerClassProgress_t* bankGetPlayerEquippedClass(int playerId)
{
  struct RaidsState* state = MapConfig.State;
  GameSettings* gs = gameGetSettings();
  if (!state || !gs || playerId < 0 || playerId >= GAME_MAX_PLAYERS) return NULL;

  if ((s8)gs->PlayerClients[playerId] < 0) return NULL;
  Player* localPlayer = playerGetFromSlot(0);
  struct RaidsPlayer* playerState = &state->PlayerStates[playerId];
  if (localPlayer && localPlayer->PlayerId == playerId) {
    if (!bankHasAccount) return NULL;
    if (bankHasEquippedClassProgress && !bankHasPendingEquippedClassProgressRequest() && classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType))
      return &bankLocalBank.EquippedClassProgress;
  }
  if (!classesGetDefinition(playerState->EquippedClassProgress.ClassType)) return NULL;
  return &playerState->EquippedClassProgress;
}

//--------------------------------------------------------------------------
int bankGetClassSkillMask(RaidsPlayerClassProgress_t* playerClass, const RaidsClassDef_t* def, u8* ranks, int level)
{
  int i, j, pass;
  int cacheIdx = -1;
  for (i = 0; i < COUNT_OF(bankClassSkillCache); ++i) {
    if (bankClassSkillCache[i].PlayerClass == playerClass) {
      cacheIdx = i;
      break;
    }
  }

  // responses can replace allocations in place without a map callback
  if (cacheIdx >= 0 && bankClassSkillCache[cacheIdx].Definition == def && bankClassSkillCache[cacheIdx].Level == level
      && !memcmp(&bankClassSkillCache[cacheIdx].Snapshot, playerClass, sizeof(*playerClass))) {
    memcpy(ranks, bankClassSkillCache[cacheIdx].Ranks, sizeof(bankClassSkillCache[cacheIdx].Ranks));
    return bankClassSkillCache[cacheIdx].Connected;
  }
  if (cacheIdx < 0) {
    cacheIdx = bankClassNextSkillCacheIdx;
    bankClassNextSkillCacheIdx = (bankClassNextSkillCacheIdx + 1) % COUNT_OF(bankClassSkillCache);
  }

  // Resolve saved skill IDs into definition slots and apply caps without editing saved data.
  memset(ranks, 0, BANK_MAX_CLASS_SKILLS);
  for (i = 0; i < BANK_MAX_CLASS_SKILLS; ++i) {
    const RaidsClassSkillDef_t* skill = &def->Skills[i];
    if (!skill->SkillId || level < skill->MinClassLevel) continue;
    for (j = 0; j < BANK_MAX_CLASS_SKILLS; ++j) {
      if (playerClass->Skills[j].SkillId != skill->SkillId) continue;
      int rank = playerClass->Skills[j].AppliedRank;
      int maxRank = classesGetSkillMaxRank(def, i);
      ranks[i] = rank > maxRank ? maxRank : rank;
      break;
    }
  }

  // Only invested tiles connected to the center are effective. Loops cannot seed themselves.
  int connected = 0;
  for (pass = 0; pass < BANK_MAX_CLASS_SKILLS; ++pass) {
    int previous = connected;
    for (i = 0; i < BANK_MAX_CLASS_SKILLS; ++i) {
      if (!ranks[i] || (connected & (1 << i))) continue;
      const RaidsClassSkillDef_t* skill = &def->Skills[i];
      if (classesGridIsAdjacent(skill->X, skill->Y, RAIDS_CLASS_GRID_CENTER, RAIDS_CLASS_GRID_CENTER)) {
        connected |= 1 << i;
        continue;
      }
      for (j = 0; j < BANK_MAX_CLASS_SKILLS; ++j) {
        if ((connected & (1 << j)) && classesGridIsAdjacent(skill->X, skill->Y, def->Skills[j].X, def->Skills[j].Y)) {
          connected |= 1 << i;
          break;
        }
      }
    }
    if (connected == previous) break;
  }
  bankClassSkillCache[cacheIdx].PlayerClass = playerClass;
  memcpy(&bankClassSkillCache[cacheIdx].Snapshot, playerClass, sizeof(*playerClass));
  bankClassSkillCache[cacheIdx].Definition = def;
  bankClassSkillCache[cacheIdx].Level = level;
  bankClassSkillCache[cacheIdx].Connected = connected;
  memcpy(bankClassSkillCache[cacheIdx].Ranks, ranks, sizeof(bankClassSkillCache[cacheIdx].Ranks));
  return connected;
}

//--------------------------------------------------------------------------
int bankGetClassSkillRankAtLevel(RaidsPlayerClassProgress_t* playerClass, enum RaidsClassSkillId skillId, int level)
{
  if (!playerClass || !skillsIsValid(skillId)) return 0;
  const RaidsClassDef_t* def = classesGetDefinition(playerClass->ClassType);
  if (!def) return 0;

  // skip resolution for skills absent from this class
  int i;
  for (i = 0; i < BANK_MAX_CLASS_SKILLS; ++i) {
    if (def->Skills[i].SkillId == skillId) {
      u8 ranks[BANK_MAX_CLASS_SKILLS];
      int connected = bankGetClassSkillMask(playerClass, def, ranks, level);
      return (connected & (1 << i)) ? ranks[i] : 0;
    }
  }
  return 0;
}

//--------------------------------------------------------------------------
int bankGetClassSkillRank(RaidsPlayerClassProgress_t* playerClass, enum RaidsClassSkillId skillId)
{
  if (!bankHasAccount || !playerClass) return 0;
  int level = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
  return bankGetClassSkillRankAtLevel(playerClass, skillId, level);
}

//--------------------------------------------------------------------------
int bankGetPlayerBaseClassSkillRank(int playerId, enum RaidsClassSkillId skillId)
{
  RaidsPlayerClassProgress_t* playerClass = bankGetPlayerEquippedClass(playerId);
  if (!playerClass) return 0;
  int level = bankGetClassLevel(playerClass, bankGetPlayerClassXP(playerId, playerClass->ClassType));
  return bankGetClassSkillRankAtLevel(playerClass, skillId, level);
}

//--------------------------------------------------------------------------
int bankGetPlayerClassSkillRank(int playerId, enum RaidsClassSkillId skillId)
{
  int points = bankGetPlayerBaseClassSkillRank(playerId, skillId)
    + bankGetPlayerTemporaryClassSkillPoints(playerId, skillId);
  return points > 0 ? points : 0;
}

//--------------------------------------------------------------------------
float bankGetClassSkillMultiplier(RaidsPlayerClassProgress_t* playerClass, enum RaidsClassSkillId skillId)
{
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def || !skillsIsValid(skillId)) return 1.0f;
  int i;
  for (i = 0; i < BANK_MAX_CLASS_SKILLS; ++i) {
    if (def->Skills[i].SkillId == skillId) return def->Skills[i].Multiplier;
  }
  return 1.0f;
}

//--------------------------------------------------------------------------
float bankGetPlayerClassSkillMultiplier(int playerId, enum RaidsClassSkillId skillId)
{
  float multiplier = bankGetClassSkillMultiplier(bankGetPlayerEquippedClass(playerId), skillId);
  int temporaryPoints = bankGetPlayerTemporaryClassSkillPoints(playerId, skillId);
  if (!temporaryPoints) return multiplier;

  // temporary points have base strength, independent of the equipped class
  int basePoints = bankGetPlayerBaseClassSkillRank(playerId, skillId);
  int points = basePoints + temporaryPoints;
  if (points <= 0) return 1.0f;

  float strength = basePoints * multiplier + temporaryPoints;
  return strength > 0 ? strength / points : 0;
}

//--------------------------------------------------------------------------
float bankGetPlayerClassSkillStrength(int playerId, enum RaidsClassSkillId skillId)
{
  int basePoints = bankGetPlayerBaseClassSkillRank(playerId, skillId);
  int temporaryPoints = bankGetPlayerTemporaryClassSkillPoints(playerId, skillId);
  if (basePoints + temporaryPoints <= 0) return 0;

  float strength = basePoints * bankGetClassSkillMultiplier(bankGetPlayerEquippedClass(playerId), skillId)
    + temporaryPoints;
  return strength > 0 ? strength : 0;
}

//--------------------------------------------------------------------------
int bankClassSkillIsUnlocked(RaidsPlayerClassProgress_t* playerClass, int skillIdx)
{
  if (!playerClass || skillIdx < 0 || skillIdx >= BANK_MAX_CLASS_SKILLS) return 0;
  const RaidsClassDef_t* def = classesGetDefinition(playerClass->ClassType);
  if (!def || !def->Skills[skillIdx].SkillId) return 0;
  const RaidsClassSkillDef_t* skill = &def->Skills[skillIdx];
  int level = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
  if (level < skill->MinClassLevel) return 0;
  if (classesGridIsAdjacent(skill->X, skill->Y, RAIDS_CLASS_GRID_CENTER, RAIDS_CLASS_GRID_CENTER)) return 1;
  u8 ranks[BANK_MAX_CLASS_SKILLS];
  int connected = bankGetClassSkillMask(playerClass, def, ranks, level);
  int i;
  for (i = 0; i < BANK_MAX_CLASS_SKILLS; ++i) {
    if ((connected & (1 << i)) && classesGridIsAdjacent(skill->X, skill->Y, def->Skills[i].X, def->Skills[i].Y)) return 1;
  }
  return 0;
}

//--------------------------------------------------------------------------
int bankClassIsUnlocked(RaidsPlayerClassProgress_t* playerClass)
{
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def) return -1;
  if (!bankHasAccount) return -1;
  int i;
  for (i = 0; i < def->UnlockRulesCount; ++i) {
    const RaidsClassUnlockRule_t* rule = &def->UnlockRules[i];
    RaidsPlayerClassProgress_t requiredClass = { .ClassType = rule->ClassType };
    if (bankGetClassLevel(&requiredClass, bankGetClassXP(rule->ClassType)) < rule->RequiredLevel) return 0;
  }
  return 1;
}

//--------------------------------------------------------------------------
int bankSpendClassSkillPoint(enum RaidsClassSkillId skillId)
{
  if (!bankHasAccount || !bankHasEquippedClassProgress || bankHasPendingEquippedClassProgressRequest()
      || shouldCloseHubMenu() || bankLocalBank.Account.EquippedClass != bankLocalBank.EquippedClassProgress.ClassType
      || bankGetClassSkillPoints(&bankLocalBank.EquippedClassProgress) <= 0) return 0;
  const RaidsClassDef_t* def = classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType);
  void* connection = netGetLobbyServerConnection();
  if (!def || !connection || bankClassIsUnlocked(&bankLocalBank.EquippedClassProgress) != 1) return 0;
  int i;
  for (i = 0; i < BANK_MAX_CLASS_SKILLS; ++i) {
    if (def->Skills[i].SkillId != skillId || !skillId) continue;
    if (!bankClassSkillIsUnlocked(&bankLocalBank.EquippedClassProgress, i)
        || bankGetClassSkillRank(&bankLocalBank.EquippedClassProgress, skillId) >= classesGetSkillMaxRank(def, i)) return 0;
    struct RaidsClassSkillRequest msg = { .ClassType = def->ClassType, .SkillId = skillId };
    netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_RAIDS_SPEND_CLASS_SKILL_POINT_REQUEST, sizeof(msg), &msg);
    return 1;
  }
  return 0;
}

//--------------------------------------------------------------------------
int bankResetClassSkills(void)
{
  if (!bankHasAccount || !bankHasEquippedClassProgress || bankHasPendingEquippedClassProgressRequest()
      || shouldCloseHubMenu() || bankLocalBank.Account.EquippedClass != bankLocalBank.EquippedClassProgress.ClassType) return 0;
  void* connection = netGetLobbyServerConnection();
  if (!connection || !classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType)) return 0;
  struct RaidsClassSkillRequest msg = { .ClassType = bankLocalBank.EquippedClassProgress.ClassType };
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_RAIDS_RESET_CLASS_SKILLS_REQUEST, sizeof(msg), &msg);
  return 1;
}

//--------------------------------------------------------------------------
int bankGetPlayerClassByIdx(int idx, RaidsPlayerClassProgress_t* out)
{
  if (!bankHasAllClassProgress) return 0;
  if (idx < 0 || idx >= BANK_MAX_CLASSES) return 0;
  if (!classesGetDefinition(bankLocalPlayerClassProgress[idx].ClassType)) return 0;

  RaidsPlayerClassProgress_t* playerClass = &bankLocalPlayerClassProgress[idx];
  if (bankHasEquippedClassProgress && !bankHasPendingEquippedClassProgressRequest() && playerClass->ClassType == bankLocalBank.EquippedClassProgress.ClassType)
    playerClass = &bankLocalBank.EquippedClassProgress;
  if (out) memcpy(out, playerClass, sizeof(RaidsPlayerClassProgress_t));
  return 1;
}

//--------------------------------------------------------------------------
int bankFindPlayerClass(int classType, RaidsPlayerClassProgress_t* out)
{
  if (!bankHasAllClassProgress) return 0;
  if (classType < 0) return 0;

  int i;
  for (i = 0; i < BANK_MAX_CLASSES; ++i) {
    if (bankLocalPlayerClassProgress[i].ClassType == classType && classesGetDefinition(classType)) {
      return bankGetPlayerClassByIdx(i, out);
    }
  }

  return 0;
}

//--------------------------------------------------------------------------
void bankClassesTick(void)
{
  bankFlushTemporaryClassSkills();

  if (!MapConfig.State || !bankHasAccount) return;

  int classType;
  for (classType = 0; classType < BANK_MAX_CLASSES; ++classType) {
    u64 xp = bankGetClassXP(classType);
    if (bankClassXpNotification[classType].Valid && bankClassXpNotification[classType].Xp == xp) continue;
    const RaidsClassDef_t* def = classesGetDefinition(classType);
    if (!def) continue;

    RaidsPlayerClassProgress_t playerClass = { .ClassType = classType };
    int level = bankGetClassLevel(&playerClass, bankClassXpNotification[classType].Xp);
    int nextLevel = bankGetClassLevel(&playerClass, xp);
    int changed = bankClassXpNotification[classType].Valid && nextLevel != level;
    bankClassXpNotification[classType].Xp = xp;
    bankClassXpNotification[classType].Valid = 1;

    if (changed) {
      if (nextLevel > level) {
        snprintf(bankLevelUpBuf, sizeof(bankLevelUpBuf), "You have reached %.31s %s", def->Name, bankGetClassLevelSuffix(nextLevel));
        pushSnack(0, bankLevelUpBuf, 120);
      }
      bankUpdateLocalState(playerGetFromSlot(0));
    }
  }
}

//--------------------------------------------------------------------------
void bankClassesInit(void)
{
  memset(&bankTemporaryClassSkills, 0, sizeof(bankTemporaryClassSkills));
  memset(bankClassXpCache, 0, sizeof(bankClassXpCache));
  memset(bankClassLevelCache, 0, sizeof(bankClassLevelCache));
  memset(bankClassXpNotification, 0, sizeof(bankClassXpNotification));
  memset(bankClassSkillCache, 0, sizeof(bankClassSkillCache));
  bankClassNextSkillCacheIdx = 0;

  netInstallCustomMsgHandler(CUSTOM_MSG_SET_PLAYER_EQUIPPED_CLASS_PROGRESS, &bankOnSetPlayerEquippedClassRemote);
  netInstallCustomMsgHandler(CUSTOM_MSG_SET_TEMPORARY_CLASS_SKILLS, &bankOnSetTemporaryClassSkillsRemote);
}

//--------------------------------------------------------------------------
void bankClassesCleanup(void)
{
  netUninstallCustomMsgHandler(CUSTOM_MSG_SET_PLAYER_EQUIPPED_CLASS_PROGRESS, &bankOnSetPlayerEquippedClassRemote);
  netUninstallCustomMsgHandler(CUSTOM_MSG_SET_TEMPORARY_CLASS_SKILLS, &bankOnSetTemporaryClassSkillsRemote);
}
