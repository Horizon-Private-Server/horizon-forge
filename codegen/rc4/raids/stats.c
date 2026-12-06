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
#include "bank/bank.h"
#include "common.h"
#include "controller.h"
#include "game.h"
#include "utils.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define STATS_MAX_PENDING_UPDATES (128)
#define STATS_PAGE_SIZE (10)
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

struct RaidsStatReadState
{
  long LastSend;
  struct RaidsStatsRequest Request;
  struct RaidsStatsReply Reply;
  s32 Values[RAIDS_MAX_STATS];
  char MapFilename[64];
  char StorageKeys[RAIDS_MAX_STATS][RAIDS_STAT_KEY_SIZE];
  u8 Count;
  u8 LoadedCount;
  u8 Active;
  u8 Pending;
  u8 DiscardReply;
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
struct RaidsStatReadState statsReadState;
long statsLastSend;
int statsPendingUpdateCount;
int statsFetching;
int statsNextPage;

//--------------------------------------------------------------------------
int statsSendDzoStat(int statIdx, enum DzoCustomStatType type, s64 value)
{
  if (!mapStatDefs[statIdx].TrackInDzo) return 0;
  if (!MapConfig.State || !bankGetHasAccount() || !statsRequest.MapFilename[0]) return 0;

  // keep the departing map's identity when the loader selects a hop destination
  struct DzoCustomStatDefinition definition = {
    .Scope = "Raids",
    .MapFilename = statsRequest.MapFilename,
    .MapDisplayName = mapStatMapDisplayName,
    .Key = mapStatDefs[statIdx].StorageKey,
    .DisplayName = mapStatDefs[statIdx].Name,
  };
  return dzoSendCustomStatInt(&definition, type, value);
}

//--------------------------------------------------------------------------
int statsUpdate(int statIdx, int op, s32 value)
{
  if (statIdx < 0 || statIdx >= mapStatCount) return 0;
  if (statIdx >= RAIDS_MAX_STATS) return 0;
  if (op < CONTROLLER_COUNTER_SET || op > CONTROLLER_COUNTER_MIN) return 0;
  if (op == CONTROLLER_COUNTER_MUL || op == CONTROLLER_COUNTER_DIV) return 0;

  struct RaidsStatState* state = &statsState[statIdx];
  if (!state->Ready) {
    if (statsPendingUpdateCount >= STATS_MAX_PENDING_UPDATES) return 0;
    struct RaidsStatPendingUpdate* update = &statsPendingUpdates[statsPendingUpdateCount++];
    update->StatIdx = statIdx;
    update->Op = op;
    update->Value = value;
    return 1;
  }

  // evaluate in 64 bits before saturating additions and subtractions to signed 32-bit limits
  s64 next = state->Value;
  switch (op) {
    case CONTROLLER_COUNTER_SET: next = value; break;
    case CONTROLLER_COUNTER_ADD: next += value; break;
    case CONTROLLER_COUNTER_SUB: next -= value; break;
    case CONTROLLER_COUNTER_MAX: if (next < value) next = value; break;
    case CONTROLLER_COUNTER_MIN: if (next > value) next = value; break;
  }
  state->Value = next < INT_MIN ? INT_MIN : next > INT_MAX ? INT_MAX : (s32)next;

  enum DzoCustomStatType type = DZO_CUSTOM_STAT_TYPE_SET;
  s64 dzoValue = value;
  switch (op) {
    case CONTROLLER_COUNTER_ADD:
      type = DZO_CUSTOM_STAT_TYPE_ADD;
      break;
    case CONTROLLER_COUNTER_SUB:
      type = DZO_CUSTOM_STAT_TYPE_ADD;
      dzoValue = -(s64)value;
      break;
    case CONTROLLER_COUNTER_MAX:
      type = DZO_CUSTOM_STAT_TYPE_MAX;
      break;
    case CONTROLLER_COUNTER_MIN:
      type = DZO_CUSTOM_STAT_TYPE_MIN;
      break;
  }

  // DZO tracks local operations across accounts, independently of server lifetime values
  statsSendDzoStat(statIdx, type, dzoValue);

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
  return statsFetching || statsPendingUpdateCount > 0 || statsReadState.Pending;
}

//--------------------------------------------------------------------------
int statsRequestMapValues(const char* mapFilename, const char* storageKeys[], int count)
{
  if (!mapFilename || !mapFilename[0] || !storageKeys || count <= 0 || count > RAIDS_MAX_STATS) return 0;

  // copy the selection so callers can release or replace their metadata buffer
  safe_strcpy(statsReadState.MapFilename, mapFilename, sizeof(statsReadState.MapFilename));
  int i;
  for (i = 0; i < count; ++i) {
    safe_strcpy(statsReadState.StorageKeys[i], storageKeys[i], RAIDS_STAT_KEY_SIZE);
  }

  statsReadState.Count = count;
  statsReadState.LoadedCount = 0;
  statsReadState.Active = 1;

  // drain an older request without applying its values to the new selection
  statsReadState.DiscardReply = statsReadState.Pending;
  return 1;
}

//--------------------------------------------------------------------------
int statsGetMapValue(int statIdx, s32* value)
{
  if (!value || !statsReadState.Active || statIdx < 0 || statIdx >= statsReadState.Count) return 0;

  // include unsaved changes when browsing the loaded map
  if (MapConfig.State && MapConfig.State->CurrentMapDef
      && strcmp(statsReadState.MapFilename, MapConfig.State->CurrentMapDef->Filename) == 0) {
    int i;
    for (i = 0; i < mapStatCount && i < RAIDS_MAX_STATS; ++i) {
      if (strcmp(statsReadState.StorageKeys[statIdx], mapStatDefs[i].StorageKey) == 0) {
        return statsGetValue(i, value, NULL);
      }
    }

    return 0;
  }

  if (statIdx >= statsReadState.LoadedCount) return 0;

  *value = statsReadState.Values[statIdx];
  return 1;
}

//--------------------------------------------------------------------------
void statsCancelMapValues(void)
{
  // keep pending replies alive until they arrive and the map can safely unload
  statsReadState.Active = 0;
}

//--------------------------------------------------------------------------
int statsSendRequest(struct RaidsStatsRequest* request)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return 0;

  int size = offsetof(struct RaidsStatsRequest, Stats) + request->Count * sizeof(struct RaidsStatUpdate);
  return netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_RAIDS_SYNC_STATS, size, request) == 0;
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
  statsLastSend = timerGetSystemTime();
  if (!statsSendRequest(&statsRequest)) return;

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
void statsTickMapRead(void)
{
  struct RaidsStatReadState* state = &statsReadState;
  struct RaidsStatsRequest* request = &state->Request;
  struct RaidsStatsReply* reply = &state->Reply;
  long now = timerGetSystemTime();

  // finish outstanding reads even after cancellation, before allowing a map hop
  if (state->Pending) {
    if (reply->RequestId == request->RequestId
        && reply->Offset == request->Offset && reply->Count == request->Count) {
      // cancelled or replaced selections still consume their outstanding reply
      if (!state->DiscardReply && state->Active && strcmp(request->MapFilename, state->MapFilename) == 0
          && request->Offset == state->LoadedCount && request->Offset + request->Count <= state->Count) {
        memcpy(&state->Values[request->Offset], reply->Values, request->Count * sizeof(s32));
        state->LoadedCount += request->Count;
      }

      state->Pending = 0;
      state->DiscardReply = 0;
    } else if (now - state->LastSend >= STATS_FETCH_RETRY_INTERVAL) {
      // retry the same page without changing its request id
      state->LastSend = now;
      statsSendRequest(request);
    }

    if (state->Pending) return;
  }

  // allow replies to finish during a hop, but do not start another page
  if (!state->Active || !MapConfig.State || hasPendingWorldHop() || !bankGetHasAccount()
      || state->LoadedCount >= state->Count) return;

  // the loaded map is read directly by statsGetMapValue
  if (MapConfig.State->CurrentMapDef
      && strcmp(state->MapFilename, MapConfig.State->CurrentMapDef->Filename) == 0) return;

  request->ReplyAddress = (u32)reply;
  ++request->RequestId;
  request->Offset = state->LoadedCount;
  request->Count = state->Count - request->Offset;
  if (request->Count > STATS_PAGE_SIZE) request->Count = STATS_PAGE_SIZE;

  safe_strcpy(request->MapFilename, state->MapFilename, sizeof(request->MapFilename));
  int i;
  for (i = 0; i < request->Count; ++i) {
    safe_strcpy(request->Stats[i].StorageKey, state->StorageKeys[request->Offset + i], RAIDS_STAT_KEY_SIZE);
  }

  state->LastSend = now;
  state->Pending = statsSendRequest(request);
}

//--------------------------------------------------------------------------
void statsTick(void)
{
  // browsing must also work on maps with no stat definitions of their own
  statsTickMapRead();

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
    if (now - statsLastSend >= STATS_FETCH_RETRY_INTERVAL) {
      statsLastSend = now;
      statsSendRequest(&statsRequest);
    }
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
  memset(&statsReadState, 0, sizeof(statsReadState));
  statsRequest.RequestId = (u32)(timerGetSystemTime() / SYSTEM_TIME_TICKS_PER_MS);
  statsReadState.Request.RequestId = statsRequest.RequestId;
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
