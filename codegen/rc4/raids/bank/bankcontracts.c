#include <stddef.h>
#include <libdl/game.h>
#include <libdl/gamesettings.h>
#include <libdl/math.h>
#include <libdl/net.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/player.h>
#include <libdl/stdio.h>

#include "bank/bankinternal.h"
#include "game.h"
#include "utils.h"
#include "common.h"
#include "interop.h"
#include "menus/rewards.h"

struct RaidsContractRuleUpload
{
  u32 HostClientId;
  u16 Offset;
  u16 TotalCount;
  u16 Count;
  u16 MissionType;
  char MapFilename[64];
  char MapName[32];
  u8 Data[396];
};

// keep upload pages within the lobby message limit
// the header is followed by whole rules with no padding between records
typedef char RaidsContractUploadSizeCheck[sizeof(struct RaidsContractRuleUpload) == 504 ? 1 : -1];
typedef char RaidsContractUploadOffsetCheck[offsetof(struct RaidsContractRuleUpload, Data) == 108 ? 1 : -1];

struct BankContractsState {
  struct RaidsGetContractsRequest Request;
  char PublishedMapFilename[64];

  struct RaidsActionContractRequest Action;
  RaidsPlayerAccount_t AccountBeforeAction;

  struct RaidsContractStatusResponse Status;
  u32 StatusRequestId;
  long LastStatusRequest;
  int HasStatus;

  struct RaidsContractProgress Sent[3];
  long LastRequest;
  long LastAction;
  long LastTick;
  int DirtyTicks;
  int RetryTicks;
  int HasPage;
  int Requested;
  int ActionPending;
  u32 PartyClaimPending;
#if DEBUG
  int RerollPending;
#endif
  int Initialized;
  int HostClientId;
  int HasHost;
  int RequestDelay;
  u32 NextRequestId;

  u32 CompletionUid;
  u8 CompletionPartySize;
} bankContracts;

extern struct RaidsContractRuleHeader mapContractRules[16];
extern int mapContractRulesCount;

//--------------------------------------------------------------------------
int bankGetHasContracts(void)
{
  return bankContracts.HasPage;
}

//--------------------------------------------------------------------------
int bankHasPendingContractsRequest(void)
{
  return bankContracts.Requested;
}

//--------------------------------------------------------------------------
int bankContractActionPending(void)
{
  return bankContracts.ActionPending;
}

//--------------------------------------------------------------------------
int bankGetHasContractStatus(void)
{
  return bankContracts.HasStatus;
}

//--------------------------------------------------------------------------
u32 bankGetContractClaimableCount(void)
{
  return bankContracts.Status.ClaimableCount;
}

//--------------------------------------------------------------------------
u32 bankGetContractExpiredCount(void)
{
  return bankContracts.Status.ExpiredCount;
}

//--------------------------------------------------------------------------
void bankRequestContractStatus(void)
{
  void* connection = netGetLobbyServerConnection();
  if (!MapConfig.State || !isOnHubWorld() || !connection)
    return;

  // status requests do not replace the selected board
  struct RaidsActionContractRequest request = {
    .RequestId = ++bankContracts.NextRequestId,
    .Action = RAIDS_CONTRACT_ACTION_GET_STATUS,
    .HostClientId = gameGetHostId()
  };
  bankContracts.StatusRequestId = request.RequestId;
  bankContracts.LastStatusRequest = timerGetSystemTime();

  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_RAIDS_CONTRACT_ACTION, sizeof(request), &request);
}

//--------------------------------------------------------------------------
int bankContractsIsPendingPage(void)
{
  return (bankContracts.Request.Flags & RAIDS_CONTRACT_REQUEST_PENDING) != 0;
}

//--------------------------------------------------------------------------
int bankContractsReadyForMap(void)
{
  return MapConfig.State && MapConfig.State->CurrentMapDef && bankGetHasContracts()
    && !isOnHubWorld() && mapContractRulesCount > 0 && !bankContractsIsPendingPage()
    && strncmp(bankLocalBank.ContractPage.MapFilename, MapConfig.State->CurrentMapDef->Filename, 64) == 0;
}

//--------------------------------------------------------------------------
u32* bankGetContractCountValue(RaidsContract_t* contract)
{
  return contract->Type == RAIDS_CONTRACT_TASK ? &contract->Task.Count : &contract->Kill.Kills;
}

//--------------------------------------------------------------------------
u32 bankGetContractTargetCount(RaidsContract_t* contract)
{
  return contract->Type == RAIDS_CONTRACT_TASK ? contract->Task.TargetCount : contract->Kill.RequiredKills;
}

//--------------------------------------------------------------------------
int bankContractMatchesRules(RaidsContract_t* contract, unsigned int mask)
{
  int index = contract->RuleIndex;
  if (index < 0 || index >= mapContractRulesCount || index >= 16
      || contract->Type != mapContractRules[index].Type)
    return 0;

  // stored indices keep working when a different same-name variant is offered
  int i;
  for (i = 0; i < mapContractRulesCount && i < 16; ++i) {
    if ((mask & (1u << i)) && mapContractRules[i].Type == contract->Type
        && strncmp(mapContractRules[i].Name, mapContractRules[index].Name, 32) == 0)
      return 1;
  }
  return 0;
}

//--------------------------------------------------------------------------
RaidsContract_t* bankGetContractForRule(int ruleIdx)
{
  if (!bankContractsReadyForMap() || ruleIdx < 0 || ruleIdx >= mapContractRulesCount || ruleIdx >= 16)
    return NULL;

  int i;
  for (i = 0; i < bankLocalBank.ContractPage.Count; ++i) {
    RaidsContract_t* contract = &bankLocalBank.ContractPage.Contracts[i];
    if (contract->Uid && bankContractMatchesRules(contract, 1u << ruleIdx))
      return contract;
  }
  return NULL;
}

//--------------------------------------------------------------------------
RaidsContract_t* bankGetTaskContract(int ruleIdx)
{
  RaidsContract_t* contract = bankGetContractForRule(ruleIdx);
  return contract && contract->Type == RAIDS_CONTRACT_TASK ? contract : NULL;
}

//--------------------------------------------------------------------------
int bankStartTask(int ruleIdx)
{
  if (!gameAmIHost() || !bankContractsReadyForMap()
      || ruleIdx < 0 || ruleIdx >= mapContractRulesCount || ruleIdx >= 16)
    return 0;

  int i, changed = 0;
  for (i = 0; i < bankLocalBank.ContractPage.Count; ++i) {
    RaidsContract_t* contract = &bankLocalBank.ContractPage.Contracts[i];
    if (!contract->Uid || contract->Type != RAIDS_CONTRACT_TASK || !contract->RemainingSeconds
        || !bankContractMatchesRules(contract, 1u << ruleIdx)
        || (contract->Flags & (RAIDS_CONTRACT_COMPLETE | RAIDS_CONTRACT_EXPIRED | RAIDS_CONTRACT_TASK_STARTED)))
      continue;

    // starting again must not reset progress
    contract->Flags |= RAIDS_CONTRACT_TASK_STARTED;
    ++changed;
  }
  if (changed)
    bankSendContractStatsToServer();
  return changed;
}

//--------------------------------------------------------------------------
int bankUpdateContractCountValue(RaidsContract_t* contract, int op, float value)
{
  if (!gameAmIHost() || !contract || !contract->RemainingSeconds
      || (contract->Type != RAIDS_CONTRACT_KILL && contract->Type != RAIDS_CONTRACT_TASK)
      || (contract->Type == RAIDS_CONTRACT_TASK && !(contract->Flags & RAIDS_CONTRACT_TASK_STARTED))
      || (contract->Flags & (RAIDS_CONTRACT_COMPLETE | RAIDS_CONTRACT_EXPIRED)))
    return 0;

  u32* currentCount = bankGetContractCountValue(contract);
  u32 targetCount = bankGetContractTargetCount(contract);
  float count = *currentCount;
  switch (op) {
    case 0: count = value; break; // set
    case 1: count += value; break; // add
    case 5: count = count > value ? count : value; break; // max
    case 6: count = count < value ? count : value; break; // min
    default: return 0;
  }

  // reject non-finite counter values and clamp before converting to whole counts
  if (value != value || value > 3.402823466e38F || value < -3.402823466e38F || count != count)
    return 0;
  if (count < 0)
    count = 0;
  if (count > targetCount)
    count = targetCount;

  u32 nextCount = (u32)count;
  if (nextCount == *currentCount)
    return 0;

  // completion is final and must reach the party immediately
  *currentCount = nextCount;
  if (nextCount >= targetCount)
    contract->Flags |= RAIDS_CONTRACT_COMPLETE;
  if (contract->Flags & RAIDS_CONTRACT_COMPLETE)
    bankSendContractStatsToServer();
  return 1;
}

//--------------------------------------------------------------------------
int bankUpdateContractCount(int ruleIdx, int op, float value)
{
  if (!gameAmIHost() || !bankContractsReadyForMap()
      || ruleIdx < 0 || ruleIdx >= mapContractRulesCount || ruleIdx >= 16)
    return 0;

  int i, changed = 0;
  for (i = 0; i < bankLocalBank.ContractPage.Count; ++i) {
    RaidsContract_t* contract = &bankLocalBank.ContractPage.Contracts[i];
    if (contract->Uid && bankContractMatchesRules(contract, 1u << ruleIdx))
      changed += bankUpdateContractCountValue(contract, op, value);
  }
  return changed;
}

//--------------------------------------------------------------------------
u32 bankContractsGetPartySize(void)
{
  // raid runs keep their starting party size; hub previews follow the live roster
  int partySize = 0;
  if (!isOnHubWorld() && MapConfig.State && MapConfig.State->MissionType == RAIDS_MISSION_RAID
      && MapConfig.State->MissionPartySize > 0) {
    partySize = MapConfig.State->MissionPartySize;
  } else {
    GameSettings* settings = gameGetSettings();
    int i;
    for (i = 0; settings && i < GAME_MAX_PLAYERS; ++i)
      if ((s8)settings->PlayerClients[i] >= 0)
        ++partySize;
  }

  return partySize < 1 ? 1 : partySize > 5 ? 5 : partySize;
}

//--------------------------------------------------------------------------
void bankRequestContractsFromServer(void)
{
  if (!bankContracts.Request.MapFilename[0] && !bankContractsIsPendingPage())
    return;

  bankContracts.LastRequest = timerGetSystemTime();
  bankContracts.Requested = 1;

  void* connection = netGetLobbyServerConnection();
  if (!connection)
    return;

  bankContracts.Request.HostClientId = gameGetHostId();

  // give changed party-size previews a new request id
  u32 partySize = bankContractsGetPartySize();
  if (bankContracts.Request.PartySize != partySize) {
    bankContracts.Request.PartySize = partySize;
    bankContracts.Request.RequestId = ++bankContracts.NextRequestId;
  }

  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_RAIDS_CONTRACT_PAGE, sizeof(bankContracts.Request), &bankContracts.Request);
}

//--------------------------------------------------------------------------
int bankPublishContractRules(char* filename)
{
  char buffer[RAIDS_MAX_EXDATA_SIZE] __attribute__((aligned(4)));
  if (!PATCH_INTEROP || !PATCH_INTEROP->ReadCustomMapExtraData
      || !PATCH_INTEROP->GetCustomMapDefCount || !PATCH_INTEROP->GetCustomMapDef)
    return -1;

  void* connection = netGetLobbyServerConnection();
  if (!connection)
    return 0;

  int length = PATCH_INTEROP->ReadCustomMapExtraData(filename, buffer, sizeof(buffer), CUSTOM_MODE_RAIDS);
  struct RaidsCustomMapExtraData* extra = (struct RaidsCustomMapExtraData*)buffer;
  if (length < (int)sizeof(*extra) || extra->RaidsVersion != RAIDS_VERSION
      || extra->MissionType < RAIDS_MISSION_HUB || extra->MissionType > RAIDS_MISSION_MINIGAME
      || extra->ContractRulesCount > RAIDS_CONTRACT_MAX_RULES
      || extra->ContractRulesOffset < sizeof(*extra) || (extra->ContractRulesOffset & 3)
      || extra->ContractRulesOffset > length)
    return -1;

  // validate the entire table before publishing any page
  int ruleSizes[RAIDS_CONTRACT_MAX_RULES];
  int cursor = extra->ContractRulesOffset;
  int i;
  for (i = 0; i < extra->ContractRulesCount; ++i) {
    if (length - cursor < sizeof(struct RaidsContractRuleHeader))
      return -1;

    struct RaidsContractRuleHeader* header = (struct RaidsContractRuleHeader*)(buffer + cursor);
    if (header->Type == RAIDS_CONTRACT_KILL || header->Type == RAIDS_CONTRACT_TASK) {
      ruleSizes[i] = sizeof(*header) + sizeof(struct RaidsCountContractRule);
    } else if (header->Type == RAIDS_CONTRACT_CLEAR) {
      ruleSizes[i] = sizeof(*header) + 5 * sizeof(RaidsContractDifficulty_t);
    } else {
      return -1;
    }

    if (length - cursor < ruleSizes[i])
      return -1;

    cursor += ruleSizes[i];
  }

  struct RaidsContractRuleUpload msg;
  memset(&msg, 0, sizeof(msg));
  msg.HostClientId = gameGetHostId();
  safe_strcpy(msg.MapFilename, filename, sizeof(msg.MapFilename));
  msg.TotalCount = extra->ContractRulesCount;
  msg.MissionType = extra->MissionType;

  // find the map display name
  for (i = 0; i < PATCH_INTEROP->GetCustomMapDefCount(); ++i) {
    CustomMapDef_t* def = PATCH_INTEROP->GetCustomMapDef(i);
    if (def && strncmp(def->Filename, filename, 64) == 0) {
      safe_strcpy(msg.MapName, def->Name, sizeof(msg.MapName));
      break;
    }
  }

  // pack whole rules into each upload page
  // send an empty page too so the server can clear old rules
  cursor = extra->ContractRulesOffset;
  do {
    int dataSize = 0;
    msg.Count = 0;
    while (msg.Offset + msg.Count < msg.TotalCount) {
      int size = ruleSizes[msg.Offset + msg.Count];
      if (dataSize + size > sizeof(msg.Data))
        break;

      dataSize += size;
      ++msg.Count;
    }

    memcpy(msg.Data, buffer + cursor, dataSize);
    if (netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
      CUSTOM_MSG_ID_RAIDS_UPDATE_MAP_CONTRACT_RULES_REQUEST,
      offsetof(struct RaidsContractRuleUpload, Data) + dataSize, &msg) != 0)
      return 0;

    msg.Offset += msg.Count;
    cursor += dataSize;
  } while (msg.Offset < msg.TotalCount);

  return 1;
}

//--------------------------------------------------------------------------
void bankSelectContractMap(char* filename, int difficulty, int pendingOffset)
{
  memset(&bankContracts.Request, 0, sizeof(bankContracts.Request));
  bankContracts.Request.RequestId = ++bankContracts.NextRequestId;
  bankContracts.Request.Difficulty = difficulty < 0 || difficulty > 4 ? 0 : difficulty;
  bankContracts.Request.PendingOffset = pendingOffset;
  if (filename) {
    safe_strcpy(bankContracts.Request.MapFilename, filename, sizeof(bankContracts.Request.MapFilename));
  }

  // let map selection settle before requesting another page
  bankContracts.HasPage = 0;
  bankContracts.Requested = 0;
  bankContracts.RequestDelay = bankContracts.Request.MapFilename[0] ? 6 : 0;
}

//--------------------------------------------------------------------------
void bankSelectPendingContracts(int offset)
{
  bankSelectContractMap(NULL, 0, offset < 0 ? 0 : offset);
  bankContracts.Request.Flags = RAIDS_CONTRACT_REQUEST_PENDING;
  bankContracts.RequestDelay = 6;
}

//--------------------------------------------------------------------------
void bankProgressionContracts(u32 completed)
{
  if (!MapConfig.State || !MapConfig.Functions.ModeProgressionContractsFunc) return;
  MapConfig.Functions.ModeProgressionContractsFunc(completed);
}

//--------------------------------------------------------------------------
int bankOnContractPageRemote(void* connection, void* data)
{
  RaidsContractPage_t* page = (RaidsContractPage_t*)data;
  bankProgressionContracts(page->CompletedCount);
  RaidsContractPage_t* current = &bankLocalBank.ContractPage;
  if (page->RequestId != bankContracts.Request.RequestId || page->Count > 3 || page->Difficulty > 4
      || strncmp(page->MapFilename, bankContracts.Request.MapFilename, 64) != 0)
    return sizeof(*page);

  // ignore snapshots older than the board already in use
  if (bankContracts.HasPage && page->BoardId == current->BoardId && page->Sequence < current->Sequence)
    return sizeof(*page);

  // retain host edits made since the last successful send
  RaidsContractPage_t previous = *current;
  struct RaidsContractProgress previousSent[3];
  memcpy(previousSent, bankContracts.Sent, sizeof(previousSent));
  int merge = bankContracts.HasPage && gameAmIHost() && !bankContractsIsPendingPage() && previous.BoardId == page->BoardId;

  memcpy(current, page, sizeof(*page));
  current->MapFilename[63] = 0;
  current->MapName[31] = 0;

  int i;
  for (i = 0; i < 3; ++i) {
    current->Contracts[i].Name[31] = 0;
    bankContracts.Sent[i].ContractUid = current->Contracts[i].Uid;
    bankContracts.Sent[i].Flags = current->Contracts[i].Flags;

    if (current->Contracts[i].Type == RAIDS_CONTRACT_KILL || current->Contracts[i].Type == RAIDS_CONTRACT_TASK) {
      bankContracts.Sent[i].Count = *bankGetContractCountValue(&current->Contracts[i]);
    } else if (current->Contracts[i].Type == RAIDS_CONTRACT_CLEAR) {
      bankContracts.Sent[i].CompletedTimeMs = current->Contracts[i].Completion.CompletedTimeMs;
    }

    // preserve unsent host progress when a snapshot arrives
    // guests use the snapshot directly to discard incorrect predictions
    if (merge) {
      int j;
      for (j = 0; j < 3; ++j) {
        RaidsContract_t* old = &previous.Contracts[j];
        RaidsContract_t* target = &current->Contracts[i];
        if (!target->Uid || target->Uid != old->Uid || target->Type != old->Type
            || (target->Flags & RAIDS_CONTRACT_EXPIRED))
          continue;

        if (target->Type == RAIDS_CONTRACT_KILL || target->Type == RAIDS_CONTRACT_TASK) {
          u32* count = bankGetContractCountValue(target);
          u32 oldCount = *bankGetContractCountValue(old);
          u32 targetCount = bankGetContractTargetCount(target);

          // preserve unsent increases and decreases unless the server confirmed completion
          if (!(target->Flags & RAIDS_CONTRACT_COMPLETE)
              && (previous.Sequence >= page->Sequence || oldCount != previousSent[j].Count)) {
            *count = oldCount;
          }
          target->Flags |= old->Flags & RAIDS_CONTRACT_TASK_STARTED;
          if (targetCount && *count >= targetCount) {
            target->Flags |= RAIDS_CONTRACT_COMPLETE;
          }
        } else if (target->Type == RAIDS_CONTRACT_CLEAR) {
          if (!target->Completion.CompletedTimeMs && old->Completion.CompletedTimeMs) {
            target->Completion.CompletedTimeMs = old->Completion.CompletedTimeMs;
            target->CompletedDifficulty = old->CompletedDifficulty;
          }
          if (target->Completion.CompletedTimeMs)
            target->Flags |= RAIDS_CONTRACT_COMPLETE;
        }
      }
    }
  }

  bankContracts.DirtyTicks = 0;
  bankContracts.LastTick = timerGetSystemTime();
  bankContracts.HasPage = 1;
  bankContracts.Requested = 0;
  bankContracts.LastRequest = 0;
  return sizeof(*page);
}

//--------------------------------------------------------------------------
int bankOnContractProgressRemote(void* connection, void* data)
{
  struct RaidsContractProgressResponse* response = data;
  struct RaidsUpdateContractStatsRequest* msg = &response->Progress;
  bankProgressionContracts(response->CompletedCount);
  RaidsContractPage_t* page = &bankLocalBank.ContractPage;
  if (!bankContracts.HasPage || msg->BoardId != page->BoardId || msg->OwnerAccountId != page->OwnerAccountId
      || msg->HostClientId != gameGetHostId() || msg->Sequence < page->Sequence || msg->Count > 3)
    return sizeof(*response);
  if (!gameAmIHost() && msg->Sequence == page->Sequence)
    return sizeof(*response);

  // match entries by uid because the server may have replaced an offer
  page->Sequence = msg->Sequence;
  int i, j, completed = 0;
  for (i = 0; i < msg->Count; ++i) {
    struct RaidsContractProgress* stat = &msg->Contracts[i];
    for (j = 0; j < page->Count; ++j) {
      RaidsContract_t* contract = &page->Contracts[j];
      if (contract->Uid != stat->ContractUid)
        continue;

      // expired progress replaces local predictions and must not be sent again
      if ((stat->Flags & RAIDS_CONTRACT_EXPIRED) && !(stat->Flags & RAIDS_CONTRACT_COMPLETE)) {
        if (contract->Type == RAIDS_CONTRACT_KILL || contract->Type == RAIDS_CONTRACT_TASK) {
          *bankGetContractCountValue(contract) = stat->Count;
        } else if (contract->Type == RAIDS_CONTRACT_CLEAR) {
          contract->Completion.CompletedTimeMs = stat->CompletedTimeMs;
        }
        contract->Flags = stat->Flags;
        contract->RemainingSeconds = 0;
        bankContracts.Sent[j] = *stat;
        continue;
      }

      if (!(contract->Flags & RAIDS_CONTRACT_CLAIMABLE) && (stat->Flags & RAIDS_CONTRACT_CLAIMABLE))
        completed = 1;

      if (contract->Type == RAIDS_CONTRACT_KILL || contract->Type == RAIDS_CONTRACT_TASK) {
        u32* count = bankGetContractCountValue(contract);

        // keep unsent host edits until the server confirms completion
        if ((stat->Flags & RAIDS_CONTRACT_COMPLETE) || !gameAmIHost() || *count == bankContracts.Sent[j].Count)
          *count = stat->Count;
      } else if (contract->Type == RAIDS_CONTRACT_CLEAR) {
        if (!contract->Completion.CompletedTimeMs)
          contract->Completion.CompletedTimeMs = stat->CompletedTimeMs;
      }

      // guests take the server state; the host retains unsent completion flags
      if (gameAmIHost()) {
        contract->Flags |= stat->Flags;
      } else {
        contract->Flags = stat->Flags;
      }
      if (contract->Type == RAIDS_CONTRACT_CLEAR && stat->Difficulty >= 0 && stat->Difficulty < 5) {
        contract->CompletedDifficulty = stat->Difficulty;
      }
    }
  }

  // notify completion only after the server confirms a claimable reward
  if (completed) {
    playUpgradeSound(playerGetFromSlot(0));
    pushSnack(0, "Party contract completed", 240);
    bankRequestContractsFromServer();
  }

  return sizeof(*response);
}

//--------------------------------------------------------------------------
int bankOnContractActionRemote(void* connection, void* data)
{
  u32* header = data;
  u32 requestId = header[0];
  u32 contractUid = header[1];
  u32 result = header[2];

  // status queries do not replace the selected board or change the account
  if (result == RAIDS_CONTRACT_RESULT_STATUS) {
    struct RaidsContractStatusResponse* status = data;
    if (status->RequestId == bankContracts.StatusRequestId) {
      bankContracts.Status = *status;
      bankContracts.HasStatus = 1;
      bankProgressionContracts(status->CompletedCount);
    }
    return sizeof(*status);
  }

  // the server marks eligible receipts before asking each member to collect
  if (!requestId && contractUid && result == 2) {
    if (bankContracts.Action.Action == RAIDS_CONTRACT_ACTION_CLAIM_PARTY_REWARDS
        && contractUid <= bankContracts.Action.ContractUid)
      return sizeof(bankLocalBank.Account) + 12;
    if (contractUid > bankContracts.PartyClaimPending)
      bankContracts.PartyClaimPending = contractUid;
    return sizeof(bankLocalBank.Account) + 12;
  }

  // only the outstanding action may replace the account snapshot
  if (!bankContracts.ActionPending || requestId != bankContracts.Action.RequestId
      || contractUid != bankContracts.Action.ContractUid)
    return sizeof(bankLocalBank.Account) + 12;

  int processAll = bankContracts.Action.Action == RAIDS_CONTRACT_ACTION_PROCESS_ALL;
  int refreshExpired = bankContracts.Action.Action == RAIDS_CONTRACT_ACTION_REFRESH_EXPIRED;
  int claimed = processAll || bankContracts.Action.Action == RAIDS_CONTRACT_ACTION_CLAIM
    || bankContracts.Action.Action == RAIDS_CONTRACT_ACTION_CLAIM_PARTY_REWARDS;
  bankContracts.LastAction = 0;

  // refresh local account and class progress after the claim response
  if (claimed) {
    RaidsPlayerAccount_t local = bankLocalBank.Account;
    RaidsPlayerAccount_t* before = &bankContracts.AccountBeforeAction;
    memcpy(&bankLocalBank.Account, (char*)data + 12, sizeof(bankLocalBank.Account));

    // summarize only the confirmed payout before merging local changes
    if (processAll) {
      RaidsPlayerAccount_t* account = &bankLocalBank.Account;
      if (result & RAIDS_CONTRACT_RESULT_SUCCESS) {
        if (result & RAIDS_CONTRACT_RESULT_CLAIMED) {
          rewardsShowPopup(
            account->Bolts > before->Bolts ? account->Bolts - before->Bolts : 0,
            account->Experience > before->Experience ? account->Experience - before->Experience : 0,
            account->WeaponExperience > before->WeaponExperience ? account->WeaponExperience - before->WeaponExperience : 0,
            account->Dreadpoints > before->Dreadpoints ? account->Dreadpoints - before->Dreadpoints : 0, NULL);
        }
        if (result & RAIDS_CONTRACT_RESULT_REFRESHED)
          pushSnack(0, "Expired contracts refreshed", 180);
      } else {
        pushSnack(0, "Unable to process DreadZone Contracts", 180);
      }
    }

    // report the confirmed payout separately from already-counted in-flight local earnings
    RaidsPlayerAccount_t* awarded = &bankLocalBank.Account;
    bankProgressionReward(RAIDS_PROGRESSION_BOLTS_EARNED, awarded->Bolts > before->Bolts ? awarded->Bolts - before->Bolts : 0);
    bankProgressionReward(RAIDS_PROGRESSION_HERO_XP, awarded->Experience > before->Experience ? awarded->Experience - before->Experience : 0);
    bankProgressionReward(RAIDS_PROGRESSION_DREAD_POINTS, awarded->Dreadpoints > before->Dreadpoints ? awarded->Dreadpoints - before->Dreadpoints : 0);
    bankProgressionRewardsSuppressed = 1;

    // retain combat rewards and spending while the claim was in flight
    u64 dreadpoints = bankLocalBank.Account.Dreadpoints;
    if (local.Experience > before->Experience)
      bankAddXP(local.Experience - before->Experience);
    if (local.WeaponExperience > before->WeaponExperience)
      bankAddWeaponXP(local.WeaponExperience - before->WeaponExperience);
    int i;
    for (i = 0; i < BANK_MAX_CLASSES; ++i) {
      if (local.ClassXp[i] > before->ClassXp[i])
        bankAddDreadpoints(local.ClassXp[i] - before->ClassXp[i], i);
    }

    // merge the full dreadpoints delta independently of capped class xp
    u64 earned = local.Dreadpoints > before->Dreadpoints ? local.Dreadpoints - before->Dreadpoints : 0;
    bankLocalBank.Account.Dreadpoints = safeAddU64(dreadpoints, earned);

    s64 bolts = (s64)bankLocalBank.Account.Bolts + (s64)local.Bolts - (s64)before->Bolts;
    bankLocalBank.Account.Bolts = bolts < 0 ? 0 : bolts > (u32)-1 ? (u32)-1 : (u32)bolts;

    bankLocalBank.Account.EquippedClass = local.EquippedClass;
    bankProgressionRewardsSuppressed = 0;

    bankUpdateLocalState(playerGetFromSlot(0));
    bankRequestEquippedClassProgressFromServer();
    bankRequestAllClassProgressFromServer();
  }

  // only a successful host refresh consumes this client's session refresh
  if (refreshExpired && (result & RAIDS_CONTRACT_RESULT_SUCCESS) && MapConfig.State && gameAmIHost())
    MapConfig.State->ContractsRefreshed = 1;

  bankContracts.ActionPending = 0;
  if (claimed)
    bankSendAccountToServer();

  bankContracts.HasStatus = 0;
  bankRequestContractStatus();

  // get latest contracts from server
  bankRequestContractsFromServer();

  // push snack
  char* message = claimed ? "Contract reward claimed" : "Expired contract dismissed";
#if DEBUG
  if (bankContracts.RerollPending)
    message = "Contract rerolled";
  bankContracts.RerollPending = 0;
#endif
  if (result && !processAll && !refreshExpired)
    pushSnack(0, message, 180);

  return sizeof(bankLocalBank.Account) + 12;
}

//--------------------------------------------------------------------------
void bankSendContractStatsToServer(void)
{
  if (!bankContracts.HasPage || !gameAmIHost() || isOnHubWorld()
      || !bankContracts.HasHost || bankContracts.HostClientId != gameGetHostId())
    return;

  RaidsContractPage_t* page = &bankLocalBank.ContractPage;

  // preserve the run's party size through failed sends and retries
  // a map has at most one completion contract
  int i;
  for (i = 0; i < page->Count; ++i) {
    RaidsContract_t* contract = &page->Contracts[i];
    if (contract->Type == RAIDS_CONTRACT_CLEAR && contract->Completion.CompletedTimeMs
        && !(contract->Flags & (RAIDS_CONTRACT_CLAIMABLE | RAIDS_CONTRACT_CLAIMED))
        && bankContracts.CompletionUid != contract->Uid) {
      bankContracts.CompletionUid = contract->Uid;
      bankContracts.CompletionPartySize = bankContractsGetPartySize();
    }
  }

  void* connection = netGetLobbyServerConnection();
  if (!connection || !page->BoardId)
    return;

  // only publish progress that has changed since the last send
  int dirty = 0;
  for (i = 0; i < page->Count; ++i) {
    RaidsContract_t* contract = &page->Contracts[i];
    if (((contract->Type == RAIDS_CONTRACT_KILL || contract->Type == RAIDS_CONTRACT_TASK)
          && bankContracts.Sent[i].Count != *bankGetContractCountValue(contract))
        || (contract->Type == RAIDS_CONTRACT_TASK
          && ((bankContracts.Sent[i].Flags ^ contract->Flags) & RAIDS_CONTRACT_TASK_STARTED))
        || (contract->Type == RAIDS_CONTRACT_CLEAR
          && bankContracts.Sent[i].CompletedTimeMs != contract->Completion.CompletedTimeMs)) {
      dirty = 1;
    }
  }
  if (!dirty)
    return;

  struct RaidsUpdateContractStatsRequest msg = {
    .BoardId = page->BoardId,
    .OwnerAccountId = page->OwnerAccountId,
    .Sequence = page->Sequence + 1,
    .Count = page->Count,
    .HostClientId = gameGetHostId()
  };

  for (i = 0; i < page->Count; ++i) {
    RaidsContract_t* contract = &page->Contracts[i];
    msg.Contracts[i].ContractUid = contract->Uid;

    if (contract->Type == RAIDS_CONTRACT_KILL || contract->Type == RAIDS_CONTRACT_TASK) {
      msg.Contracts[i].Count = *bankGetContractCountValue(contract);
    } else if (contract->Type == RAIDS_CONTRACT_CLEAR) {
      msg.Contracts[i].CompletedTimeMs = contract->Completion.CompletedTimeMs;
    }

    msg.Contracts[i].Flags = contract->Flags;
    msg.Contracts[i].Difficulty = contract->Type == RAIDS_CONTRACT_CLEAR ? contract->CompletedDifficulty : -1;
    msg.Contracts[i].PartySize = contract->Type == RAIDS_CONTRACT_CLEAR
      && contract->Uid == bankContracts.CompletionUid ? bankContracts.CompletionPartySize : 0;
  }

  bankContracts.DirtyTicks = 0;
  if (netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_RAIDS_CONTRACT_PROGRESS, sizeof(msg), &msg) != 0) {
    bankContracts.RetryTicks = TPS;
    return;
  }

  page->Sequence = msg.Sequence;
  memcpy(bankContracts.Sent, msg.Contracts, sizeof(bankContracts.Sent));
}

//--------------------------------------------------------------------------
void bankSendContractAction(RaidsContract_t* contract, enum RaidsContractAction action)
{
  if (bankHasPendingAccountAction())
    return;

  // claims need a loaded account; single-contract actions also need a hub board
  int partyClaim = action == RAIDS_CONTRACT_ACTION_CLAIM_PARTY_REWARDS;
  int processAll = action == RAIDS_CONTRACT_ACTION_PROCESS_ALL;
  int refreshExpired = action == RAIDS_CONTRACT_ACTION_REFRESH_EXPIRED;
  if (refreshExpired && !gameAmIHost()) return;

  if ((processAll || partyClaim || action == RAIDS_CONTRACT_ACTION_CLAIM)
      && (!bankGetHasAccount() || bankHasPendingAccountRequest()))
    return;

  if (partyClaim || processAll || refreshExpired) {
    if (processAll && !isOnHubWorld())
      return;
  } else if (!contract || !contract->Uid || !bankContracts.HasPage || !isOnHubWorld())
    return;

  // validate the selected action before changing request state
  if (action == RAIDS_CONTRACT_ACTION_CLAIM) {
    if (!(contract->Flags & RAIDS_CONTRACT_CLAIMABLE))
      return;
  } else if (action == RAIDS_CONTRACT_ACTION_DISMISS_EXPIRED) {
    if (!gameAmIHost() || bankContractsIsPendingPage() || contract->OwnerAccountId != bankLocalBank.ContractPage.OwnerAccountId
        || contract->RemainingSeconds || (contract->Flags & RAIDS_CONTRACT_COMPLETE))
      return;
#if DEBUG
  } else if (action == RAIDS_CONTRACT_ACTION_REROLL) {
    if (!gameAmIHost() || bankContractsIsPendingPage() || contract->OwnerAccountId != bankLocalBank.ContractPage.OwnerAccountId)
      return;
#endif
  } else if (!partyClaim && !processAll && !refreshExpired) {
    return;
  }

  void* connection = netGetLobbyServerConnection();
  if (!connection)
    return;

  // save the current account before the server applies a claim reward
  if (action == RAIDS_CONTRACT_ACTION_CLAIM || partyClaim || processAll) {
    bankContracts.AccountBeforeAction = bankLocalBank.Account;
    bankSendAccountToServer();
  }
#if DEBUG
  bankContracts.RerollPending = action == RAIDS_CONTRACT_ACTION_REROLL;
  // reuse server-side replacement while preserving request tracking and retries
  if (bankContracts.RerollPending)
    action = RAIDS_CONTRACT_ACTION_DISMISS_EXPIRED;
#endif

  // retain the full request for retries until its response arrives
  bankContracts.Action = (struct RaidsActionContractRequest){
    .ContractUid = processAll || refreshExpired ? 0 : partyClaim ? bankContracts.PartyClaimPending : contract->Uid,
    .OwnerAccountId = partyClaim || processAll || refreshExpired ? 0 : contract->OwnerAccountId,
    .RequestId = ++bankContracts.NextRequestId,
    .Action = action,
    .HostClientId = gameGetHostId()
  };

  bankContracts.ActionPending = 1;
  if (partyClaim)
    bankContracts.PartyClaimPending = 0;
  bankContracts.LastAction = timerGetSystemTime();

  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_RAIDS_CONTRACT_ACTION, sizeof(bankContracts.Action), &bankContracts.Action);
}

//--------------------------------------------------------------------------
int bankProcessContracts(void)
{
  if (!MapConfig.State || !isOnHubWorld() || bankHasPendingAccountAction())
    return 0;

  bankSendContractAction(NULL, RAIDS_CONTRACT_ACTION_PROCESS_ALL);
  if (!bankContracts.ActionPending)
    return 0;

  bankContracts.HasStatus = 0;
  bankContracts.StatusRequestId = 0;
  return 1;
}

//--------------------------------------------------------------------------
void bankClaimContract(RaidsContract_t* contract)
{
  bankSendContractAction(contract, RAIDS_CONTRACT_ACTION_CLAIM);
}

//--------------------------------------------------------------------------
void bankDismissExpiredContract(RaidsContract_t* contract)
{
  bankSendContractAction(contract, RAIDS_CONTRACT_ACTION_DISMISS_EXPIRED);
}

#if DEBUG
//--------------------------------------------------------------------------
void bankRerollContract(RaidsContract_t* contract)
{
  bankSendContractAction(contract, RAIDS_CONTRACT_ACTION_REROLL);
}
#endif

//--------------------------------------------------------------------------
void bankContractsTick(void)
{
  if (!MapConfig.State)
    return;

  // discard guest predictions before a promoted host can publish progress
  if (bankContracts.HasHost && bankContracts.HostClientId != gameGetHostId()) {
    bankContracts.PublishedMapFilename[0] = 0;
    bankContracts.HasPage = 0;
    bankContracts.HasStatus = 0;
    bankContracts.StatusRequestId = 0;
    bankContracts.LastStatusRequest = 0;

    char filename[64];
    safe_strcpy(filename, bankContracts.Request.MapFilename, sizeof(filename));
    if (bankContractsIsPendingPage())
      bankSelectPendingContracts(bankContracts.Request.PendingOffset);
    else
      bankSelectContractMap(filename, bankContracts.Request.Difficulty, bankContracts.Request.PendingOffset);
  }
  bankContracts.HostClientId = gameGetHostId();
  bankContracts.HasHost = 1;

  long now = timerGetSystemTime();
  if (bankContracts.RetryTicks)
    --bankContracts.RetryTicks;

  // a demoted host must stop retrying its pending refresh
  int isHost = gameAmIHost();
  if (!isHost && bankContracts.ActionPending && bankContracts.Action.Action == RAIDS_CONTRACT_ACTION_REFRESH_EXPIRED)
    bankContracts.ActionPending = 0;

  // guests leave the session refresh available until they become host
  if (isHost && !MapConfig.State->ContractsRefreshed && !bankHasPendingAccountAction())
    bankSendContractAction(NULL, RAIDS_CONTRACT_ACTION_REFRESH_EXPIRED);

  // keep clank's prompt current without changing the contract browser
  if (isOnHubWorld() && !bankContracts.ActionPending
      && (!bankContracts.LastStatusRequest || (now - bankContracts.LastStatusRequest) / SYSTEM_TIME_TICKS_PER_MS >= 5000))
    bankRequestContractStatus();

  // defer collection until any other account-changing action has finished
  if (bankContracts.PartyClaimPending && !bankHasPendingAccountAction()) {
    bankSendContractAction(NULL, RAIDS_CONTRACT_ACTION_CLAIM_PARTY_REWARDS);
  }

  // select empty maps too so old boards and server rules are cleared
  if (!bankContracts.Initialized && MapConfig.State->CurrentMapDef && !isOnHubWorld()) {
    bankSelectContractMap(MapConfig.State->CurrentMapDef->Filename, MapConfig.State->DifficultyStars, 0);
    bankContracts.Initialized = 1;
  }

  // publish map rules before requesting the board, including first-time visits
  if (bankContracts.RequestDelay && --bankContracts.RequestDelay == 0) {
    if (bankContracts.Request.MapFilename[0]
        && strncmp(bankContracts.PublishedMapFilename, bankContracts.Request.MapFilename, 64) != 0) {
      int published = bankPublishContractRules(bankContracts.Request.MapFilename);
      if (published == 0) {
        bankContracts.RequestDelay = TPS;
        return;
      }
      if (published < 0) {
        memset(&bankLocalBank.ContractPage, 0, sizeof(bankLocalBank.ContractPage));
        safe_strcpy(bankLocalBank.ContractPage.MapName, "Invalid contract rules", 32);
        bankContracts.HasPage = 1;
        return;
      }

      safe_strcpy(bankContracts.PublishedMapFilename, bankContracts.Request.MapFilename,
        sizeof(bankContracts.PublishedMapFilename));
    }
    bankRequestContractsFromServer();
  }

  // refresh active previews when the roster changes
  if (bankContracts.HasPage && !bankContracts.Requested && !bankContracts.ActionPending
      && !bankContracts.RequestDelay && !bankContractsIsPendingPage()
      && bankContracts.Request.PartySize != bankContractsGetPartySize()) {
    bankRequestContractsFromServer();
  }

  // retry unanswered requests without polling an idle board
  if (bankContracts.Requested && (now - bankContracts.LastRequest) / SYSTEM_TIME_TICKS_PER_MS > 5000) {
    bankRequestContractsFromServer();
  }
  if (bankContracts.ActionPending && (now - bankContracts.LastAction) / SYSTEM_TIME_TICKS_PER_MS > 5000) {
    void* connection = netGetLobbyServerConnection();
    if (connection) {
      bankContracts.Action.HostClientId = gameGetHostId();
      netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
        CUSTOM_MSG_ID_RAIDS_CONTRACT_ACTION, sizeof(bankContracts.Action), &bankContracts.Action);
    }
    bankContracts.LastAction = now;
  }

  // count down expiration locally between server updates
  if (bankContracts.HasPage && bankContracts.LastTick && (now - bankContracts.LastTick) / SYSTEM_TIME_TICKS_PER_MS >= 1000) {
    int seconds = (now - bankContracts.LastTick) / SYSTEM_TIME_TICKS_PER_MS / 1000;
    int i;
    for (i = 0; i < 3; ++i) {
      RaidsContract_t* contract = &bankLocalBank.ContractPage.Contracts[i];
      contract->RemainingSeconds = contract->RemainingSeconds > seconds ? contract->RemainingSeconds - seconds : 0;
      if (contract->Uid && !contract->RemainingSeconds && !(contract->Flags & RAIDS_CONTRACT_COMPLETE)) {
        contract->Flags |= RAIDS_CONTRACT_EXPIRED;
      }
    }
    bankContracts.LastTick += seconds * 1000L * SYSTEM_TIME_TICKS_PER_MS;
  }
  if (!bankContracts.LastTick)
    bankContracts.LastTick = now;

  // batch host progress every three seconds and flush completion immediately
  if (bankContracts.HasPage && gameAmIHost() && !isOnHubWorld() && !bankContracts.RetryTicks) {
    int i, dirty = 0;
    for (i = 0; i < bankLocalBank.ContractPage.Count; ++i) {
      RaidsContract_t* contract = &bankLocalBank.ContractPage.Contracts[i];
      if (((contract->Type == RAIDS_CONTRACT_KILL || contract->Type == RAIDS_CONTRACT_TASK)
            && *bankGetContractCountValue(contract) != bankContracts.Sent[i].Count)
          || (contract->Type == RAIDS_CONTRACT_TASK
            && ((bankContracts.Sent[i].Flags ^ contract->Flags) & RAIDS_CONTRACT_TASK_STARTED))
          || (contract->Type == RAIDS_CONTRACT_CLEAR
            && contract->Completion.CompletedTimeMs != bankContracts.Sent[i].CompletedTimeMs)) {
        dirty = 1;
        if (contract->Flags & RAIDS_CONTRACT_COMPLETE) {
          bankSendContractStatsToServer();
          break;
        }
      }
    }
    if (dirty && ++bankContracts.DirtyTicks >= 3 * TPS)
      bankSendContractStatsToServer();
  }
}

//--------------------------------------------------------------------------
void bankContractsInit(void)
{
  memset(&bankContracts, 0, sizeof(bankContracts));

  netInstallCustomMsgHandler(CUSTOM_MSG_ID_RAIDS_CONTRACT_PAGE, &bankOnContractPageRemote);
  netInstallCustomMsgHandler(CUSTOM_MSG_ID_RAIDS_CONTRACT_PROGRESS, &bankOnContractProgressRemote);
  netInstallCustomMsgHandler(CUSTOM_MSG_ID_RAIDS_CONTRACT_ACTION, &bankOnContractActionRemote);
}

//--------------------------------------------------------------------------
void bankContractsCleanup(void)
{
  netUninstallCustomMsgHandler(CUSTOM_MSG_ID_RAIDS_CONTRACT_PAGE, &bankOnContractPageRemote);
  netUninstallCustomMsgHandler(CUSTOM_MSG_ID_RAIDS_CONTRACT_PROGRESS, &bankOnContractProgressRemote);
  netUninstallCustomMsgHandler(CUSTOM_MSG_ID_RAIDS_CONTRACT_ACTION, &bankOnContractActionRemote);
}
