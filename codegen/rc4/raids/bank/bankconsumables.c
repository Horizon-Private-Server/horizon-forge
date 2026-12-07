/***************************************************
 * FILENAME :    bankconsumables.c
 *
 * DESCRIPTION :
 *      Handles consumable purchases and active effect timers.
 */

#include <tamtypes.h>
#include <libdl/game.h>
#include <libdl/net.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/ui.h>

#include "bank/bankconsumables.h"
#include "common.h"
#include "game.h"
#include "utils.h"

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct RaidsConsumableRequest
{
  u32 Action;
  u32 Argument;
  u32 RequestId;
  u32 ReplyAddress;
  u32 AccountSize;
  u32 Bolts;
  u32 Count;
};

struct RaidsConsumableReply
{
  u32 RequestId;
  u32 Result;
  u32 Bolts;
  RaidsPlayerConsumables_t Consumables;
  u32 Counts[RAIDS_CONSUMABLE_COUNT];
};

typedef char RaidsConsumableRequestSizeCheck[sizeof(struct RaidsConsumableRequest) == 28 ? 1 : -1];
typedef char RaidsConsumableReplySizeCheck[sizeof(struct RaidsConsumableReply) == (4 + 2 * RAIDS_CONSUMABLE_COUNT) * sizeof(u32) ? 1 : -1];
typedef char RaidsConsumableReplyPayloadSizeCheck[sizeof(struct RaidsConsumableReply) <= 504 ? 1 : -1];

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
static const int bankConsumableItemTypes[RAIDS_CONSUMABLE_COUNT] = {
  [RAIDS_CONSUMABLE_SALVAGERS_SIGNAL] = RAIDS_MISC_ITEM_SALVAGERS_SIGNAL,
  [RAIDS_CONSUMABLE_FORTUNES_FAVOR] = RAIDS_MISC_ITEM_FORTUNES_FAVOR,
  [RAIDS_CONSUMABLE_DOUBLE_XP] = RAIDS_MISC_ITEM_DOUBLE_XP,
};

struct RaidsConsumableRequest bankConsumableRequest;
struct RaidsConsumableReply bankConsumableReply;
int bankHasConsumableTimers;
int bankHasConsumables;
int bankConsumablePending;
u32 bankConsumableCounts[RAIDS_CONSUMABLE_COUNT];
long bankConsumableLastSend;
long bankConsumableLastTick;
u32 bankConsumablePendingElapsedMs;

//--------------------------------------------------------------------------
int bankGetConsumableType(int itemType)
{
  int i;
  for (i = 0; i < RAIDS_CONSUMABLE_COUNT; ++i) {
    if (bankConsumableItemTypes[i] && bankConsumableItemTypes[i] == itemType) return i;
  }
  return -1;
}

//--------------------------------------------------------------------------
int bankItemIsConsumable(RaidsInventoryItem_t* item)
{
  return bankItemIsMisc(item) && bankGetConsumableType(item->MiscData.Type) >= 0;
}

//--------------------------------------------------------------------------
u32 bankGetConsumableRemainingMs(int itemType)
{
  int type = bankGetConsumableType(itemType);
  if (!bankHasConsumableTimers || type < 0) return 0;
  return bankGetLocalBank()->Consumables.RemainingMs[type];
}

//--------------------------------------------------------------------------
char* bankGetConsumableDescription(int type)
{
  switch (type) {
    case RAIDS_MISC_ITEM_DOUBLE_XP:
      return "Reserved for alpha tester rewards. Purchasing and activation are not available yet.";
    case RAIDS_MISC_ITEM_SALVAGERS_SIGNAL:
      return "Double enemy loot drop chance for 30 minutes.";
    case RAIDS_MISC_ITEM_FORTUNES_FAVOR:
      return "Enemy and completion loot roll quality twice and keep the better result.";
  }

  return "";
}

//--------------------------------------------------------------------------
int bankGetHasConsumables(void)
{
  return bankHasConsumables;
}

//--------------------------------------------------------------------------
int bankConsumableActionPending(void)
{
  return bankConsumablePending;
}

//--------------------------------------------------------------------------
u32 bankGetConsumableCount(int type)
{
  int consumableType = bankGetConsumableType(type);
  return bankHasConsumables && consumableType >= 0 ? bankConsumableCounts[consumableType] : 0;
}

//--------------------------------------------------------------------------
int bankCanConsume(int type)
{
  if (!bankGetHasAccount() || !bankHasConsumableTimers || !isOnHubWorld() || !bankGetConsumableCount(type)
      || bankHasPendingAccountAction()) return 0;

  int consumableType = bankGetConsumableType(type);
  if (consumableType < 0 || consumableType == RAIDS_CONSUMABLE_DOUBLE_XP) return 0;
  u32 remaining = bankGetConsumableRemainingMs(type);

  return remaining <= RAIDS_CONSUMABLE_MAX_DURATION_MS - RAIDS_CONSUMABLE_DURATION_MS;
}

//--------------------------------------------------------------------------
void bankSendConsumableAction(void)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  bankConsumableLastSend = timerGetSystemTime();
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_RAIDS_CONSUMABLE_ACTION, sizeof(bankConsumableRequest), &bankConsumableRequest);
}

//--------------------------------------------------------------------------
int bankConsumableAction(int action, u32 argument, u32 price)
{
  if (!bankGetHasAccount() || bankHasPendingAccountRequest() || bankHasPendingAccountAction()
      || !netGetLobbyServerConnection()) return 0;
  if (action != RAIDS_CONSUMABLE_GET_STATUS && (shouldCloseHubMenu() || !bankHasConsumableTimers)) return 0;

  RaidsPlayerAccount_t* account = &bankGetLocalBank()->Account;
  int type = bankGetConsumableType(argument);
  if (action == RAIDS_CONSUMABLE_BUY) {
    if (type < 0 || type == RAIDS_CONSUMABLE_DOUBLE_XP) return 0;
    if (!bankHasConsumables || !price || bankGetBolts() < price) return 0;
    if (bankConsumableCounts[type] == (u32)-1) return 0;
  } else if (action == RAIDS_CONSUMABLE_ACTIVATE) {
    if (!bankCanConsume(argument)) return 0;
  } else if (action != RAIDS_CONSUMABLE_GET_STATUS) {
    return 0;
  }

  // account snapshots carry the wallet, never the effect timers
  if (action != RAIDS_CONSUMABLE_GET_STATUS) bankSendAccountToServer();
  if (action == RAIDS_CONSUMABLE_BUY) {
    if (!bankSpendBolts(price)) return 0;
    ++bankConsumableCounts[type];
  }
  memset(&bankConsumableReply, 0, sizeof(bankConsumableReply));

  u32 previousId = bankConsumableRequest.RequestId;
  bankConsumableRequest.Action = action;
  bankConsumableRequest.Argument = argument;
  bankConsumableRequest.RequestId = (u32)(timerGetSystemTime() / SYSTEM_TIME_TICKS_PER_MS);
  if (bankConsumableRequest.RequestId <= previousId) bankConsumableRequest.RequestId = previousId + 1;
  if (!bankConsumableRequest.RequestId) bankConsumableRequest.RequestId = 1;
  bankConsumableRequest.ReplyAddress = (u32)&bankConsumableReply;
  bankConsumableRequest.AccountSize = sizeof(RaidsPlayerAccount_t);
  bankConsumableRequest.Bolts = account->Bolts;
  bankConsumableRequest.Count = type >= 0 ? bankConsumableCounts[type] : 0;
  bankConsumablePendingElapsedMs = 0;
  bankConsumablePending = 1;
  if (action == RAIDS_CONSUMABLE_BUY) bankSendAccountToServer();
  bankSendConsumableAction();
  return 1;
}

//--------------------------------------------------------------------------
void bankRequestConsumables(void)
{
  bankHasConsumables = 0;
  bankConsumableAction(RAIDS_CONSUMABLE_GET_STATUS, 0, 0);
}

//--------------------------------------------------------------------------
void bankMergeConsumables(RaidsPlayerConsumables_t* remote)
{
  RaidsPlayerConsumables_t* local = &bankGetLocalBank()->Consumables;
  if (!bankHasConsumableTimers || (s32)(remote->Revision - local->Revision) > 0) {
    // account for wall time spent waiting for a snapshot or activation
    *local = *remote;
    int i;
    for (i = 0; i < RAIDS_CONSUMABLE_COUNT; ++i) {
      u32 remaining = local->RemainingMs[i];
      local->RemainingMs[i] = remaining > bankConsumablePendingElapsedMs ? remaining - bankConsumablePendingElapsedMs : 0;
    }
    bankHasConsumableTimers = 1;
  } else if (remote->Revision == local->Revision) {
    // a late reply can shorten timers, but cannot restore spent time
    int i;
    for (i = 0; i < RAIDS_CONSUMABLE_COUNT; ++i) {
      if (remote->RemainingMs[i] < local->RemainingMs[i]) local->RemainingMs[i] = remote->RemainingMs[i];
    }
  }
}

//--------------------------------------------------------------------------
void bankConsumablesTick(void)
{
  if (!MapConfig.State) return;
  RaidsPlayerConsumables_t* consumables = &bankGetLocalBank()->Consumables;

  // advance the local timers before applying any replies
  long now = timerGetSystemTime();
  int elapsed = bankConsumableLastTick ? (now - bankConsumableLastTick) / SYSTEM_TIME_TICKS_PER_MS : 0;
  if (!bankConsumableLastTick) bankConsumableLastTick = now;
  else if (elapsed > 0) bankConsumableLastTick += (long)elapsed * SYSTEM_TIME_TICKS_PER_MS;
  if (elapsed > 0) {
    if (bankConsumablePending) bankConsumablePendingElapsedMs += elapsed;
    if (bankHasConsumableTimers) {
      int i;
      for (i = 0; i < RAIDS_CONSUMABLE_COUNT; ++i) {
        u32 remaining = consumables->RemainingMs[i];
        consumables->RemainingMs[i] = remaining > (u32)elapsed ? remaining - elapsed : 0;
      }
    }
  }

  // replies update quantities and timers without replacing the locally managed wallet
  if (bankConsumablePending && bankConsumableReply.RequestId == bankConsumableRequest.RequestId) {
    bankMergeConsumables(&bankConsumableReply.Consumables);
    memcpy(bankConsumableCounts, bankConsumableReply.Counts, sizeof(bankConsumableCounts));
    bankHasConsumables = 1;
    bankConsumablePending = 0;
    if (bankConsumableRequest.Action != RAIDS_CONSUMABLE_GET_STATUS) {
      uiPlaySound(bankConsumableReply.Result ? UI_SOUND_ID_CONFIRM : UI_SOUND_ID_REJECT, 0);
      pushSnack(0, !bankConsumableReply.Result ? "Unable to update consumable"
        : bankConsumableRequest.Action == RAIDS_CONSUMABLE_ACTIVATE ? "Loot boost activated" : "Purchase complete", 180);
    }
  }

  if ((!bankHasConsumableTimers || !bankHasConsumables) && !bankConsumablePending)
    bankConsumableAction(RAIDS_CONSUMABLE_GET_STATUS, 0, 0);
  if (bankConsumablePending && timerGetSystemTime() - bankConsumableLastSend >= 2 * TIME_SECOND * SYSTEM_TIME_TICKS_PER_MS)
    bankSendConsumableAction();
}

//--------------------------------------------------------------------------
void bankConsumablesInit(void)
{
  // discard timer tracking and replies left by the previous map
  memset(&bankConsumableRequest, 0, sizeof(bankConsumableRequest));
  memset(&bankConsumableReply, 0, sizeof(bankConsumableReply));
  memset(bankConsumableCounts, 0, sizeof(bankConsumableCounts));
  bankHasConsumableTimers = 0;
  bankHasConsumables = 0;
  bankConsumablePending = 0;
  bankConsumableLastSend = 0;
  bankConsumableLastTick = 0;
  bankConsumablePendingElapsedMs = 0;
}
