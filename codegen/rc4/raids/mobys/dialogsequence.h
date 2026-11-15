#ifndef RAIDS_DIALOGSEQUENCE_H
#define RAIDS_DIALOGSEQUENCE_H

#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/guber.h>
#include <libdl/math3d.h>

#define DIALOGSEQUENCE_OCLASS (0x4015)
#define DIALOGSEQUENCE_MAX_ITEMS (16)
#define DIALOGSEQUENCE_FACE_BUTTONS (0xF000)

enum DialogSequenceMobyState {
  DIALOGSEQUENCE_STATE_OFF,
  DIALOGSEQUENCE_STATE_ON,
  DIALOGSEQUENCE_STATE_DRAWING,
};

enum NpcDialogMode {
  NPC_DIALOG_LOCAL,
  NPC_DIALOG_SYNC_HOST,
  NPC_DIALOG_SYNC_FIRST_INTERACTOR,
};

struct DialogSequenceItem {
  char* Text;
  char* ActionLabel;
  char* CloseLabel;
  Moby* Controller;
  Moby* NextSequence;
  u16 ActionButton;
  u16 CloseButton;
  char Quit;
  char AllowActionsDuringPlayback;
  char _pad[2];
};

struct DialogSequencePVar {
  Moby* Npc;
  char DefaultState;
  u8 Count;
  char _pad[2];
  float Range;
  float LookAngle;
  float ReferenceDistance;
  float Width;
  float MinScale;
  float MaxScale;
  VECTOR AnchorOffset;
  char* Title;
  float PlaybackRate;
  char _pad1[8];
  struct DialogSequenceItem Items[0];
};

struct NpcDialogState {
  Moby* DefaultSequence;
  Moby* ActiveSequence;
  u8 Mode;
  u8 Item;
  s8 PlayerId;
  u8 Closed;
  u32 Revision;
  Moby* ObservedSequence;
  int LastSyncTime;
  int LastRequestTime;
};

int npcSetActiveDialogSequence(Moby* npc, Moby* sequence);
int dialogSequenceIsActive(Moby* sequence);
int dialogSequenceIsPlaying(Moby* sequence);
Moby* dialogSequenceGetLocalNpc(void);
Moby* dialogSequenceGetTarget(Moby* sequence);
void dialogSequenceNpcInit(Moby* npc);
void dialogSequenceNpcUpdate(Moby* npc);
void dialogSequenceNpcClearFocus(Moby* npc);
void dialogSequenceHandleEvent(Moby* npc, GuberEvent* event);
void dialogSequenceInit(void);
void dialogSequenceTick(void);
void dialogSequenceDraw(void);

#endif
