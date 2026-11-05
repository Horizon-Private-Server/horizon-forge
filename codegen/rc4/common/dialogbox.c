/***************************************************
 * FILENAME :    dialogbox.c
 *
 * DESCRIPTION :
 *     Handles timed, networked dialog playback.
 */

#include <tamtypes.h>
#include <libdl/game.h>
#include <libdl/guber.h>
#include <libdl/moby.h>
#include <libdl/random.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include "common.h"
#include "maputils.h"
#include "dialogbox.h"

#if DEBUG
#define DLOG(moby, format, ...) if (((struct DialogboxPVar*)moby->PVar)->Log) { DPRINTF("uid:%d " format, (moby)->UID, ##__VA_ARGS__); }
#else
#define DLOG(moby, format, ...)
#endif

int dialogboxInitialized = 0;

//--------------------------------------------------------------------------
u32 dialogboxGetDelayTicks(float minSeconds, float maxSeconds)
{
  // bound authored delays before converting to ticks
  if (!(minSeconds >= 0)) minSeconds = 0;
  if (minSeconds > 86400) minSeconds = 86400;
  if (!(maxSeconds >= minSeconds)) maxSeconds = minSeconds;
  if (maxSeconds > 86400) maxSeconds = 86400;
  if (maxSeconds == minSeconds) return (u32)(minSeconds * TPS);
  return (u32)(randRange(minSeconds, maxSeconds) * TPS);
}

//--------------------------------------------------------------------------
int dialogboxSelectDialog(Moby* moby)
{
  struct DialogboxPVar* pvars = (struct DialogboxPVar*)moby->PVar;
  short candidates[DIALOGBOX_MAX_DIALOGS];
  int count = 0;
  int fallback = 0;
  int i;

  // empty slots can appear anywhere in the list
  for (i = 0; i < DIALOGBOX_MAX_DIALOGS; ++i) {
    int dialogId = pvars->DialogIds[i];
    if (dialogId <= 0) continue;
    fallback = dialogId;
    if (pvars->RoundRobin && dialogId == pvars->State.LastDialogId) continue;
    candidates[count++] = dialogId;
  }

  // allow repeats when only one distinct line is configured
  return count ? candidates[rand(count)] : fallback;
}

//--------------------------------------------------------------------------
void dialogboxApplyState(Moby* moby, int state, u32 cooldownTicks, int loopsCompleted)
{
  struct DialogboxPVar* pvars = (struct DialogboxPVar*)moby->PVar;
  pvars->State.Initialized = 1;
  pvars->State.SyncedState = state;
  pvars->State.CooldownTicks = cooldownTicks;
  pvars->State.LoopsCompleted = loopsCompleted;
  if (moby->State != state) mobySetState(moby, state, -1);
  DLOG(moby, "state:%d cooldown:%d loops:%d\n", state, cooldownTicks, loopsCompleted);
}

//--------------------------------------------------------------------------
int dialogboxBroadcastState(Moby* moby, int state)
{
  struct DialogboxPVar* pvars = (struct DialogboxPVar*)moby->PVar;
  GuberEvent* event = NULL;
  if (!pvars->LocalOnly) {
    event = guberCreateEvent(moby, DIALOGBOX_EVENT_SET_STATE);
    if (!event) return 0;
  }

  u32 cooldownTicks = state == DIALOGBOX_STATE_ON
    ? dialogboxGetDelayTicks(pvars->InitialDelayMin, pvars->InitialDelayMax) : 0;
  int loopsCompleted = state == DIALOGBOX_STATE_ON ? 0 : pvars->State.LoopsCompleted;
  if (event) {
    guberEventWrite(event, &state, 4);
    guberEventWrite(event, &cooldownTicks, 4);
    guberEventWrite(event, &loopsCompleted, 4);
  }
  dialogboxApplyState(moby, state, cooldownTicks, loopsCompleted);
  return 1;
}

//--------------------------------------------------------------------------
void dialogboxUpdate(Moby* moby)
{
  struct DialogboxPVar* pvars = (struct DialogboxPVar*)moby->PVar;
  if (!dialogboxInitialized || !isInGame() || gameHasEnded()) return;

  // local dialogboxes run independently; synced dialogboxes use the host
  int isOwner = pvars->LocalOnly || gameAmIHost();
  if (isOwner && (!pvars->State.Initialized || moby->State != pvars->State.SyncedState)) {
    dialogboxBroadcastState(moby, moby->State == DIALOGBOX_STATE_ON ? DIALOGBOX_STATE_ON : DIALOGBOX_STATE_OFF);
    return;
  }

  if (!pvars->State.Initialized || moby->State != DIALOGBOX_STATE_ON) return;
  if (decTimerU32(&pvars->State.CooldownTicks)) return;
  if (!isOwner) return;

  int dialogId = dialogboxSelectDialog(moby);
  if (!dialogId) return;

  // reserve an event before playing so event exhaustion cannot desync playback
  GuberEvent* event = NULL;
  if (!pvars->LocalOnly) {
    event = guberCreateEvent(moby, DIALOGBOX_EVENT_PLAY_DIALOG);
    if (!event) return;
  }

  int state = DIALOGBOX_STATE_ON;
  u32 cooldownTicks = TPS;
  int loopsCompleted = pvars->State.LoopsCompleted;
  if (playDialog(dialogId, 1)) {
    pvars->State.LastDialogId = dialogId;
    if (loopsCompleted < 0x7FFFFFFF) ++loopsCompleted;
    int repeat = pvars->LoopCount <= 0 || loopsCompleted < pvars->LoopCount;
    state = repeat ? DIALOGBOX_STATE_ON : DIALOGBOX_STATE_OFF;
    cooldownTicks = repeat
      ? dialogboxGetDelayTicks(pvars->RepeatDelayMin, pvars->RepeatDelayMax) : 0;
    dialogboxApplyState(moby, state, cooldownTicks, loopsCompleted);
    DLOG(moby, "play dialog:%04X\n", dialogId);
  } else {
    // an empty event is ignored remotely; retry busy dialog after one second
    dialogId = 0;
    pvars->State.CooldownTicks = TPS;
  }

  if (event) {
    guberEventWrite(event, &dialogId, 4);
    guberEventWrite(event, &state, 4);
    guberEventWrite(event, &cooldownTicks, 4);
    guberEventWrite(event, &loopsCompleted, 4);
  }
}

//--------------------------------------------------------------------------
struct Guber* dialogboxGetGuber(Moby* moby)
{
  if (moby->OClass == DIALOGBOX_OCLASS && moby->PVar && !((struct DialogboxPVar*)moby->PVar)->LocalOnly) return moby->Guber;
  return NULL;
}

//--------------------------------------------------------------------------
int dialogboxHandleEvent(Moby* moby, GuberEvent* event)
{
  if (!moby || !event || !isInGame() || mobyIsDestroyed(moby) || moby->OClass != DIALOGBOX_OCLASS || !moby->PVar) return 0;

  struct DialogboxPVar* pvars = (struct DialogboxPVar*)moby->PVar;
  // local dialogboxes ignore events; the host already applied its own events
  if (pvars->LocalOnly || gameAmIHost()) return 0;

  int state;
  int dialogId;
  u32 cooldownTicks;
  int loopsCompleted;
  switch (event->NetEvent.EventID)
  {
    case DIALOGBOX_EVENT_SET_STATE:
    {
      guberEventRead(event, &state, 4);
      guberEventRead(event, &cooldownTicks, 4);
      guberEventRead(event, &loopsCompleted, 4);
      if (loopsCompleted >= 0 && (state == DIALOGBOX_STATE_OFF || state == DIALOGBOX_STATE_ON))
        dialogboxApplyState(moby, state, cooldownTicks, loopsCompleted);
      break;
    }
    case DIALOGBOX_EVENT_PLAY_DIALOG:
    {
      guberEventRead(event, &dialogId, 4);
      guberEventRead(event, &state, 4);
      guberEventRead(event, &cooldownTicks, 4);
      guberEventRead(event, &loopsCompleted, 4);
      if (dialogId <= 0 || loopsCompleted < 0 || (state != DIALOGBOX_STATE_OFF && state != DIALOGBOX_STATE_ON)) break;

      int i;
      for (i = 0; i < DIALOGBOX_MAX_DIALOGS; ++i) {
        if (pvars->DialogIds[i] != dialogId) continue;
        playDialog(dialogId, 1);
        pvars->State.LastDialogId = dialogId;
        dialogboxApplyState(moby, state, cooldownTicks, loopsCompleted);
        break;
      }
      break;
    }
  }

  return 0;
}

//--------------------------------------------------------------------------
void dialogboxStart(void)
{
  dialogboxInitialized = 1;
}

//--------------------------------------------------------------------------
void dialogboxInit(void)
{
  Moby* temp = mobySpawn(DIALOGBOX_OCLASS, 0);
  if (!temp) return;

  // install callbacks before creating gubers for placed dialogboxes
  MobyFunctions* mobyFunctions = mobyGetFunctions(temp);
  if (mobyFunctions) mapInstallMobyFunctions(mobyFunctions);
  mobyDestroy(temp);

  Moby* moby = mobyListGetStart();
  while ((moby = mobyFindNextByOClass(moby, DIALOGBOX_OCLASS)))
  {
    if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct DialogboxPVar* pvars = (struct DialogboxPVar*)moby->PVar;
      if (pvars->LocalOnly || guberGetOrCreateObjectByMoby(moby, -1, 1)) {
        memset(&pvars->State, 0, sizeof(pvars->State));
        pvars->State.LastDialogId = -1;
        moby->PUpdate = &dialogboxUpdate;
        moby->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;
        mobySetState(moby, pvars->DefaultState == DIALOGBOX_STATE_ON ? DIALOGBOX_STATE_ON : DIALOGBOX_STATE_OFF, -1);
      }
    }
    ++moby;
  }

  DPRINTF("dialogbox pvar size %d\n", sizeof(struct DialogboxPVar));
}
