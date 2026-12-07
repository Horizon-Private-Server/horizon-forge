#ifndef COMMON_DREAD_GATE_H
#define COMMON_DREAD_GATE_H

#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/guber.h>

#define DREAD_GATE_OCLASS (9254)
#define DREAD_GATE_COLLIDER_OCLASS (0x4016)
#define DREAD_GATE_FIXED_JOINT (9)
#define DREAD_GATE_MOVING_JOINT (2)
#define DREAD_GATE_HORIZONTAL_AXIS (0)

enum DreadGateAnimation {
  DREAD_GATE_CLOSED_ANIMATION = 0,
  DREAD_GATE_TRANSITION_ANIMATION = 1,
  DREAD_GATE_OPEN_ANIMATION = 2,
};

enum DreadGateState {
  DREAD_GATE_DISABLED,
  DREAD_GATE_CLOSED,
  DREAD_GATE_OPEN,
};

enum DreadGateEvent {
  DREAD_GATE_EVENT_SET_STATE,
};

struct DreadGateRuntime
{
  Moby* Moby;
  Moby* Collider;
  VECTOR ClosedMidpoint;
  float ClosedSpan;
  float StartProgress;
  float Progress;
  int TimeChanged;
  int AppliedState;
  int Initialized;
  int SoundHandle;
};

struct DreadGatePVar
{
  u8 DefaultState;
  u8 Reserved0[3];
  float OpeningSeconds;
  float ClosingSeconds;
  u8 Reserved1[4];
  // internal closed geometry bounds populated by codegen
  VECTOR ClosedCenter;
  VECTOR ClosedSize;
  struct DreadGateRuntime Runtime;
};

void dreadGateBroadcastNewState(Moby* moby, int state);
void dreadGateDestroy(Moby* moby);
struct Guber* dreadGateGetGuber(Moby* moby);
int dreadGateHandleEvent(Moby* moby, GuberEvent* event);
void dreadGateInit(void);

#endif // COMMON_DREAD_GATE_H
