#ifndef COMMON_GOALPAD_H
#define COMMON_GOALPAD_H

#include <tamtypes.h>
#include <libdl/moby.h>

#define GOALPAD_OCLASS (0x2724)

enum GoalpadState {
  GOALPAD_STATE_OFF,
  GOALPAD_STATE_ON,
  GOALPAD_STATE_COMPLETED = 127,
};

enum GoalpadCompletion {
  GOALPAD_COMPLETION_ALL,
  GOALPAD_COMPLETION_ANY,
  GOALPAD_COMPLETION_LOCAL,
};

struct GoalpadPVar
{
  u8 DefaultState;
  u8 Team;
  u8 Completion;
  u8 RequirePlayersStayNearby;
  float ReachRadius;
  u8 IncludeDeadPlayers;
  u8 SameTeamOnly;
  // runtime state
  int Initialized;
  u32 ReachedMask;
  Moby* Beam;
  void (*BeamUpdate)(Moby* beam);
  u32 NearbyMask;
  int SoundHandle;
};

void goalpadInit(void);

#endif // COMMON_GOALPAD_H
