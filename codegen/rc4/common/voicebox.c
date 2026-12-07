/***************************************************
 * FILENAME :		voicebox.c
 *
 * DESCRIPTION :
 * 		Handles logic for the voiceboxes.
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
#include "voicebox.h"

#if DEBUG
#define DLOG(moby, format, ...) if (((struct VoiceboxPVar*)moby->PVar)->Log) { DPRINTF("uid:%d " format, (moby)->UID, ##__VA_ARGS__); }
#else
#define DLOG(moby, format, ...)
#endif

int voiceboxInitialized = 0;

//--------------------------------------------------------------------------
int voiceboxIsPlaying(Moby* moby)
{
  if (!moby || mobyIsDestroyed(moby) || moby->OClass != VOICEBOX_OCLASS || !moby->PVar)
    return 0;

  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;
  return pvars->State.Initialized && dialogIsPlaying(pvars->State.DialogHandle);
}

//--------------------------------------------------------------------------
u32 voiceboxGetDelayTicks(float minSeconds, float maxSeconds)
{
  // clamp delay
  if (!(minSeconds >= 0)) minSeconds = 0;
  if (minSeconds > 86400) minSeconds = 86400;
  if (!(maxSeconds >= minSeconds)) maxSeconds = minSeconds;
  if (maxSeconds > 86400) maxSeconds = 86400;
  if (maxSeconds == minSeconds)
    return (u32)(minSeconds * TPS);

  return (u32)(randRange(minSeconds, maxSeconds) * TPS);
}

//--------------------------------------------------------------------------
int voiceboxSelectDialog(Moby* moby)
{
  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;
  short candidates[VOICEBOX_MAX_DIALOGS];
  int count = 0;
  int fallback = 0;
  int i;

  // find available dialogs
  for (i = 0; i < VOICEBOX_MAX_DIALOGS; ++i) {
    int dialogId = pvars->DialogIds[i];
    if (dialogId <= 0) continue;
    if (pvars->RoundRobin && (pvars->State.PlayedDialogsMask & (1u << i))) continue;

    fallback = dialogId;
    if (pvars->RoundRobin && dialogId == pvars->State.LastDialogId) continue;
    candidates[count++] = dialogId;
  }

  // allow repeats when only one distinct line is configured
  return count ? candidates[rand(count)] : fallback;
}

//--------------------------------------------------------------------------
void voiceboxRecordDialog(Moby* moby, int dialogId)
{
  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;
  u32 validMask = 0;
  int i;

  // mark all slots for this line so duplicate ids only play once per cycle
  for (i = 0; i < VOICEBOX_MAX_DIALOGS; ++i) {
    if (pvars->DialogIds[i] <= 0) continue;
    validMask |= 1u << i;
    if (pvars->DialogIds[i] == dialogId)
      pvars->State.PlayedDialogsMask |= 1u << i;
  }

  // refill the pool after every configured line has played
  if ((pvars->State.PlayedDialogsMask & validMask) == validMask)
    pvars->State.PlayedDialogsMask = 0;

  pvars->State.LastDialogId = dialogId;
}

//--------------------------------------------------------------------------
void voiceboxStopPlayback(Moby* moby)
{
  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;
  dialogStop(pvars->State.DialogHandle, 1);
  pvars->State.DialogHandle = -1;
}

//--------------------------------------------------------------------------
void voiceboxApplyState(Moby* moby, int state, u32 cooldownTicks, int loopsCompleted)
{
  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;

  if (state == VOICEBOX_STATE_OFF)
    voiceboxStopPlayback(moby);

  // update state
  pvars->State.Initialized = 1;
  pvars->State.SyncedState = state;
  pvars->State.CooldownTicks = cooldownTicks;
  pvars->State.LoopsCompleted = loopsCompleted;
  pvars->State.WaitingForPlayback = state == VOICEBOX_STATE_PLAYING;
  pvars->State.StopAfterPlayback = 0;
  if (moby->State != state)
    mobySetState(moby, state, -1);

  DLOG(moby, "state:%d cooldown:%d loops:%d\n", state, cooldownTicks, loopsCompleted);
}

//--------------------------------------------------------------------------
void voiceboxQueueStop(Moby* moby)
{
  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;

  // keep playing until this client's stream finishes
  if (moby->State != VOICEBOX_STATE_OFF && voiceboxIsPlaying(moby)) {
    pvars->State.StopAfterPlayback = 1;
  } else {
    voiceboxApplyState(moby, VOICEBOX_STATE_OFF, 0, pvars->State.LoopsCompleted);
  }
}

//--------------------------------------------------------------------------
int voiceboxStopAfterCurrentAudio(Moby* moby)
{
  if (!moby || mobyIsDestroyed(moby) || moby->OClass != VOICEBOX_OCLASS || !moby->PVar)
    return 0;

  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;
  if (!pvars->LocalOnly && !gameAmIHost())
    return 0;
  if (moby->State == VOICEBOX_STATE_OFF || pvars->State.StopAfterPlayback)
    return 0;

  // reserve before applying so the request reaches every client
  if (!pvars->LocalOnly && !guberCreateEvent(moby, VOICEBOX_EVENT_STOP_AFTER_PLAYBACK))
    return 0;

  voiceboxQueueStop(moby);
  return 1;
}

//--------------------------------------------------------------------------
int voiceboxBroadcastState(Moby* moby, int state, int resetLoops)
{
  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;

  // create event
  GuberEvent* event = NULL;
  if (!pvars->LocalOnly) {
    event = guberCreateEvent(moby, VOICEBOX_EVENT_SET_STATE);
    if (!event)
      return 0;
  }

  // choose the initial delay on activation or repeat delay after playback
  u32 cooldownTicks = 0;
  if (state == VOICEBOX_STATE_ON) {
    cooldownTicks = resetLoops
      ? voiceboxGetDelayTicks(pvars->InitialDelayMin, pvars->InitialDelayMax)
      : voiceboxGetDelayTicks(pvars->RepeatDelayMin, pvars->RepeatDelayMax);
  }
  int loopsCompleted = resetLoops && state == VOICEBOX_STATE_ON ? 0 : pvars->State.LoopsCompleted;

  // write event
  if (event) {
    guberEventWrite(event, &state, 4);
    guberEventWrite(event, &cooldownTicks, 4);
    guberEventWrite(event, &loopsCompleted, 4);
  }

  voiceboxApplyState(moby, state, cooldownTicks, loopsCompleted);
  return 1;
}

//--------------------------------------------------------------------------
void voiceboxUpdate(Moby* moby)
{
  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;

  if (!voiceboxInitialized || !isInGame() || gameHasEnded())
    return;

  // use host unless local only
  int isOwner = pvars->LocalOnly || gameAmIHost();

  // stop immediately even if the state event cannot be allocated yet
  if (moby->State == VOICEBOX_STATE_OFF)
    voiceboxStopPlayback(moby);

  // initialize and sync state
  if (isOwner && (!pvars->State.Initialized || moby->State != pvars->State.SyncedState)) {
    int state = moby->State == VOICEBOX_STATE_ON ? VOICEBOX_STATE_ON : VOICEBOX_STATE_OFF;
    int resetLoops = !pvars->State.Initialized || pvars->State.SyncedState == VOICEBOX_STATE_OFF;
    voiceboxBroadcastState(moby, state, resetLoops);
    return;
  }

  if (!pvars->State.Initialized)
    return;

  // wait until our stream finishes or is interrupted
  if (voiceboxIsPlaying(moby))
    return;
  pvars->State.DialogHandle = -1;
  if (pvars->State.StopAfterPlayback) {
    voiceboxApplyState(moby, VOICEBOX_STATE_OFF, 0, pvars->State.LoopsCompleted);
    return;
  }
  if (pvars->State.WaitingForPlayback) {
    if (isOwner && moby->State == VOICEBOX_STATE_PLAYING) {
      int repeat = pvars->LoopCount <= 0 || pvars->State.LoopsCompleted < pvars->LoopCount;
      voiceboxBroadcastState(moby, repeat ? VOICEBOX_STATE_ON : VOICEBOX_STATE_OFF, 0);
    }
    return;
  }

  // wait for next dialog
  if (moby->State != VOICEBOX_STATE_ON)
    return;
  if (decTimerU32(&pvars->State.CooldownTicks))
    return;
  if (!isOwner)
    return;

  // select dialog
  int dialogId = voiceboxSelectDialog(moby);
  if (!dialogId)
    return;

  // create event
  // reserve before playing so playback stays synced if event allocation fails
  GuberEvent* event = NULL;
  if (!pvars->LocalOnly) {
    event = guberCreateEvent(moby, VOICEBOX_EVENT_PLAY_DIALOG);
    if (!event)
      return;
  }

  // try and play
  int state = VOICEBOX_STATE_ON;
  u32 cooldownTicks = TPS;
  int loopsCompleted = pvars->State.LoopsCompleted;
  if (playDialog(dialogId, 1)) {
    voiceboxRecordDialog(moby, dialogId);

    // next loop
    if (loopsCompleted < 0x7FFFFFFF) ++loopsCompleted;
    state = VOICEBOX_STATE_PLAYING;
    cooldownTicks = 0;
    voiceboxApplyState(moby, state, cooldownTicks, loopsCompleted);
    pvars->State.DialogHandle = dialogGetPlaybackHandle();
    DLOG(moby, "play dialog:%04X\n", dialogId);
  } else {
    // retry busy dialog
    // zero dialog id is ignored remotely
    dialogId = 0;
    pvars->State.CooldownTicks = TPS;
  }

  // sync playback
  if (event) {
    guberEventWrite(event, &dialogId, 4);
    guberEventWrite(event, &state, 4);
    guberEventWrite(event, &cooldownTicks, 4);
    guberEventWrite(event, &loopsCompleted, 4);
  }
}

//--------------------------------------------------------------------------
struct Guber* voiceboxGetGuber(Moby* moby)
{
  if (moby->OClass == VOICEBOX_OCLASS && moby->PVar && !((struct VoiceboxPVar*)moby->PVar)->LocalOnly)
    return moby->Guber;

  return NULL;
}

//--------------------------------------------------------------------------
int voiceboxHandleEvent(Moby* moby, GuberEvent* event)
{
  if (!moby || !event || !isInGame() || mobyIsDestroyed(moby) || moby->OClass != VOICEBOX_OCLASS || !moby->PVar)
    return 0;

  struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;

  // ignore local voiceboxes and host echoes
  if (pvars->LocalOnly || gameAmIHost())
    return 0;

  int state;
  int dialogId;
  u32 cooldownTicks;
  int loopsCompleted;

  switch (event->NetEvent.EventID)
  {
    case VOICEBOX_EVENT_STOP_AFTER_PLAYBACK:
    {
      voiceboxQueueStop(moby);
      break;
    }
    case VOICEBOX_EVENT_SET_STATE:
    {
      // read event
      guberEventRead(event, &state, 4);
      guberEventRead(event, &cooldownTicks, 4);
      guberEventRead(event, &loopsCompleted, 4);

      if (loopsCompleted >= 0 && (state == VOICEBOX_STATE_OFF || state == VOICEBOX_STATE_ON || state == VOICEBOX_STATE_PLAYING))
        voiceboxApplyState(moby, state, cooldownTicks, loopsCompleted);
      break;
    }
    case VOICEBOX_EVENT_PLAY_DIALOG:
    {
      // read event
      guberEventRead(event, &dialogId, 4);
      guberEventRead(event, &state, 4);
      guberEventRead(event, &cooldownTicks, 4);
      guberEventRead(event, &loopsCompleted, 4);
      if (dialogId <= 0 || loopsCompleted < 0 || state != VOICEBOX_STATE_PLAYING)
        break;

      // find dialog
      int i;
      for (i = 0; i < VOICEBOX_MAX_DIALOGS; ++i) {
        if (pvars->DialogIds[i] != dialogId) continue;

        // play dialog
        int played = playDialog(dialogId, 1);
        voiceboxRecordDialog(moby, dialogId);
        voiceboxApplyState(moby, state, cooldownTicks, loopsCompleted);
        pvars->State.DialogHandle = played ? dialogGetPlaybackHandle() : -1;
        break;
      }
      break;
    }
  }

  return 0;
}

//--------------------------------------------------------------------------
void voiceboxStart(void)
{
  voiceboxInitialized = 1;
}

//--------------------------------------------------------------------------
void voiceboxInit(void)
{
  Moby* temp = mobySpawn(VOICEBOX_OCLASS, 0);
  if (!temp)
    return;

  // set vtable callbacks
  MobyFunctions* mobyFunctions = mobyGetFunctions(temp);
  if (mobyFunctions)
    mapInstallMobyFunctions(mobyFunctions);
  mobyDestroy(temp);

  // set update functions and create gubers
  Moby* moby = mobyListGetStart();
  while ((moby = mobyFindNextByOClass(moby, VOICEBOX_OCLASS)))
  {
    if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct VoiceboxPVar* pvars = (struct VoiceboxPVar*)moby->PVar;
      if (pvars->LocalOnly || guberGetOrCreateObjectByMoby(moby, -1, 1)) {
        // reset state
        memset(&pvars->State, 0, sizeof(pvars->State));
        pvars->State.LastDialogId = -1;
        pvars->State.DialogHandle = -1;

        // set update function
        moby->PUpdate = &voiceboxUpdate;
        moby->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;
        mobySetState(moby, pvars->DefaultState == VOICEBOX_STATE_ON ? VOICEBOX_STATE_ON : VOICEBOX_STATE_OFF, -1);
      }
    }

    ++moby;
  }

  DPRINTF("voicebox pvar size %d\n", sizeof(struct VoiceboxPVar));
}
