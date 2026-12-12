#ifndef COMMON_MOVER_H
#define COMMON_MOVER_H

#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/math.h>
#include <libdl/time.h>
#include <libdl/player.h>
#include <libdl/math3d.h>

#define MOVER_OCLASS                        (0x4002)
#define MOVER_MAX_TARGETS                   (4)

enum MoverEventType {
	MOVER_EVENT_SPAWN,
  MOVER_EVENT_SET_STATE,
};

enum MoverState {
	MOVER_STATE_DEACTIVATED,
	MOVER_STATE_ACTIVATED,
	MOVER_STATE_PAUSED,
	MOVER_STATE_COMPLETED = 127,
};

enum MoverSplineLoopType {
	MOVER_MOTION_NONE,
	MOVER_MOTION_LOOP,
	MOVER_MOTION_PING_PONG,
};

enum MoverAttachedType {
	MOVER_ATTACHED_NONE,
	MOVER_ATTACHED_SPLINE,
	MOVER_ATTACHED_MOBY,
};

enum MoverAttachedAlign {
  MOVER_ATTACHED_ALIGN_NONE,
  MOVER_ATTACHED_ALIGN_ROTATION,
  MOVER_ATTACHED_ALIGN_ORBIT_YAW,
  MOVER_ATTACHED_ALIGN_ORBIT_ALL,
};

enum MoverRandomizeSplineType {
	MOVER_RANDSPLINE_NONE,
	MOVER_RANDSPLINE_VERTEX,
	MOVER_RANDSPLINE_EDGE,
};

struct MoverRuntimeState
{
  VECTOR MoverLastPosition;
  VECTOR LastAppliedPositionDelta;
  VECTOR LastAppliedRotationDelta;
  VECTOR MobyLastPosition;
  VECTOR MobyLastRotation;
  int TimeStarted;
  float TimePausedT;
  float TimeOffset;
  int CurrentSplineDir;
  float CurrentSplineLen;
};

struct MoverPVar
{
  // linear motion
  VECTOR Velocity;
  VECTOR Acceleration;
  VECTOR AngularVelocity;
  VECTOR AngularAcceleration;

  // cyclic motion
  VECTOR FrequencyStart;
  VECTOR AngularFrequencyStart;
  
  // general
  int Init;
  char DefaultState;
  char Log;
  char RelativeToTargetRotation;

  // linear motion
  float Speed;
  float AngularSpeed;

  // cyclic motion
  int Frequency;
  int AngularFrequency;

  // spline
  int AttachedToSplineIdx;
  Moby* AttachedToMoby;
  char AttachedType;
  char AttachedInitSnapTo;
  char AttachedAlign;
  char SplineRandomizeStart;
  float SplineSpeed;
  float SplineTurnSpeed;
  enum MoverSplineLoopType SplineLoop;

  // 
  float RuntimeSeconds;

  // targets
  Moby* MobyTargets[MOVER_MAX_TARGETS];
  int CuboidTargets[MOVER_MAX_TARGETS];

  struct MoverRuntimeState State;
};

void moverBroadcastNewState(Moby* moby, enum MoverState state);
struct Guber* moverGetGuber(Moby* moby);
int moverHandleEvent(Moby* moby, GuberEvent* event);
void moverStart(void);
void moverInit(void);
void moverCleanup(void);

#endif // COMMON_MOVER_H
