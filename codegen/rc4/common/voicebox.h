#ifndef COMMON_VOICEBOX_H
#define COMMON_VOICEBOX_H

#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/guber.h>

#define VOICEBOX_OCLASS                         (0x4014)
#define VOICEBOX_MAX_DIALOGS                    (16)

enum VoiceboxEventType {
  VOICEBOX_EVENT_SET_STATE,
  VOICEBOX_EVENT_PLAY_DIALOG,
  VOICEBOX_EVENT_STOP_AFTER_PLAYBACK,
};

enum VoiceboxState {
  VOICEBOX_STATE_OFF,
  VOICEBOX_STATE_ON,
  VOICEBOX_STATE_PLAYING,
};

struct VoiceboxRuntimeState
{
  int Initialized;
  int SyncedState;
  int LastDialogId;
  u32 CooldownTicks;
  int LoopsCompleted;
  u32 PlayedDialogsMask;
  int DialogHandle;
  int WaitingForPlayback;
  int StopAfterPlayback;
};

struct VoiceboxPVar
{
  char DefaultState;
  char Log;
  char RoundRobin;
  char LocalOnly;
  int LoopCount;
  float InitialDelayMin;
  float InitialDelayMax;
  float RepeatDelayMin;
  float RepeatDelayMax;
  short DialogIds[VOICEBOX_MAX_DIALOGS];
  struct VoiceboxRuntimeState State;
};

struct Guber* voiceboxGetGuber(Moby* moby);
int voiceboxIsPlaying(Moby* moby);
int voiceboxStopAfterCurrentAudio(Moby* moby);
int voiceboxHandleEvent(Moby* moby, GuberEvent* event);
void voiceboxStart(void);
void voiceboxInit(void);

#endif // COMMON_VOICEBOX_H
