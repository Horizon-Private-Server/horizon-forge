/***************************************************
 * FILENAME :		mover.c
 * 
 * DESCRIPTION :
 * 		Handles logic for the movers.
 * 		
 * AUTHOR :			Daniel "Dnawrkshp" Gerendasy
 */

#include <stddef.h>
#include <tamtypes.h>

#include <libdl/dl.h>
#include <libdl/player.h>
#include <libdl/pad.h>
#include <libdl/time.h>
#include <libdl/net.h>
#include <libdl/game.h>
#include <libdl/spline.h>
#include <libdl/string.h>
#include <libdl/stdlib.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/stdio.h>
#include <libdl/gamesettings.h>
#include <libdl/dialog.h>
#include <libdl/sound.h>
#include <libdl/patch.h>
#include <libdl/ui.h>
#include <libdl/graphics.h>
#include <libdl/spawnpoint.h>
#include <libdl/color.h>
#include <libdl/utils.h>
#include <libdl/random.h>
#include "maputils.h"
#include "mover.h"

#if DEBUG
#define DLOG(moby, format, ...) if (((struct MoverPVar*)moby->PVar)->Log) { DPRINTF("uid:%d " format, (moby)->UID, ##__VA_ARGS__); }
#else
#define DLOG(moby, format, ...)
#endif

#define MOVER_MAX_TRACKED_MOVERS              (32)
#define MOVER_MAX_TRACKED_TARGETS             (128)
#define MOVER_MAX_TARGET_MOVERS               (8)

#if MOVER_MAX_TRACKED_MOVERS > 255
#error mover runtime indices must fit in a byte
#endif

enum MoverBuildState {
  MOVER_BUILD_PENDING = 0,
  MOVER_BUILD_IN_PROGRESS,
  MOVER_BUILD_READY,
};

struct MoverRuntime
{
  Moby* Moby;
  Moby* Parent;
  s16 UID;
  s16 ParentUID;
  u8 AttachedType;
  u8 AttachedAlign;
  u8 RelativeToTargetRotation;

  // enum MoverBuildState
  u8 Built;

  float ParentPosition[3];
  float ParentRotation[3];
  float PositionDelta[3];
  float TranslationDelta[3];
  float RotationDelta[3];
};

struct MoverTarget
{
  Moby* Moby;
  SpawnPoint* Cuboid;
  s16 UID;

  // enum MoverBuildState
  u8 Built;

  // runtime index + 1; zero is unused
  u8 OrbitMover;
  u8 Movers[MOVER_MAX_TARGET_MOVERS];
  float MotionRotation[MOVER_MAX_TARGET_MOVERS][3];

  // world position, or parent-local offset while orbiting
  float BasePosition[3];
  float BaseRotation[3];
  float Position[3];
  float Rotation[3];
};

int moverInitialized = 0;
// loaded data initializes the pointers even before Init; raw maps do not clear bss
struct MoverRuntime* moverRuntimes __attribute__((section(".data"))) = NULL;
struct MoverTarget* moverTargets __attribute__((section(".data"))) = NULL;

//--------------------------------------------------------------------------
void moverCopyVector(float* out, const float* in)
{
  out[0] = in[0];
  out[1] = in[1];
  out[2] = in[2];
}

//--------------------------------------------------------------------------
void moverReadVector(VECTOR out, const float* in)
{
  // unpack xyz into an aligned vector for libdl
  moverCopyVector(out, in);
  out[3] = 0;
}

//--------------------------------------------------------------------------
struct MoverRuntime* moverRuntimeFromIndex(int idx)
{
  if (!moverRuntimes) return NULL;
  if (idx <= 0 || idx > MOVER_MAX_TRACKED_MOVERS) return NULL;
  return &moverRuntimes[idx - 1];
}

//--------------------------------------------------------------------------
float moverGetT(Moby* moby)
{
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;
  if (moby->State == MOVER_STATE_PAUSED) return pvars->State.TimePausedT;
  return pvars->State.TimeOffset + ((gameGetTime() - pvars->State.TimeStarted) / 1000.0);
}

//--------------------------------------------------------------------------
int moverWrapSplineIdx(Moby* moby, int idx, int dir)
{
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;

  if (pvars->AttachedType != MOVER_ATTACHED_SPLINE) return idx;
  if (pvars->AttachedToSplineIdx < 0) return idx;

  Spline3D_t* spline = splineGetSpline(pvars->AttachedToSplineIdx);
  if (!spline || spline->Count <= 0) return idx;

  int nextIdx = idx + dir;
  if (nextIdx < 0 && pvars->SplineLoop == MOVER_MOTION_PING_PONG) nextIdx = -nextIdx;
  else if (nextIdx < 0) nextIdx += spline->Count;

  return nextIdx % spline->Count;
}

//--------------------------------------------------------------------------
void moverGetTurnEase(VECTOR outRot, Moby* moby, int currIdx, int dir, float dist, float seglen)
{
  VECTOR dtCurr, dtLast, dtNext, r0, r1, up = {0, 0, 1, 0};
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;
  Spline3D_t* spline = splineGetSpline(pvars->AttachedToSplineIdx);

  int lastIdx = moverWrapSplineIdx(moby, currIdx, -dir);
  int nextIdx = moverWrapSplineIdx(moby, currIdx, dir);
  int nextIdx2 = moverWrapSplineIdx(moby, nextIdx, dir);

  vector_subtract(dtCurr, spline->Points[nextIdx], spline->Points[currIdx]);
  vector_subtract(dtNext, spline->Points[nextIdx2], spline->Points[nextIdx]);
  vector_subtract(dtLast, spline->Points[currIdx], spline->Points[lastIdx]);

  // skip duplicate nodes at the spline seam
  if (vector_sqrmag(dtNext) < 0.00001) {
    nextIdx2 = moverWrapSplineIdx(moby, nextIdx2, dir);
    vector_subtract(dtNext, spline->Points[nextIdx2], spline->Points[nextIdx]);
  }

  // skip duplicate nodes at the spline seam
  if (vector_sqrmag(dtLast) < 0.00001) {
    lastIdx = moverWrapSplineIdx(moby, lastIdx, -dir);
    vector_subtract(dtLast, spline->Points[currIdx], spline->Points[lastIdx]);
  }

  float segT = (dist / seglen);
  float rDist = dist + 0.5;
  if (segT < 0.5) {
    vector_fromforwardup(r0, dtLast, up);
    vector_fromforwardup(r1, dtCurr, up);

    rDist = dist;
  } else {
    vector_fromforwardup(r0, dtCurr, up);
    vector_fromforwardup(r1, dtNext, up);
    rDist = dist - seglen;
  }

  // cubic ease in and out
  float rT = clamp(0.5 + (rDist * pvars->SplineTurnSpeed * (1 / 60.0)), 0, 1);
  if (rT < 0.5) {
    rT = 4 * rT * rT * rT;
  } else {
    float f = (2 * rT) - 2;
    rT = 0.5 * f * f * f + 1;
  }

  // lerp
  outRot[0] = lerpfAngle(r0[0], r1[0], rT);
  outRot[1] = lerpfAngle(r0[1], r1[1], rT);
  outRot[2] = lerpfAngle(r0[2], r1[2], rT);
}

//--------------------------------------------------------------------------
void moverInitTVec(VECTOR out, VECTOR offset, float t, int freq)
{
  if (freq > 0) {
    // cyclic offsets are multiples of pi
    out[0] = cosf(t + offset[0] * MATH_PI);
    out[1] = cosf(t + offset[1] * MATH_PI);
    out[2] = cosf(t + offset[2] * MATH_PI);
  } else {
    out[0] = t + offset[0];
    out[1] = t + offset[1];
    out[2] = t + offset[2];
  }
}

//--------------------------------------------------------------------------
void moverInitSpline(Moby* moby)
{
  int i;
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;

  if (pvars->AttachedType != MOVER_ATTACHED_SPLINE) return;
  if (pvars->AttachedToSplineIdx < 0) return;
  Spline3D_t* spline = splineGetSpline(pvars->AttachedToSplineIdx);
  if (!spline || spline->Count <= 0) return;

  // reset direction
  pvars->State.CurrentSplineDir = 1;
  pvars->State.TimeOffset = 0;

  // snap to pos
  VECTOR snapToPos;
  vector_copy(snapToPos, spline->Points[0]);

  // randomize start point
  int startIdx = 0;
  float startEdgeT = 0;
  if (pvars->SplineRandomizeStart) {
    randSeed(pvars->State.TimeStarted * moby->UID);
    startIdx = rand(spline->Count - 1);
    startEdgeT = pvars->SplineRandomizeStart == MOVER_RANDSPLINE_VERTEX ? 0 : randRange(0, 1);

    // randomize placement when spline motion is disabled
    if (pvars->SplineSpeed == 0) {
      // clamp random placement at the end of a non-looping spline
      if (startIdx == (spline->Count - 1) && pvars->SplineLoop != MOVER_MOTION_LOOP)
        startEdgeT = 0;

      vector_lerp(snapToPos, spline->Points[startIdx], spline->Points[(startIdx + 1) % spline->Count], startEdgeT);
    }
  }

  // calculate length of spline
  VECTOR dt;
  for (i = 0; i < (spline->Count - 1); ++i) {
    vector_subtract(dt, spline->Points[i], spline->Points[i+1]);
    float segLen = vector_length(dt);

    if (i == startIdx && pvars->SplineRandomizeStart && pvars->SplineSpeed != 0) {
      pvars->State.TimeOffset = (pvars->State.CurrentSplineLen + (segLen * startEdgeT)) / pvars->SplineSpeed;
    }

    pvars->State.CurrentSplineLen += segLen;
  }

  DLOG(moby, "start idx:%d edgeT:%f (t:%f len:%f)\n", startIdx, startEdgeT, pvars->State.TimeOffset, pvars->State.CurrentSplineLen);

  // snap to
  if (pvars->AttachedInitSnapTo) {
    for (i = 0; i < MOVER_MAX_TARGETS; ++i) {
      if (pvars->MobyTargets[i]) {
        vector_copy(pvars->MobyTargets[i]->Position, snapToPos);
      }
      if (pvars->CuboidTargets[i] >= 0) {
        vector_copy(&spawnPointGet(pvars->CuboidTargets[i])->M0[12], snapToPos);
      }
    }
  }
}

//--------------------------------------------------------------------------
void moverMoveSpline(Moby* moby, VECTOR outPosDelta, VECTOR outRotDelta)
{
  VECTOR dt;
  VECTOR up = {0, 0, 1, 0};
  int i;
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;
  float t = moverGetT(moby);

  if (pvars->AttachedType != MOVER_ATTACHED_SPLINE) return;
  if (pvars->AttachedToSplineIdx < 0) return;

  Spline3D_t* spline = splineGetSpline(pvars->AttachedToSplineIdx);
  if (!spline || spline->Count <= 0) return;

  int startIdx = 0;
  int endIdx = spline->Count - 1;

  // determine direction
  if (!pvars->State.CurrentSplineDir) {
    pvars->State.CurrentSplineDir = 1;
  }

  // calculate length of spline
  if (pvars->State.CurrentSplineLen == 0) {
    for (i = 0; i < (spline->Count - 1); ++i) {
      vector_subtract(dt, spline->Points[i], spline->Points[i+1]);
      pvars->State.CurrentSplineLen += vector_length(dt);
    }
  }

  // calculate distance and loop iteration
  int dir = pvars->State.CurrentSplineDir * (pvars->SplineSpeed >= 0 ? 1 : -1);
  float dist = t * fabsf(pvars->SplineSpeed);
  int iter = floorf(dist / pvars->State.CurrentSplineLen);

  // handle special looping rules
  if (pvars->SplineLoop == MOVER_MOTION_NONE && iter > 0) {
    if (dir > 0) { // stop at cap node (or start node, 0,0,0 rel)
      vector_subtract(outPosDelta, spline->Points[endIdx], spline->Points[startIdx]);
      vector_subtract(dt, spline->Points[endIdx], spline->Points[endIdx - 1]);
      vector_fromforwardup(outRotDelta, dt, up);
    }

    if (gameAmIHost()) {
      moverBroadcastNewState(moby, MOVER_STATE_COMPLETED);
    }
    return;
  } else if (pvars->SplineLoop == MOVER_MOTION_PING_PONG) {
    dir *= (iter % 2) ? -1 : 1; // flip flop direction for each loop
  }

  // keep distance within the current iteration
  dist = dist - (iter * pvars->State.CurrentSplineLen);
  for (i = 0; i < (spline->Count - 1); ++i) {
    int idx = (dir < 0) ? (spline->Count - i - 1) : i;
    int nextIdx = idx + dir;
    int lastIdx = idx - dir;
    if (lastIdx < 0 && pvars->SplineLoop == MOVER_MOTION_PING_PONG) lastIdx = -lastIdx;
    else if (lastIdx < 0) lastIdx += spline->Count;
    vector_subtract(dt, spline->Points[nextIdx], spline->Points[idx]);
    float seglen = vector_length(dt);
    if (seglen > dist) {

      // compute last rotation, lerp from last to current
      if (pvars->SplineTurnSpeed > 0) {
        moverGetTurnEase(outRotDelta, moby, idx, dir, dist, seglen);
      } else {
        vector_fromforwardup(outRotDelta, dt, up);
      }

      vector_scale(dt, dt, dist / seglen);
      vector_add(dt, dt, spline->Points[idx]);
      vector_subtract(outPosDelta, dt, spline->Points[startIdx]);
      vector_copy(moby->Position, dt);
      break;
    }

    dist -= seglen;
  }
}

//--------------------------------------------------------------------------
int moverIsMobyOrbit(Moby* moby)
{
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;
  return pvars->AttachedType == MOVER_ATTACHED_MOBY
    && (pvars->AttachedAlign == MOVER_ATTACHED_ALIGN_ORBIT_YAW || pvars->AttachedAlign == MOVER_ATTACHED_ALIGN_ORBIT_ALL);
}

//--------------------------------------------------------------------------
struct MoverRuntime* moverGetRuntime(Moby* moby)
{
  if (!moverTargets || !moverRuntimes) return NULL;
  int i;
  struct MoverRuntime* empty = NULL;

  // find existing state or a free slot
  for (i = 0; i < MOVER_MAX_TRACKED_MOVERS; ++i) {
    struct MoverRuntime* runtime = &moverRuntimes[i];
    if (runtime->Moby == moby && runtime->UID == moby->UID) return runtime;
    if (!runtime->Moby && !empty) empty = runtime;
  }

  if (empty) {
    memset(empty, 0, sizeof(*empty));
    empty->Moby = moby;
    empty->UID = moby->UID;
    empty->AttachedType = ((struct MoverPVar*)moby->PVar)->AttachedType;
    empty->AttachedAlign = ((struct MoverPVar*)moby->PVar)->AttachedAlign;
    empty->RelativeToTargetRotation = ((struct MoverPVar*)moby->PVar)->RelativeToTargetRotation;
  } else {
    static int logged = 0;
    if (!logged) printf("mover runtime table full (%d)\n", MOVER_MAX_TRACKED_MOVERS);
    logged = 1;
  }

  return empty;
}

//--------------------------------------------------------------------------
struct MoverTarget* moverFindTarget(Moby* moby, SpawnPoint* cuboid)
{
  if (!moverTargets || !moverRuntimes) return NULL;
  int i;
  for (i = 0; i < MOVER_MAX_TRACKED_TARGETS; ++i) {
    struct MoverTarget* target = &moverTargets[i];
    if (target->Moby == moby && target->Cuboid == cuboid && (moby || cuboid)) return target;
  }
  return NULL;
}

//--------------------------------------------------------------------------
void moverGetParentRotation(MATRIX out, const float* rotation, int align)
{
  matrix_unit(out);
  if (align == MOVER_ATTACHED_ALIGN_ORBIT_ALL) {
    matrix_rotate_x(out, out, rotation[0]);
    matrix_rotate_y(out, out, rotation[1]);
  }
  matrix_rotate_z(out, out, rotation[2]);
}

//--------------------------------------------------------------------------
void moverOffsetTargetBase(struct MoverTarget* target, VECTOR position, VECTOR rotation)
{
  VECTOR basePosition, baseRotation;
  moverReadVector(basePosition, target->BasePosition);
  moverReadVector(baseRotation, target->BaseRotation);
  struct MoverRuntime* orbit = moverRuntimeFromIndex(target->OrbitMover);

  // apply position changes in the base transform's space
  if (orbit) {
    MATRIX inverse;
    VECTOR local;
    moverGetParentRotation(inverse, orbit->ParentRotation, orbit->AttachedAlign);
    matrix_transpose(inverse, inverse);
    vector_apply(local, position, inverse);
    vector_add(basePosition, basePosition, local);
  } else {
    vector_add(basePosition, basePosition, position);
  }

  vector_add(baseRotation, baseRotation, rotation);
  vector_clampeuler(baseRotation, baseRotation);
  moverCopyVector(target->BasePosition, basePosition);
  moverCopyVector(target->BaseRotation, baseRotation);
}

//--------------------------------------------------------------------------
void moverGetTargetPositionDelta(VECTOR out, struct MoverTarget* target, int idx)
{
  struct MoverRuntime* runtime = moverRuntimeFromIndex(target->Movers[idx]);
  moverReadVector(out, runtime->PositionDelta);
  if (!runtime->RelativeToTargetRotation) return;

  // rotate only configured translation, leaving spline and parent motion in world space
  MATRIX rotation;
  VECTOR translation, local;
  moverGetParentRotation(rotation, target->MotionRotation[idx], MOVER_ATTACHED_ALIGN_ORBIT_ALL);
  moverReadVector(translation, runtime->TranslationDelta);
  vector_apply(local, translation, rotation);
  vector_subtract(out, out, translation);
  vector_add(out, out, local);
}

//--------------------------------------------------------------------------
void moverRemoveTargetMover(struct MoverTarget* target, int idx)
{
  struct MoverRuntime* runtime = moverRuntimeFromIndex(target->Movers[idx]);
  if (!runtime) return;

  // restore the world-space base when orbiting stops
  if (target->OrbitMover == target->Movers[idx]) {
    MATRIX rotation;
    VECTOR position, parentPosition;
    moverGetParentRotation(rotation, runtime->ParentRotation, runtime->AttachedAlign);
    moverReadVector(position, target->BasePosition);
    moverReadVector(parentPosition, runtime->ParentPosition);
    vector_apply(position, position, rotation);
    vector_add(position, position, parentPosition);
    moverCopyVector(target->BasePosition, position);
    target->OrbitMover = 0;
  }

  // keep the last contribution when removing a mover
  VECTOR position, rotation;
  moverGetTargetPositionDelta(position, target, idx);
  moverReadVector(rotation, runtime->RotationDelta);
  moverOffsetTargetBase(target, position, rotation);
  target->Movers[idx] = 0;
}

//--------------------------------------------------------------------------
void moverDetachRuntime(struct MoverRuntime* runtime)
{
  int i, j;
  if (!moverTargets || !moverRuntimes || !runtime) return;

  // detach from every target before clearing cached motion
  int idx = (runtime - moverRuntimes) + 1;
  for (i = 0; i < MOVER_MAX_TRACKED_TARGETS; ++i) {
    struct MoverTarget* target = &moverTargets[i];
    for (j = 0; j < MOVER_MAX_TARGET_MOVERS; ++j) {
      if (target->Movers[j] == idx) moverRemoveTargetMover(target, j);
    }
  }

  memset(runtime->TranslationDelta, 0, sizeof(runtime->TranslationDelta));
  memset(runtime->PositionDelta, 0, sizeof(runtime->PositionDelta));
  memset(runtime->RotationDelta, 0, sizeof(runtime->RotationDelta));
}

//--------------------------------------------------------------------------
void moverRegisterTarget(struct MoverRuntime* runtime, Moby* moby, SpawnPoint* cuboid)
{
  if (!moverTargets || !moverRuntimes || !runtime) return;
  int i;
  int slot = -1;
  int idx = (runtime - moverRuntimes) + 1;
  struct MoverTarget* target = moverFindTarget(moby, cuboid);

  // find target or a free slot
  if (!target) {
    for (i = 0; i < MOVER_MAX_TRACKED_TARGETS; ++i) {
      if (!moverTargets[i].Moby && !moverTargets[i].Cuboid) {
        target = &moverTargets[i];
        memset(target, 0, sizeof(*target));
        target->Moby = moby;
        target->Cuboid = cuboid;
        target->UID = moby ? moby->UID : 0;
        moverCopyVector(target->BasePosition, moby ? moby->Position : &cuboid->M0[12]);
        moverCopyVector(target->BaseRotation, moby ? moby->Rotation : &cuboid->M1[12]);
        moverCopyVector(target->Position, target->BasePosition);
        moverCopyVector(target->Rotation, target->BaseRotation);
        break;
      }
    }
  }

  if (!target) {
    static int logged = 0;
    if (!logged) printf("mover target table full (%d)\n", MOVER_MAX_TRACKED_TARGETS);
    logged = 1;
    return;
  }

  // find an existing binding or a free contributor slot
  for (i = 0; i < MOVER_MAX_TARGET_MOVERS; ++i) {
    if (target->Movers[i] == idx) return;
    if (!target->Movers[i] && slot < 0) slot = i;
  }

  if (slot < 0) {
    static int logged = 0;
    if (!logged) printf("mover target contributor table full (%d)\n", MOVER_MAX_TARGET_MOVERS);
    logged = 1;
    return;
  }

  if (moverIsMobyOrbit(runtime->Moby) && target->OrbitMover) return;

  // preserve placement when adding a target
  VECTOR position, rotation;
  moverCopyVector(target->MotionRotation[slot], moby ? moby->Rotation : &cuboid->M1[12]);
  target->Movers[slot] = idx;
  moverGetTargetPositionDelta(position, target, slot);
  moverReadVector(rotation, runtime->RotationDelta);
  vector_scale(position, position, -1);
  vector_scale(rotation, rotation, -1);
  moverOffsetTargetBase(target, position, rotation);

  // cache the attachment in parent space
  if (moverIsMobyOrbit(runtime->Moby)) {
    MATRIX inverse;
    VECTOR parentPosition;
    target->OrbitMover = idx;
    moverGetParentRotation(inverse, runtime->ParentRotation, runtime->AttachedAlign);
    matrix_transpose(inverse, inverse);
    moverReadVector(position, target->BasePosition);
    moverReadVector(parentPosition, runtime->ParentPosition);
    vector_subtract(position, position, parentPosition);
    vector_apply(position, position, inverse);
    moverCopyVector(target->BasePosition, position);
  }
}

//--------------------------------------------------------------------------
void moverRegisterTargets(struct MoverRuntime* runtime)
{
  int i;
  struct MoverPVar* pvars = (struct MoverPVar*)runtime->Moby->PVar;
  for (i = 0; i < MOVER_MAX_TARGETS; ++i) {
    Moby* moby = pvars->MobyTargets[i];
    if (moby && !mobyIsDestroyed(moby)) moverRegisterTarget(runtime, moby, NULL);
    int idx = pvars->CuboidTargets[i];
    if (idx >= 0 && idx < spawnPointGetCount()) moverRegisterTarget(runtime, NULL, spawnPointGet(idx));
  }
}

//--------------------------------------------------------------------------
int moverHasTarget(struct MoverRuntime* runtime, struct MoverTarget* target)
{
  int i;
  struct MoverPVar* pvars = (struct MoverPVar*)runtime->Moby->PVar;
  for (i = 0; i < MOVER_MAX_TARGETS; ++i) {
    if (target->Moby && pvars->MobyTargets[i] == target->Moby) return 1;
    int idx = pvars->CuboidTargets[i];
    if (target->Cuboid && idx >= 0 && idx < spawnPointGetCount() && spawnPointGet(idx) == target->Cuboid) return 1;
  }
  return 0;
}

//--------------------------------------------------------------------------
void moverPruneTargets(void)
{
  if (!moverTargets || !moverRuntimes) return;
  int i, j;
  for (i = 0; i < MOVER_MAX_TRACKED_TARGETS; ++i) {
    struct MoverTarget* target = &moverTargets[i];
    if (!target->Moby && !target->Cuboid) continue;

    // discard destroyed or replaced targets
    if (target->Moby && (mobyIsDestroyed(target->Moby) || target->Moby->UID != target->UID)) {
      memset(target, 0, sizeof(*target));
      continue;
    }

    // preserve changes made outside movers
    VECTOR position, rotation;
    moverReadVector(position, target->Position);
    vector_subtract(position, target->Moby ? target->Moby->Position : &target->Cuboid->M0[12], position);
    moverReadVector(rotation, target->Rotation);
    vector_subtract(rotation, target->Moby ? target->Moby->Rotation : &target->Cuboid->M1[12], rotation);
    vector_clampeuler(rotation, rotation);
    if (position[0] || position[1] || position[2] || rotation[0] || rotation[1] || rotation[2]) {
      moverOffsetTargetBase(target, position, rotation);
    }

    // remove stale bindings
    int count = 0;
    for (j = 0; j < MOVER_MAX_TARGET_MOVERS; ++j) {
      struct MoverRuntime* runtime = moverRuntimeFromIndex(target->Movers[j]);
      if (!runtime) continue;
      Moby* moby = runtime->Moby;
      if (!moby || mobyIsDestroyed(moby) || moby->UID != runtime->UID || !moby->PVar
        || (moby->State != MOVER_STATE_ACTIVATED && moby->State != MOVER_STATE_PAUSED)
        || !moverHasTarget(runtime, target)) {
        moverRemoveTargetMover(target, j);
      } else {
        ++count;
      }
    }

    // release targets with no contributors
    if (!count) memset(target, 0, sizeof(*target));
    else target->Built = MOVER_BUILD_PENDING;
  }

  // release destroyed or replaced movers
  for (i = 0; i < MOVER_MAX_TRACKED_MOVERS; ++i) {
    struct MoverRuntime* runtime = &moverRuntimes[i];
    if (runtime->Moby && (mobyIsDestroyed(runtime->Moby) || runtime->Moby->UID != runtime->UID || !runtime->Moby->PVar)) {
      memset(runtime, 0, sizeof(*runtime));
    }
  }
}

//--------------------------------------------------------------------------
void moverInitMoby(Moby* moby)
{
  int i;
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;

  if (pvars->AttachedType != MOVER_ATTACHED_MOBY) return;

  struct MoverRuntime* runtime = moverGetRuntime(moby);
  if (!runtime) return;

  // restart attachment motion without undoing the current placement
  moverDetachRuntime(runtime);

  runtime->AttachedType = pvars->AttachedType;
  runtime->AttachedAlign = pvars->AttachedAlign;
  moverCopyVector(pvars->State.MobyLastPosition, runtime->ParentPosition);
  moverCopyVector(pvars->State.MobyLastRotation, runtime->ParentRotation);
  if (!pvars->AttachedToMoby || mobyIsDestroyed(pvars->AttachedToMoby)) {
    pvars->AttachedToMoby = NULL;
    runtime->Parent = NULL;
    return;
  }

  runtime->Parent = pvars->AttachedToMoby;
  runtime->ParentUID = runtime->Parent->UID;
  moverCopyVector(runtime->ParentPosition, runtime->Parent->Position);
  moverCopyVector(runtime->ParentRotation, runtime->Parent->Rotation);

  // snap to
  if (pvars->AttachedInitSnapTo) {
    for (i = 0; i < MOVER_MAX_TARGETS; ++i) {
      if (pvars->MobyTargets[i]) {
        vector_copy(pvars->MobyTargets[i]->Position, pvars->AttachedToMoby->Position);
      }
      if (pvars->CuboidTargets[i] >= 0) {
        vector_copy(&spawnPointGet(pvars->CuboidTargets[i])->M0[12], pvars->AttachedToMoby->Position);
      }
    }
  }

  vector_copy(pvars->State.MobyLastPosition, pvars->AttachedToMoby->Position);
  vector_copy(pvars->State.MobyLastRotation, pvars->AttachedToMoby->Rotation);
}

//--------------------------------------------------------------------------
void moverMove(Moby* moby, VECTOR outPosDelta, VECTOR outRotDelta)
{
  VECTOR velocity, acceleration, delta, tvec;
  VECTOR splinePosDelta = {0, 0, 0, 0}, splineRotDelta = {0, 0, 0, 0};
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;

  switch (pvars->AttachedType) {
    case MOVER_ATTACHED_SPLINE:
    {
      moverMoveSpline(moby, splinePosDelta, splineRotDelta);
      break;
    }
  }

  // don't rotate if not align
  if (!pvars->AttachedAlign) {
    vector_write(splineRotDelta, 0);
  }

  float t = moverGetT(moby);

  // calculate motion from elapsed time to keep clients in sync
  // avoid accumulating velocity each frame

  // translation
  moverInitTVec(tvec, pvars->FrequencyStart, t * pvars->Speed, pvars->Frequency);
  vector_multiply(velocity, pvars->Velocity, tvec);
  if (pvars->Frequency > 0) {
    vector_copy(delta, velocity);
  } else {
    vector_multiply(tvec, tvec, tvec);
    vector_scale(tvec, tvec, 0.5);
    vector_multiply(acceleration, pvars->Acceleration, tvec);
    vector_add(delta, velocity, acceleration);
  }
  struct MoverRuntime* runtime = moverGetRuntime(moby);
  if (runtime) moverCopyVector(runtime->TranslationDelta, delta);
  vector_add(delta, delta, splinePosDelta);
  vector_copy(outPosDelta, delta);

  // rotation
  moverInitTVec(tvec, pvars->AngularFrequencyStart, t * pvars->AngularSpeed, pvars->AngularFrequency);
  vector_multiply(velocity, pvars->AngularVelocity, tvec);
  if (pvars->AngularFrequency > 0) {
    vector_copy(delta, velocity);
  } else {
    vector_multiply(tvec, tvec, tvec);
    vector_scale(tvec, tvec, 0.5);
    vector_multiply(acceleration, pvars->AngularAcceleration, tvec);
    vector_add(delta, velocity, acceleration);
  }
  vector_add(delta, delta, splineRotDelta);
  vector_clampeuler(delta, delta);
  vector_copy(outRotDelta, delta);
}

//--------------------------------------------------------------------------
void moverApplyMoby(Moby* target, const float* position, const float* rotation)
{
  if (target->Position[0] == position[0]
    && target->Position[1] == position[1]
    && target->Position[2] == position[2]
    && target->Rotation[0] == rotation[0]
    && target->Rotation[1] == rotation[1]
    && target->Rotation[2] == rotation[2]) return;

  // save the previous transform for grounded players
  MATRIX mWorld;
  memcpy(mWorld, target->M0_03, sizeof(VECTOR) * 3);
  vector_copy(&mWorld[12], target->Position);

  // apply the final transform
  moverCopyVector(target->Position, position);
  moverCopyVector(target->Rotation, rotation);
  if ((target->ModeBits & MOBY_MODE_BIT_NO_POST_UPDATE) == 0) {
    mobyUpdateTransform(target);
  }
  mobyApplyTransformationToAttachedPlayers(target, mWorld);
}

//--------------------------------------------------------------------------
void moverApplyCuboid(SpawnPoint* target, const float* position, const float* rotation)
{
  moverCopyVector(&target->M0[12], position);
  moverCopyVector(&target->M1[12], rotation);
}

//--------------------------------------------------------------------------
void moverBuildTarget(struct MoverTarget* target);

//--------------------------------------------------------------------------
void moverBuildRuntime(struct MoverRuntime* runtime)
{
  if (runtime->Built != MOVER_BUILD_PENDING) return;

  runtime->Built = MOVER_BUILD_IN_PROGRESS;
  Moby* moby = runtime->Moby;
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;
  VECTOR position, rotation;
  moverReadVector(position, runtime->PositionDelta);
  moverReadVector(rotation, runtime->RotationDelta);

  if (pvars->AttachedType == MOVER_ATTACHED_MOBY) {
    // resolve managed parents before reading their pose
    Moby* parent = pvars->AttachedToMoby;
    if (parent && !mobyIsDestroyed(parent) && parent->UID == runtime->ParentUID) {
      struct MoverTarget* target = moverFindTarget(parent, NULL);
      if (target && target->Built == MOVER_BUILD_PENDING) moverBuildTarget(target);
      moverCopyVector(runtime->ParentPosition, target && target->Built == MOVER_BUILD_READY ? target->Position : parent->Position);
      moverCopyVector(runtime->ParentRotation, target && target->Built == MOVER_BUILD_READY ? target->Rotation : parent->Rotation);
    } else {
      // keep the last parent pose if it disappears
      pvars->AttachedToMoby = NULL;
    }

    // inherit parent motion relative to the starting pose
    VECTOR delta;
    if (!moverIsMobyOrbit(moby)) {
      moverReadVector(delta, runtime->ParentPosition);
      vector_subtract(delta, delta, pvars->State.MobyLastPosition);
      vector_add(position, position, delta);
    }
    if (pvars->AttachedAlign != MOVER_ATTACHED_ALIGN_NONE) {
      moverReadVector(delta, runtime->ParentRotation);
      vector_subtract(delta, delta, pvars->State.MobyLastRotation);
      vector_clampeuler(delta, delta);
      if (pvars->AttachedAlign == MOVER_ATTACHED_ALIGN_ORBIT_YAW) {
        delta[0] = 0;
        delta[1] = 0;
      }
      vector_add(rotation, rotation, delta);
      vector_clampeuler(rotation, rotation);
    }
    moverCopyVector(moby->Position, runtime->ParentPosition);
  }

  // cache resolved motion for all targets
  moverCopyVector(runtime->PositionDelta, position);
  moverCopyVector(runtime->RotationDelta, rotation);
  vector_copy(pvars->State.LastAppliedPositionDelta, position);
  vector_copy(pvars->State.LastAppliedRotationDelta, rotation);
  vector_copy(pvars->State.MoverLastPosition, moby->Position);
  runtime->Built = MOVER_BUILD_READY;
}

//--------------------------------------------------------------------------
void moverBuildTarget(struct MoverTarget* target)
{
  int i;
  if (target->Built != MOVER_BUILD_PENDING) return;

  // resolve contributions and parent dependencies
  target->Built = MOVER_BUILD_IN_PROGRESS;
  for (i = 0; i < MOVER_MAX_TARGET_MOVERS; ++i) {
    struct MoverRuntime* runtime = moverRuntimeFromIndex(target->Movers[i]);
    if (runtime) moverBuildRuntime(runtime);
  }

  VECTOR position, rotation, delta;
  moverReadVector(position, target->BasePosition);
  moverReadVector(rotation, target->BaseRotation);
  struct MoverRuntime* orbit = moverRuntimeFromIndex(target->OrbitMover);

  // rebuild the orbit from its cached local offset
  if (orbit) {
    MATRIX parentRotation;
    moverGetParentRotation(parentRotation, orbit->ParentRotation, orbit->AttachedAlign);
    vector_apply(position, position, parentRotation);
    moverReadVector(delta, orbit->ParentPosition);
    vector_add(position, position, delta);
  }

  // compose all mover contributions from the base transform
  for (i = 0; i < MOVER_MAX_TARGET_MOVERS; ++i) {
    struct MoverRuntime* runtime = moverRuntimeFromIndex(target->Movers[i]);
    if (!runtime) continue;
    moverGetTargetPositionDelta(delta, target, i);
    vector_add(position, position, delta);
    moverReadVector(delta, runtime->RotationDelta);
    vector_add(rotation, rotation, delta);
    vector_clampeuler(rotation, rotation);
  }

  // keep the final pose to detect external changes next frame
  moverCopyVector(target->Position, position);
  moverCopyVector(target->Rotation, rotation);
  target->Built = MOVER_BUILD_READY;
}

//--------------------------------------------------------------------------
void moverOnStateChanged(Moby* moby)
{
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;

  if (moby->State != MOVER_STATE_ACTIVATED && moby->State != MOVER_STATE_PAUSED) {
    moverDetachRuntime(moverGetRuntime(moby));
    memset(&pvars->State, 0, sizeof(pvars->State));
    pvars->State.TimeStarted = -1;
  }
}

//--------------------------------------------------------------------------
void moverBroadcastNewState(Moby* moby, enum MoverState state)
{
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;
  int time = gameGetTime();

  // create event
  GuberEvent* guberEvent = guberCreateEvent(moby, MOVER_EVENT_SET_STATE);
  if (guberEvent) {
    guberEventWrite(guberEvent, &state, 4);
    guberEventWrite(guberEvent, &time, 4);

    // queued states take precedence over the default
    pvars->Init = 1;
  }
}

//--------------------------------------------------------------------------
void moverUpdate(Moby* moby)
{
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;
  struct MoverRuntime* runtime = moverGetRuntime(moby);
  if (!runtime) return;
  runtime->Built = MOVER_BUILD_READY;

  // initialize by sending first state
  if (!pvars->Init) {
    if (gameAmIHost() && moverInitialized) {
      moverBroadcastNewState(moby, pvars->DefaultState);
    }
    return;
  }

  // detect state changes
  if ((moby->Triggers & 1) == 0) {
    moverOnStateChanged(moby);
    moby->Triggers |= 1;
  }

  // keep cached motion while paused
  if (moby->State == MOVER_STATE_PAUSED) {
    moverRegisterTargets(runtime);
    return;
  }
  if (moby->State != MOVER_STATE_ACTIVATED) return;

  // stop at the runtime limit
  float t = moverGetT(moby);
  if (pvars->RuntimeSeconds > 0 && t > pvars->RuntimeSeconds) {
    if (gameAmIHost()) moverBroadcastNewState(moby, MOVER_STATE_COMPLETED);
    return;
  }

  // detect attachment changes
  Moby* parent = pvars->AttachedToMoby;
  int changed = runtime->AttachedType != pvars->AttachedType || runtime->AttachedAlign != pvars->AttachedAlign;
  if (pvars->AttachedType == MOVER_ATTACHED_MOBY && parent && !mobyIsDestroyed(parent)
    && (runtime->Parent != parent || runtime->ParentUID != parent->UID)) changed = 1;

  // keep placement when changing the attachment
  if (changed) {
    moverDetachRuntime(runtime);
    runtime->AttachedType = pvars->AttachedType;
    runtime->AttachedAlign = pvars->AttachedAlign;
    if (pvars->AttachedType == MOVER_ATTACHED_MOBY && parent && !mobyIsDestroyed(parent)) {
      runtime->Parent = parent;
      runtime->ParentUID = parent->UID;
      moverCopyVector(runtime->ParentPosition, parent->Position);
      moverCopyVector(runtime->ParentRotation, parent->Rotation);
    }
    moverCopyVector(pvars->State.MobyLastPosition, runtime->ParentPosition);
    moverCopyVector(pvars->State.MobyLastRotation, runtime->ParentRotation);
  } else {
    moverRegisterTargets(runtime);
  }

  // evaluate configured motion
  VECTOR position, rotation;
  moverMove(moby, position, rotation);
  moverCopyVector(runtime->PositionDelta, position);
  moverCopyVector(runtime->RotationDelta, rotation);
  if (changed) moverRegisterTargets(runtime);
  runtime->Built = MOVER_BUILD_PENDING;
}

//--------------------------------------------------------------------------
void moverOnGuberCreated(Moby* moby)
{
  int i;
  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;

  // update movers from moverStart before applying shared targets
  moby->PUpdate = NULL;
  moby->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;

  // set default state
  memset(&pvars->State, 0, sizeof(pvars->State));
  pvars->Init = 0;
  pvars->State.TimeStarted = -1;

  // update pvars target references
  for (i = 0; i < MOVER_MAX_TARGETS; ++i) {
    pvars->MobyTargets[i] = mobyGetFromIdxOrNull((int)pvars->MobyTargets[i]);
    DLOG(moby, "mover %08X found target %d %08X\n", (u32)moby, i, (u32)pvars->MobyTargets[i]);
  }

  if (pvars->AttachedType == MOVER_ATTACHED_MOBY) {
    pvars->AttachedToMoby = mobyGetFromIdxOrNull((int)pvars->AttachedToMoby);
  }
  moverGetRuntime(moby);
}

//--------------------------------------------------------------------------
int moverHandleEvent_SetState(Moby* moby, GuberEvent* event)
{
  int state, time;
  if (!moby || !moby->PVar)
    return 0;

  struct MoverPVar* pvars = (struct MoverPVar*)moby->PVar;
  int lastState = moby->State;
  float moverT = moverGetT(moby);

  // read event
  guberEventRead(event, &state, 4);
  guberEventRead(event, &time, 4);
  mobySetState(moby, state, -1);
  pvars->Init = 1;

  // resume
  if (lastState == MOVER_STATE_PAUSED && state == MOVER_STATE_ACTIVATED) {
    pvars->State.TimeStarted = time - (int)(moverT * 1000);
  } else if (moby->State == MOVER_STATE_ACTIVATED) {
    pvars->State.TimeStarted = time;
    moverInitSpline(moby);
    moverInitMoby(moby);
  } else if (moby->State == MOVER_STATE_PAUSED) {
    pvars->State.TimePausedT = moverT;
  }

  return 0;
}

//--------------------------------------------------------------------------
struct Guber* moverGetGuber(Moby* moby)
{
  if (moby->OClass == MOVER_OCLASS && moby->PVar)
    return moby->Guber;

  return 0;
}

//--------------------------------------------------------------------------
int moverHandleEvent(Moby* moby, GuberEvent* event)
{
  if (!moby || !event)
    return 0;

  if (isInGame() && !mobyIsDestroyed(moby) && moby->OClass == MOVER_OCLASS && moby->PVar) {
    u32 upgradeEvent = event->NetEvent.EventID;

    switch (upgradeEvent) {
      case MOVER_EVENT_SET_STATE:
      {
        return moverHandleEvent_SetState(moby, event);
      }
      default:
      {
        DLOG(moby, "unhandle mover event %d\n", upgradeEvent);
        break;
      }
    }
  }

  return 0;
}

//--------------------------------------------------------------------------
void moverStart(void)
{
  if (!moverTargets || !moverRuntimes) return;
  int i, j;
  moverInitialized = 1;
  moverPruneTargets();

  // evaluate movers before rebuilding targets
  for (i = 0; i < MOVER_MAX_TRACKED_MOVERS; ++i) {
    if (moverRuntimes[i].Moby) moverUpdate(moverRuntimes[i].Moby);
  }

  // rebuild shared target transforms
  for (i = 0; i < MOVER_MAX_TRACKED_TARGETS; ++i) {
    struct MoverTarget* target = &moverTargets[i];
    if (!target->Moby && !target->Cuboid) continue;
    int count = 0;
    for (j = 0; j < MOVER_MAX_TARGET_MOVERS; ++j) {
      if (target->Movers[j]) ++count;
    }
    if (!count) {
      memset(target, 0, sizeof(*target));
      continue;
    }
    moverBuildTarget(target);
  }

  // apply each target once and carry grounded players
  for (i = 0; i < MOVER_MAX_TRACKED_TARGETS; ++i) {
    struct MoverTarget* target = &moverTargets[i];
    if (target->Built != MOVER_BUILD_READY) continue;
    if (target->Moby) moverApplyMoby(target->Moby, target->Position, target->Rotation);
    else moverApplyCuboid(target->Cuboid, target->Position, target->Rotation);
  }
}

//--------------------------------------------------------------------------
void moverInit(void)
{
  moverCleanup();
  moverInitialized = 0;
  int runtimeBytes = sizeof(*moverRuntimes) * MOVER_MAX_TRACKED_MOVERS;
  int targetBytes = sizeof(*moverTargets) * MOVER_MAX_TRACKED_TARGETS;
  moverRuntimes = malloc(runtimeBytes);
  if (moverRuntimes) moverTargets = malloc(targetBytes);
  if (moverRuntimes && moverTargets) {
    memset(moverRuntimes, 0, runtimeBytes);
    memset(moverTargets, 0, targetBytes);
  } else {
    printf("Unable to allocate mover state (%d bytes)\n", runtimeBytes + targetBytes);
    moverCleanup();
  }

  Moby* temp = mobySpawn(MOVER_OCLASS, 0);
  if (!temp)
    return;

  // set vtable callbacks
  MobyFunctions* mobyFunctionsPtr = mobyGetFunctions(temp);
  if (mobyFunctionsPtr) {
    mapInstallMobyFunctions(mobyFunctionsPtr);
    DPRINTF("MOVER oClass:%04X mClass:%02X func:%08X getGuber:%08X handleEvent:%08X\n", temp->OClass, temp->MClass, (u32)mobyFunctionsPtr, (u32)mobyFunctionsPtr->GetGuberObject, (u32)mobyFunctionsPtr->MobyEventHandler);
  }
  mobyDestroy(temp);

  // create gubers for movers
  Moby* moby = mobyListGetStart();
  while ((moby = mobyFindNextByOClass(moby, MOVER_OCLASS))) {
    if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct Guber* guber = guberGetOrCreateObjectByMoby(moby, -1, 1);
      DLOG(moby, "found mover %08X %08X\n", (u32)moby, (u32)guber);
      if (guber) {
        moverOnGuberCreated(moby);
      }
    }

    ++moby;
  }

  DPRINTF("mover pvar size %d\n", sizeof(struct MoverPVar));
}

//--------------------------------------------------------------------------
void moverCleanup(void)
{
  if (moverTargets) free(moverTargets);
  if (moverRuntimes) free(moverRuntimes);
  moverTargets = NULL;
  moverRuntimes = NULL;
}
