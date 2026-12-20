/***************************************************
 * FILENAME :    bankclasses.c
 *
 * DESCRIPTION :
 *      Class progression, grid purchases and temporary skill replication.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <tamtypes.h>
#include <libdl/game.h>
#include <libdl/gamesettings.h>
#include <libdl/math.h>
#include <libdl/net.h>
#include <libdl/player.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/utils.h>

#include "bank/bank.h"
#include "bank/bankinternal.h"
#include "classes/classes.h"
#include "classes/skills.h"
#include "common.h"
#include "game.h"
#include "interop.h"
#include "utils.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define BANK_TEMPORARY_SKILL_BATCH_SIZE (60)
#define BANK_TEMPORARY_SKILL_POINTS_MIN (-32768)
#define BANK_TEMPORARY_SKILL_POINTS_MAX (32767)
#define BANK_CLASS_REQUEST_TIMEOUT_MS (2 * TIME_SECOND)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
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

// map-owned adjustments never enter saved class progression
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
};

struct BankClassLevelCache
{
  u64 Xp;
  int Level;
  char Valid;
};

struct BankClassXpNotification
{
  u64 Xp;
  int Valid;
};

struct BankClassSkillCache
{
  RaidsPlayerClassProgress_t* PlayerClass;
  RaidsPlayerClassProgress_t Snapshot;
  const RaidsClassDef_t* Definition;
  int Level;
  float Strengths[RAIDS_CLASS_SKILL_COUNT];
  u8 ConnectedCellsMask[RAIDS_CLASS_GRID_BYTES];
  u8 Ranks[RAIDS_CLASS_SKILL_COUNT];
};

//--------------------------------------------------------------------------
// layout checks
//--------------------------------------------------------------------------
typedef char BankTemporaryClassSkillsMsgSizeCheck[sizeof(struct BankTemporaryClassSkillsMsg) <= 504 ? 1 : -1];

//--------------------------------------------------------------------------
// globals
//--------------------------------------------------------------------------
int bankHasEquippedClassProgress = 0;

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct BankTemporaryClassSkillsState bankTemporaryClassSkills;
RaidsPlayerClassProgress_t bankLocalPlayerClassProgress[BANK_MAX_CLASSES] = {};
struct BankClassLevelCache bankClassLevelCache[BANK_MAX_CLASSES];
struct BankClassXpNotification bankClassXpNotification[BANK_MAX_CLASSES];
struct BankClassSkillCache bankClassSkillCache[GAME_MAX_PLAYERS + 1];
int bankClassNextSkillCacheIdx = 0;
int bankHasAllClassProgress = 0;
long bankLastEquippedClassProgressRequestTime = 0;
long bankLastAllClassProgressRequestTime = 0;

static char* const bankClassLevelSuffixes[] = {
  "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X",
};

//--------------------------------------------------------------------------
// temporary skill adjustments
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int bankPrepareTemporaryClassSkills(int playerId)
{
  GameSettings* gs = gameGetSettings();
  if (!MapConfig.State) return 0;
  if (!gs) return 0;
  if (playerId < 0 || playerId >= GAME_MAX_PLAYERS) return 0;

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
  if (!skillsIsValid(skillId)) return 0;
  if (points < BANK_TEMPORARY_SKILL_POINTS_MIN || points > BANK_TEMPORARY_SKILL_POINTS_MAX) return 0;
  if (!bankPrepareTemporaryClassSkills(playerId)) return 0;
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
  if (total < BANK_TEMPORARY_SKILL_POINTS_MIN || total > BANK_TEMPORARY_SKILL_POINTS_MAX) return 0;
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
// temporary skill replication
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int bankOnSetTemporaryClassSkillsRemote(void* connection, void* data)
{
  struct BankTemporaryClassSkillsMsg msg;
  int headerSize = sizeof(msg) - sizeof(msg.Updates);
  memcpy(&msg, data, headerSize);
  if (msg.Count < 0 || msg.Count > BANK_TEMPORARY_SKILL_BATCH_SIZE) return headerSize;
  int size = headerSize + msg.Count * sizeof(msg.Updates[0]);

  GameSettings* gs = gameGetSettings();
  if (!gs) return size;
  if (msg.MapLoadTime != gs->GameLoadStartTime) return size;
  if (msg.ClientId == gameGetMyClientId()) return size;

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
  if (!MapConfig.State) return;
  if (!gameGetSettings()) return;
  if (!bankTemporaryClassSkills.Initialized) return;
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
    .ClientId = gameGetMyClientId(),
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
// equipped class replication
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int bankOnSetPlayerEquippedClassRemote(void* connection, void* data)
{
  struct RaidsBankSetPlayerEquippedClassMsg msg;
  memcpy(&msg, data, sizeof(msg));

  struct RaidsState* state = MapConfig.State;
  GameSettings* gs = gameGetSettings();
  if (!state || !gs) return sizeof(msg);
  if (msg.ClientId < 0 || msg.AccountId <= 0) return sizeof(msg);
  if (!classesGetDefinition(msg.EquippedClassProgress.ClassType)) return sizeof(msg);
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
  if (!bankHasAccount) return;
  if (!bankHasEquippedClassProgress) return;
  if (bankHasPendingEquippedClassProgressRequest()) return;
  if (!classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType)) return;

  Player* player = playerGetFromSlot(0);
  if (!player) return;

  GameSettings* gs = gameGetSettings();
  void* connection = netGetDmeServerConnection();
  if (!gs || !connection) return;

  struct RaidsBankSetPlayerEquippedClassMsg msg = {
    .ClientId = gameGetMyClientId(),
    .AccountId = gs->PlayerAccountIds[player->PlayerId],
    .EquippedClassXp = bankGetClassXP(bankLocalBank.EquippedClassProgress.ClassType),
  };
  memcpy(&msg.EquippedClassProgress, &bankLocalBank.EquippedClassProgress, sizeof(msg.EquippedClassProgress));
  netBroadcastCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, CUSTOM_MSG_SET_PLAYER_EQUIPPED_CLASS_PROGRESS, sizeof(msg), &msg);
}

//--------------------------------------------------------------------------
// server progress requests
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int bankGetHasEquippedClassProgress(void)
{
  return bankHasEquippedClassProgress;
}

//--------------------------------------------------------------------------
int bankHasPendingEquippedClassProgressRequest(void)
{
  long dtMs = (timerGetSystemTime() - bankLastEquippedClassProgressRequestTime) / SYSTEM_TIME_TICKS_PER_MS;
  return bankLastEquippedClassProgressRequestTime && dtMs < BANK_CLASS_REQUEST_TIMEOUT_MS;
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
  return bankLastAllClassProgressRequestTime && dtMs < BANK_CLASS_REQUEST_TIMEOUT_MS;
}

//--------------------------------------------------------------------------
void bankCacheEquippedClassProgress(void)
{
  if (!bankHasEquippedClassProgress) return;
  if (bankHasPendingEquippedClassProgressRequest()) return;
  if (!classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType)) return;

  // retain confirmed purchases while the server replaces the response buffer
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
    .DestTimeFlagAddress = (u32)&bankLastEquippedClassProgressRequestTime,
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
    .Count = BANK_MAX_CLASSES,
  };
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_GET_RAIDS_ALL_CLASS_PROGRESS_REQUEST, sizeof(msg), &msg);
  DPRINTF("request classes\n");
}

//--------------------------------------------------------------------------
// xp and levels
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
u64 bankGetClassXpForLevel(RaidsPlayerClassProgress_t* playerClass, int level)
{
  // class levels and cumulative xp thresholds both use levels 0-30
  if (level <= 0) return 0;
  if (level > RAIDS_CLASS_MAX_LEVEL) level = RAIDS_CLASS_MAX_LEVEL;
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def || playerClass->ClassType < 0 || playerClass->ClassType >= BANK_MAX_CLASSES) return 0;

  // the capped cubic fits in 32 bits and needs no floating-point threshold cache
  return 40 * level * level * level + 250 * level;
}

//--------------------------------------------------------------------------
int bankGetClassLevel(RaidsPlayerClassProgress_t* playerClass, u64 xp)
{
  // level zero has no points; each earned level grants one point
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def || playerClass->ClassType < 0 || playerClass->ClassType >= BANK_MAX_CLASSES) return 0;
  int idx = playerClass->ClassType;
  if (bankClassLevelCache[idx].Valid && bankClassLevelCache[idx].Xp == xp)
    return bankClassLevelCache[idx].Level;

  int level = 0;
  while (level < RAIDS_CLASS_MAX_LEVEL) {
    u64 nextXp = bankGetClassXpForLevel(playerClass, level + 1);
    if (xp < nextXp) break;
    ++level;
  }
  bankClassLevelCache[idx].Xp = xp;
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
  if (!state || !gs) return 0;
  if (playerId < 0 || playerId >= GAME_MAX_PLAYERS) return 0;
  if (classType < 0 || classType >= BANK_MAX_CLASSES) return 0;
  if ((s8)gs->PlayerClients[playerId] < 0) return 0;
  Player* localPlayer = playerGetFromSlot(0);
  if (localPlayer && localPlayer->PlayerId == playerId) return bankGetClassXP(classType);
  struct RaidsPlayer* playerState = &state->PlayerStates[playerId];
  if (playerState->EquippedClassProgress.ClassType != classType) return 0;
  return playerState->EquippedClassXp;
}

//--------------------------------------------------------------------------
int bankGetClassSkillPoints(RaidsPlayerClassProgress_t* playerClass)
{
  if (!bankHasAccount || !playerClass) return 0;
  if (!classesGetDefinition(playerClass->ClassType)) return 0;
  int points = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
  points -= classesGridCountPurchased(playerClass->PurchasedCellsMask);
  return points > 0 ? points : 0;
}

//--------------------------------------------------------------------------
u64 bankAddDreadpoints(u64 amount, int classType)
{
  if (!bankHasAccount) return 0;
  if (classType < 0 || classType >= BANK_MAX_CLASSES) return 0;
  if (!classesGetDefinition(classType)) return 0;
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
  if (level == 0) return "";
  if (level < 0 || level > RAIDS_CLASS_MAX_LEVEL) return "--";
  return bankClassLevelSuffixes[(level - 1) % RAIDS_CLASS_LEVELS_PER_TIER];
}

//--------------------------------------------------------------------------
// class lookup
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
RaidsPlayerClassProgress_t* bankGetPlayerEquippedClass(int playerId)
{
  struct RaidsState* state = MapConfig.State;
  GameSettings* gs = gameGetSettings();
  if (!state || !gs) return NULL;
  if (playerId < 0 || playerId >= GAME_MAX_PLAYERS) return NULL;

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
// grid effects
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int bankResolveClassSkills(RaidsPlayerClassProgress_t* playerClass, int level)
{
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def) return -1;
  int i;
  int cacheIdx = -1;
  for (i = 0; i < COUNT_OF(bankClassSkillCache); ++i) {
    if (bankClassSkillCache[i].PlayerClass == playerClass) {
      cacheIdx = i;
      break;
    }
  }

  // invalidate cached effects when a server response replaces purchases in place
  if (cacheIdx >= 0 && bankClassSkillCache[cacheIdx].Definition == def && bankClassSkillCache[cacheIdx].Level == level
      && !memcmp(&bankClassSkillCache[cacheIdx].Snapshot, playerClass, sizeof(*playerClass))) return cacheIdx;
  if (cacheIdx < 0) {
    cacheIdx = bankClassNextSkillCacheIdx;
    bankClassNextSkillCacheIdx = (bankClassNextSkillCacheIdx + 1) % COUNT_OF(bankClassSkillCache);
  }

  bankClassSkillCache[cacheIdx].PlayerClass = playerClass;
  bankClassSkillCache[cacheIdx].Definition = def;
  bankClassSkillCache[cacheIdx].Level = level;
  memcpy(&bankClassSkillCache[cacheIdx].Snapshot, playerClass, sizeof(*playerClass));
  memset(bankClassSkillCache[cacheIdx].ConnectedCellsMask, 0, sizeof(bankClassSkillCache[cacheIdx].ConnectedCellsMask));
  memset(bankClassSkillCache[cacheIdx].Ranks, 0, sizeof(bankClassSkillCache[cacheIdx].Ranks));
  memset(bankClassSkillCache[cacheIdx].Strengths, 0, sizeof(bankClassSkillCache[cacheIdx].Strengths));
  // over-budget purchases contribute no effects
  if (classesGridCountPurchased(playerClass->PurchasedCellsMask) > level) return cacheIdx;

  classesGridGetConnectedAtLevel(def, playerClass->PurchasedCellsMask, bankClassSkillCache[cacheIdx].ConnectedCellsMask, level);
  for (i = 0; i < BANK_MAX_CLASS_SKILLS; ++i) {
    if (!classesGridIsPurchased(bankClassSkillCache[cacheIdx].ConnectedCellsMask, i)) continue;
    const RaidsClassSkillDef_t* skill = &def->Skills[i];
    bankClassSkillCache[cacheIdx].Ranks[skill->SkillId]++;
    bankClassSkillCache[cacheIdx].Strengths[skill->SkillId] += classesGetSkillMultiplier(skill);
  }
  return cacheIdx;
}

//--------------------------------------------------------------------------
int bankGetClassSkillRankAtLevel(RaidsPlayerClassProgress_t* playerClass, enum RaidsClassSkillId skillId, int level)
{
  if (!skillsIsValid(skillId)) return 0;
  int cacheIdx = bankResolveClassSkills(playerClass, level);
  return cacheIdx >= 0 ? bankClassSkillCache[cacheIdx].Ranks[skillId] : 0;
}

//--------------------------------------------------------------------------
int bankGetClassSkillRank(RaidsPlayerClassProgress_t* playerClass, enum RaidsClassSkillId skillId)
{
  if (!bankHasAccount || !playerClass) return 0;
  int level = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
  return bankGetClassSkillRankAtLevel(playerClass, skillId, level);
}

//--------------------------------------------------------------------------
float bankGetClassSkillStrength(RaidsPlayerClassProgress_t* playerClass, enum RaidsClassSkillId skillId)
{
  if (!bankHasAccount || !playerClass) return 0;
  if (!skillsIsValid(skillId)) return 0;
  int level = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
  int cacheIdx = bankResolveClassSkills(playerClass, level);
  return cacheIdx >= 0 ? bankClassSkillCache[cacheIdx].Strengths[skillId] : 0;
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
float bankGetPlayerClassSkillStrength(int playerId, enum RaidsClassSkillId skillId)
{
  if (!skillsIsValid(skillId)) return 0;
  RaidsPlayerClassProgress_t* playerClass = bankGetPlayerEquippedClass(playerId);
  int level = playerClass ? bankGetClassLevel(playerClass, bankGetPlayerClassXP(playerId, playerClass->ClassType)) : 0;
  int cacheIdx = bankResolveClassSkills(playerClass, level);
  int basePoints = cacheIdx >= 0 ? bankClassSkillCache[cacheIdx].Ranks[skillId] : 0;
  int temporaryPoints = bankGetPlayerTemporaryClassSkillPoints(playerId, skillId);
  if (basePoints + temporaryPoints <= 0) return 0;

  // repeated cells add their own strengths; temporary points retain base strength
  float strength = (cacheIdx >= 0 ? bankClassSkillCache[cacheIdx].Strengths[skillId] : 0) + temporaryPoints;
  return strength > 0 ? strength : 0;
}

//--------------------------------------------------------------------------
float bankGetPlayerClassSkillMultiplier(int playerId, enum RaidsClassSkillId skillId)
{
  int points = bankGetPlayerClassSkillRank(playerId, skillId);
  return points > 0 ? bankGetPlayerClassSkillStrength(playerId, skillId) / points : 1.0f;
}

//--------------------------------------------------------------------------
int bankClassCellIsPurchased(RaidsPlayerClassProgress_t* playerClass, int cellIndex)
{
  if (!bankHasAccount || !playerClass) return 0;
  int level = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
  int cacheIdx = bankResolveClassSkills(playerClass, level);
  return cacheIdx >= 0 && classesGridIsPurchased(bankClassSkillCache[cacheIdx].ConnectedCellsMask, cellIndex);
}

//--------------------------------------------------------------------------
int bankClassSkillIsUnlocked(RaidsPlayerClassProgress_t* playerClass, int cellIndex)
{
  if (!bankHasAccount || !playerClass) return 0;
  const RaidsClassDef_t* def = classesGetDefinition(playerClass->ClassType);
  int requiredLevel = classesGridGetRequiredLevel(cellIndex);
  if (requiredLevel < 0) return 0;
  int level = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
  if (level < requiredLevel) return 0;
  int cacheIdx = bankResolveClassSkills(playerClass, level);
  return cacheIdx >= 0 && classesGridHasAccess(def, bankClassSkillCache[cacheIdx].ConnectedCellsMask, cellIndex);
}

//--------------------------------------------------------------------------
// weapon access
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int bankGetClassWeaponMaxRarityAtLevel(RaidsPlayerClassProgress_t* playerClass, int weaponSlot, int level, int playerId)
{
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def) return -1;
  if (weaponSlot < 0 || weaponSlot >= COUNT_OF(def->WeaponMaxRarities)) return -1;
  int rarity = def->WeaponMaxRarities[weaponSlot];
  // rarity steps use the purchased cell count rather than multiplier strength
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
// class access and purchases
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int bankClassIsUnlocked(RaidsPlayerClassProgress_t* playerClass)
{
  const RaidsClassDef_t* def = playerClass ? classesGetDefinition(playerClass->ClassType) : NULL;
  if (!def) return -1;
  if (!bankHasAccount) return -1;
  return bankGetLevel() + 1 >= def->RequiredHeroLevel;
}

//--------------------------------------------------------------------------
int bankSetClassSkillPurchased(int cellIndex, int purchased)
{
  if (!bankHasAccount || !bankHasEquippedClassProgress) return 0;
  if (bankHasPendingEquippedClassProgressRequest()) return 0;
  if (shouldCloseHubMenu()) return 0;
  if (bankLocalBank.Account.EquippedClass != bankLocalBank.EquippedClassProgress.ClassType) return 0;
  if (cellIndex < 0 || cellIndex >= BANK_MAX_CLASS_SKILLS) return 0;

  const RaidsClassDef_t* def = classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType);
  void* connection = netGetLobbyServerConnection();
  if (!def || !connection) return 0;
  if (!def->Skills[cellIndex].SkillId) return 0;
  
  purchased = purchased != 0;
  if (classesGridIsPurchased(bankLocalBank.EquippedClassProgress.PurchasedCellsMask, cellIndex) == purchased) return 0;
  if (purchased) {
    if (bankClassIsUnlocked(&bankLocalBank.EquippedClassProgress) != 1) return 0;
    if (bankGetClassSkillPoints(&bankLocalBank.EquippedClassProgress) <= 0) return 0;
    if (!bankClassSkillIsUnlocked(&bankLocalBank.EquippedClassProgress, cellIndex)) return 0;
  }

  struct RaidsClassSkillRequest msg = { .ClassType = def->ClassType, .CellIndex = cellIndex, .Purchased = purchased };
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_RAIDS_SPEND_CLASS_SKILL_POINT_REQUEST, sizeof(msg), &msg);
  return 1;
}

//--------------------------------------------------------------------------
int bankSpendClassSkillPoint(int cellIndex)
{
  return bankSetClassSkillPurchased(cellIndex, 1);
}

//--------------------------------------------------------------------------
int bankResetClassSkills(void)
{
  if (!bankHasAccount || !bankHasEquippedClassProgress) return 0;
  if (bankHasPendingEquippedClassProgressRequest()) return 0;
  if (shouldCloseHubMenu()) return 0;
  if (bankLocalBank.Account.EquippedClass != bankLocalBank.EquippedClassProgress.ClassType) return 0;
  void* connection = netGetLobbyServerConnection();
  if (!connection || !classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType)) return 0;
  struct RaidsResetClassSkillsRequest msg = { .ClassType = bankLocalBank.EquippedClassProgress.ClassType };
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_RAIDS_RESET_CLASS_SKILLS_REQUEST, sizeof(msg), &msg);
  return 1;
}

//--------------------------------------------------------------------------
// lifecycle
//--------------------------------------------------------------------------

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
        snprintf(bankLevelUpBuf, sizeof(bankLevelUpBuf), "You have reached %.31s %s", classesGetName(classType, nextLevel), bankGetClassLevelSuffix(nextLevel));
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
