#ifndef COMMON_DIALOGBOX_H
#define COMMON_DIALOGBOX_H

#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/guber.h>

#define DIALOGBOX_OCLASS                         (0x4014)
#define DIALOGBOX_MAX_DIALOGS                    (16)

enum DialogboxEventType {
  DIALOGBOX_EVENT_SET_STATE,
  DIALOGBOX_EVENT_PLAY_DIALOG,
  DIALOGBOX_EVENT_STOP_AFTER_PLAYBACK,
};

enum DialogboxState {
  DIALOGBOX_STATE_OFF,
  DIALOGBOX_STATE_ON,
  DIALOGBOX_STATE_PLAYING,
};

struct DialogboxRuntimeState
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

struct DialogboxPVar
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
  short DialogIds[DIALOGBOX_MAX_DIALOGS];
  struct DialogboxRuntimeState State;
};

struct Guber* dialogboxGetGuber(Moby* moby);
int dialogboxIsPlaying(Moby* moby);
int dialogboxStopAfterCurrentAudio(Moby* moby);
int dialogboxHandleEvent(Moby* moby, GuberEvent* event);
void dialogboxStart(void);
void dialogboxInit(void);

#endif // COMMON_DIALOGBOX_H
