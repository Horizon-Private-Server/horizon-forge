#ifndef RAIDS_NODEBASE_H
#define RAIDS_NODEBASE_H

#include <tamtypes.h>
#include <libdl/moby.h>

#define NODEBASE_OCLASS (0x2075)
#define NODEBASE_JOINT_COUNT (5)

enum NodeBaseState
{
  NODEBASE_STATE_UNCAPTURED = 0,
  NODEBASE_STATE_CAPTURING = 3,
  NODEBASE_STATE_CAPTURED = 5
};

struct NodeBaseCrankPVar
{
  // native mp crank layout
  float Bias;
  u8 Pad04[0x08];
  int NodeUid; // +0x0c
  int PlayerIdx; // +0x10
};

struct NodeBaseManipulator
{
  // native 0x80-byte joint manipulator layout
  u8 State[0x60];
  VECTOR TargetRotation; // +0x60
  float TargetScale;
  u32 Pad74;
  Moby* AttachedMoby;
  u32 Pad7C;
};

struct NodeBasePVar
{
  // capture feedback
  float CaptureProgress;
  u8 Pad04[0x08];
  Moby* Crank; // +0x0c
  float GlowPhase;
  int Completed;
  int CaptureInitialized;
  u8 Pad1C[0x14];

  // preserve the native joint manipulator offsets
  struct NodeBaseManipulator Manipulators[NODEBASE_JOINT_COUNT];
};

void nodebaseUpdate(Moby* moby);
void nodebaseLoad(void);
void nodebaseInit(void);

#endif // RAIDS_NODEBASE_H
