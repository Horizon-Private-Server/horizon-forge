/***************************************************
 * FILENAME :    stats.c
 *
 * DESCRIPTION :
 *      Loads and saves map-defined persistent integer values.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <limits.h>
#include <stddef.h>
#include <libdl/net.h>
#include <libdl/string.h>
#include <libdl/time.h>

#include "stats.h"
#include "controller.h"
#include "game.h"
#include "utils.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define STATS_PAGE_SIZE (10)
#define STATS_MAX_PENDING_UPDATES (128)
#define STATS_SYNC_INTERVAL (3 * TIME_SECOND * SYSTEM_TIME_TICKS_PER_MS)
#define STATS_FETCH_RETRY_INTERVAL (2 * TIME_SECOND * SYSTEM_TIME_TICKS_PER_MS)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct RaidsStatUpdate
{
  s32 Value;
  char StorageKey[RAIDS_STAT_KEY_SIZE];
};

struct RaidsStatsRequest
{
  u32 ReplyAddress;
  u32 RequestId;
  u32 Write;
  u16 Offset;
  u16 Count;
  char MapFilename[64];
  struct RaidsStatUpdate Stats[STATS_PAGE_SIZE];
};

struct RaidsStatsReply
{
  u32 RequestId;
  u16 Offset;
  u16 Count;
  s32 Values[STATS_PAGE_SIZE];
};

struct RaidsStatState
{
  s32 InitialValue;
  s32 Value;
  s32 SentValue;
  u8 Ready;
};

struct RaidsStatPendingUpdate
{
  s32 Value;
  u8 StatIdx;
  u8 Op;
};

typedef char RaidsStatsRequestSizeCheck[sizeof(struct RaidsStatsRequest) == 440 ? 1 : -1];
typedef char RaidsStatsReplySizeCheck[sizeof(struct RaidsStatsReply) == 48 ? 1 : -1];

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct RaidsStatState statsState[RAIDS_MAX_STATS];
struct RaidsStatPendingUpdate statsPendingUpdates[STATS_MAX_PENDING_UPDATES];
struct RaidsStatsRequest statsRequest;
struct RaidsStatsReply statsReply;
long statsLastSend;
int statsPendingUpdateCount;
int statsFetching;
int statsNextPage;

//--------------------------------------------------------------------------
int statsUpdate(int statIdx, int op, s32 value)
{
  if (statIdx < 0 || statIdx >= mapStatCount || statIdx >= RAIDS_MAX_STATS
      || op < CONTROLLER_COUNTER_SET || op > CONTROLLER_COUNTER_MIN
      || (op == CONTROLLER_COUNTER_DIV && !value)) return 0;

  struct RaidsStatState* state = &statsState[statIdx];
  if (!state->Ready) {
    if (statsPendingUpdateCount >= STATS_MAX_PENDING_UPDATES) return 0;
    struct RaidsStatPendingUpdate* update = &statsPendingUpdates[statsPendingUpdateCount++];
    update->StatIdx = statIdx;
    update->Op = op;
    update->Value = value;
    return 1;
  }

  // evaluate in 64 bits so overflow and INT_MIN / -1 never invoke undefined behavior
  s64 next = state->Value;
  switch (op) {
    case CONTROLLER_COUNTER_SET: next = value; break;
    case CONTROLLER_COUNTER_ADD: next += value; break;
    case CONTROLLER_COUNTER_SUB: next -= value; break;
    case CONTROLLER_COUNTER_MUL: next *= value; break;
    case CONTROLLER_COUNTER_DIV: next /= value; break;
    case CONTROLLER_COUNTER_MAX: if (next < value) next = value; break;
    case CONTROLLER_COUNTER_MIN: if (next > value) next = value; break;
  }
  state->Value = next < INT_MIN ? INT_MIN : next > INT_MAX ? INT_MAX : (s32)next;

  // an unchanged host value must still replay on clients with different values
  return 1;
}

//--------------------------------------------------------------------------
int statsGetValue(int statIdx, s32* value, s32* initialValue)
{
  if (!value || statIdx < 0 || statIdx >= mapStatCount || statIdx >= RAIDS_MAX_STATS) return 0;

  struct RaidsStatState* state = &statsState[statIdx];
  if (!state->Ready) return 0;

  *value = state->Value;
  if (initialValue) *initialValue = state->InitialValue;
  return 1;
}

//--------------------------------------------------------------------------
int statsHasPendingLoad(void)
{
  return statsFetching || statsPendingUpdateCount > 0;
}

//--------------------------------------------------------------------------
int statsSendRequest(void)
{
  statsLastSend = timerGetSystemTime();
  void* connection = netGetLobbyServerConnection();
  if (!connection) return 0;

  int size = offsetof(struct RaidsStatsRequest, Stats) + statsRequest.Count * sizeof(struct RaidsStatUpdate);
  return netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_RAIDS_SYNC_STATS, size, &statsRequest) == 0;
}

//--------------------------------------------------------------------------
int statsNeedsSync(int statIdx, int write)
{
  struct RaidsStatState* state = &statsState[statIdx];
  return write ? state->Ready && state->Value != state->SentValue : !state->Ready;
}

//--------------------------------------------------------------------------
void statsSendPage(int offset, int write)
{
  int end = offset + STATS_PAGE_SIZE;
  if (end > mapStatCount) end = mapStatCount;

  // retain contiguous indices without sending clean entries at the page edges
  while (offset < end && !statsNeedsSync(offset, write)) ++offset;
  while (end > offset && !statsNeedsSync(end - 1, write)) --end;
  if (offset == end) return;

  statsRequest.ReplyAddress = write ? 0 : (u32)&statsReply;
  ++statsRequest.RequestId;
  statsRequest.Write = write;
  statsRequest.Offset = offset;
  statsRequest.Count = end - offset;
  int i;
  for (i = 0; i < statsRequest.Count; ++i) {
    statsRequest.Stats[i].Value = statsState[offset + i].Value;
    safe_strcpy(statsRequest.Stats[i].StorageKey, mapStatDefs[offset + i].StorageKey, RAIDS_STAT_KEY_SIZE);
  }
  if (!statsSendRequest()) return;

  if (write) {
    // reliable ordered delivery carries absolute values; application-level retries are unnecessary
    for (i = offset; i < end; ++i)
      statsState[i].SentValue = statsState[i].Value;
    statsNextPage = (offset / STATS_PAGE_SIZE + 1) * STATS_PAGE_SIZE;
    if (statsNextPage >= mapStatCount) statsNextPage = 0;
  } else {
    statsFetching = 1;
  }
}

//--------------------------------------------------------------------------
void statsTick(void)
{
  if (mapStatCount <= 0 || mapStatCount > RAIDS_MAX_STATS || !MapConfig.State || !MapConfig.State->CurrentMapDef) return;

  // the patch may select the destination map before this overlay unloads
  if (!statsRequest.MapFilename[0])
    safe_strcpy(statsRequest.MapFilename, MapConfig.State->CurrentMapDef->Filename, sizeof(statsRequest.MapFilename));
  if (!statsRequest.MapFilename[0]) return;

  int i;
  if (statsFetching && statsReply.RequestId == statsRequest.RequestId
      && statsReply.Offset == statsRequest.Offset && statsReply.Count == statsRequest.Count) {
    for (i = 0; i < statsReply.Count; ++i) {
      struct RaidsStatState* state = &statsState[statsReply.Offset + i];
      state->InitialValue = state->Value = state->SentValue = statsReply.Values[i];
      state->Ready = 1;
    }
    statsNextPage = (statsRequest.Offset / STATS_PAGE_SIZE + 1) * STATS_PAGE_SIZE;
    if (statsNextPage >= mapStatCount) statsNextPage = 0;
    statsFetching = 0;

    // replay early updates in their original order once their baseline is known
    int remaining = 0;
    for (i = 0; i < statsPendingUpdateCount; ++i) {
      struct RaidsStatPendingUpdate update = statsPendingUpdates[i];
      if (statsState[update.StatIdx].Ready)
        statsUpdate(update.StatIdx, update.Op, update.Value);
      else
        statsPendingUpdates[remaining++] = update;
    }
    statsPendingUpdateCount = remaining;
  }

  long now = timerGetSystemTime();
  if (statsFetching) {
    // fetches are read-only, so retrying a delayed reply cannot restore an old value
    if (now - statsLastSend >= STATS_FETCH_RETRY_INTERVAL) statsSendRequest();
    return;
  }

  for (i = 0; i < mapStatCount; ++i) {
    int idx = (statsNextPage + i) % mapStatCount;
    if (!statsState[idx].Ready) {
      statsSendPage(idx / STATS_PAGE_SIZE * STATS_PAGE_SIZE, 0);
      return;
    }
    if (statsNeedsSync(idx, 1) && now - statsLastSend >= STATS_SYNC_INTERVAL) {
      statsSendPage(idx / STATS_PAGE_SIZE * STATS_PAGE_SIZE, 1);
      return;
    }
  }
}

//--------------------------------------------------------------------------
void statsInit(void)
{
  memset(statsState, 0, sizeof(statsState));
  memset(statsPendingUpdates, 0, sizeof(statsPendingUpdates));
  memset(&statsRequest, 0, sizeof(statsRequest));
  memset(&statsReply, 0, sizeof(statsReply));
  statsRequest.RequestId = (u32)(timerGetSystemTime() / SYSTEM_TIME_TICKS_PER_MS);
  statsLastSend = 0;
  statsPendingUpdateCount = 0;
  statsFetching = 0;
  statsNextPage = 0;
}

//--------------------------------------------------------------------------
void statsCleanup(void)
{
  if (mapStatCount <= 0 || mapStatCount > RAIDS_MAX_STATS || !statsRequest.MapFilename[0]) return;

  // flush changed values without writing replies into an unloaded overlay
  int offset;
  for (offset = 0; offset < mapStatCount; offset += STATS_PAGE_SIZE)
    statsSendPage(offset, 1);
}
