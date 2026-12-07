/***************************************************
 * FILENAME :    dreadgate.c
 *
 * DESCRIPTION :
 *      Animated solid gates with joint-driven box collision.
 */

#include <tamtypes.h>

#include <libdl/game.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/moby.h>
#include <libdl/sound.h>
#include <libdl/string.h>
#include <libdl/stdio.h>
#include "maputils.h"
#include "dreadgate.h"

//--------------------------------------------------------------------------
struct DreadGateRuntime* dreadGateGetRuntime(Moby* moby)
{
  if (!moby || moby->OClass != DREAD_GATE_OCLASS || !moby->PVar)
    return NULL;

  struct DreadGatePVar* pvars = moby->PVar;
  return pvars->Runtime.Moby == moby ? &pvars->Runtime : NULL;
}

//--------------------------------------------------------------------------
int dreadGateValidState(int state)
{
  return state >= DREAD_GATE_DISABLED && state <= DREAD_GATE_OPEN;
}

//--------------------------------------------------------------------------
void dreadGateUpdateSound(struct DreadGateRuntime* runtime, int moving)
{
  // discard finished sounds and handles whose channels have been reused
  if (runtime->SoundHandle != -1) {
    SoundData* sound = soundGetData(runtime->SoundHandle & 0x3f);
    if (sound->unique_id != ((u16)runtime->SoundHandle >> 6)
        || sound->pMoby != runtime->Moby || !sound->status)
      runtime->SoundHandle = -1;
  }

  // keep the same sound through reversals
  if (moving) {
    if (runtime->SoundHandle == -1)
      runtime->SoundHandle = (short)mobyPlaySoundByClass(0, 4, runtime->Moby, DREAD_GATE_OCLASS);
  } else if (runtime->SoundHandle != -1) {
    soundKillByHandle(runtime->SoundHandle);
    runtime->SoundHandle = -1;
  }
}

//--------------------------------------------------------------------------
float dreadGateGetProgress(struct DreadGateRuntime* runtime, int time)
{
  struct DreadGatePVar* pvars = runtime->Moby->PVar;

  if (runtime->AppliedState == DREAD_GATE_DISABLED)
    return runtime->StartProgress;

  float target = runtime->AppliedState == DREAD_GATE_OPEN ? 1 : 0;
  float seconds = runtime->AppliedState == DREAD_GATE_OPEN ? pvars->OpeningSeconds : pvars->ClosingSeconds;
  if (seconds <= 0)
    return target;

  // continue from the last state change so reversals preserve the current pose
  float elapsed = (time - runtime->TimeChanged) / 1000.0f;
  if (elapsed < 0)
    elapsed = 0;

  float step = elapsed / seconds;
  return target > runtime->StartProgress
    ? minf(target, runtime->StartProgress + step)
    : maxf(target, runtime->StartProgress - step);
}

//--------------------------------------------------------------------------
int dreadGateSetPose(Moby* moby, float progress)
{
  // use hold animations at either end of the transition
  int animation = DREAD_GATE_TRANSITION_ANIMATION;
  if (progress <= 0)
    animation = DREAD_GATE_CLOSED_ANIMATION;
  if (progress >= 1)
    animation = DREAD_GATE_OPEN_ANIMATION;

  if (!moby->PClass || animation >= *(u8*)((u8*)moby->PClass + 0x0c))
    return 0;

  if (moby->AnimSeqId != animation)
    mobyAnimTransition(moby, animation, 0, 0);

  if (!moby->AnimSeq || !moby->JointCache)
    return 0;

  // animation 1 runs from closed to open
  int frames = *(u8*)((u8*)moby->AnimSeq + 0x10);
  moby->AnimSpeed = 0;
  moby->AnimSeqT = progress > 0 && progress < 1 && frames > 1
    ? progress * (frames - 1) : 0;

  // evaluate joints even when the gate is offscreen
  moby->AnimFlags = (moby->AnimFlags & ~4) | 0x20;
  mobyUpdateTransform(moby);
  return 1;
}

//--------------------------------------------------------------------------
int dreadGateGetEdges(Moby* moby, VECTOR midpoint, float* span)
{
  if (!moby->JointCache || moby->Scale <= 0
      || DREAD_GATE_FIXED_JOINT >= (u8)moby->JointCnt || DREAD_GATE_MOVING_JOINT >= (u8)moby->JointCnt)
    return 0;

  // read model joints directly; mobyGetJointMatrix takes subskeleton ids
  MATRIX* joints = moby->JointCache;

  int i;
  for (i = 0; i < 3; ++i) {
    float a = joints[DREAD_GATE_FIXED_JOINT][12 + i] / 1024.0f;
    float b = joints[DREAD_GATE_MOVING_JOINT][12 + i] / 1024.0f;
    midpoint[i] = (a + b) * 0.5f;
    if (i == DREAD_GATE_HORIZONTAL_AXIS)
      *span = fabsf(b - a);
  }

  midpoint[3] = 0;
  return 1;
}

//--------------------------------------------------------------------------
int dreadGateFitClosedPose(struct DreadGateRuntime* runtime)
{
  Moby* moby = runtime->Moby;
  struct DreadGatePVar* pvars = moby->PVar;

  if (pvars->ClosedSize[0] <= 0 || pvars->ClosedSize[1] <= 0 || pvars->ClosedSize[2] <= 0)
    return 0;
  if (!dreadGateSetPose(moby, 0))
    return 0;

  // cache the closed span before applying the requested pose
  return dreadGateGetEdges(moby, runtime->ClosedMidpoint, &runtime->ClosedSpan)
    && runtime->ClosedSpan > 0.0001f;
}

//--------------------------------------------------------------------------
void dreadGateUpdateCollision(struct DreadGateRuntime* runtime)
{
  Moby* moby = runtime->Moby;
  Moby* collider = runtime->Collider;
  struct DreadGatePVar* pvars = moby->PVar;
  VECTOR midpoint, center, halfSize, delta;
  float span;

  if (!collider || mobyIsDestroyed(collider))
    return;

  if (moby->State == DREAD_GATE_DISABLED || (moby->ModeBits & MOBY_MODE_BIT_DISABLED)
      || !dreadGateGetEdges(moby, midpoint, &span)) {
    collider->CollActive = -1;
    return;
  }

  // move the center with the joints and shrink along the animated axis
  int axis = DREAD_GATE_HORIZONTAL_AXIS;
  float ratio = span / runtime->ClosedSpan;
  vector_copy(center, pvars->ClosedCenter);
  center[axis] = midpoint[axis] + (center[axis] - runtime->ClosedMidpoint[axis]) * ratio;

  // transform the local box into world space
  int i;
  float maxHalfSize = 0;
  vector_copy(collider->Position, moby->Position);
  for (i = 0; i < 3; ++i) {
    halfSize[i] = maxf(0.001f, pvars->ClosedSize[i] * (i == axis ? ratio : 1) * 0.5f) * moby->Scale;
    maxHalfSize = maxf(maxHalfSize, halfSize[i]);
    vector_scale(delta, &moby->M0_03[i * 4], center[i] * moby->Scale);
    vector_add(collider->Position, collider->Position, delta);
  }

  // update the bounds and grid before applying unequal axis scales
  // no post-update runs on the collider to overwrite its matrix
  collider->Scale = maxHalfSize;
  vector_copy(collider->Rotation, moby->Rotation);
  collider->ModeBits &= ~MOBY_MODE_BIT_LOCK_ROTATION;
  mobyUpdateTransform(collider);

  for (i = 0; i < 3; ++i)
    vector_scale(&collider->M0_03[i * 4], &moby->M0_03[i * 4], halfSize[i] / maxHalfSize);

  collider->ModeBits |= MOBY_MODE_BIT_LOCK_ROTATION;
  collider->CollActive = 0;
}

//--------------------------------------------------------------------------
void dreadGateBroadcastNewState(Moby* moby, int state)
{
  struct DreadGateRuntime* runtime = dreadGateGetRuntime(moby);
  if (!runtime || !gameAmIHost() || !dreadGateValidState(state))
    return;

  // sync the start time and pose so clients can continue the same transition
  int time = gameGetTime();
  float progress = dreadGateGetProgress(runtime, time);
  GuberEvent* event = guberCreateEvent(moby, DREAD_GATE_EVENT_SET_STATE);
  if (event) {
    guberEventWrite(event, &state, 4);
    guberEventWrite(event, &time, 4);
    guberEventWrite(event, &progress, 4);
    runtime->Initialized = 1;
  }
}

//--------------------------------------------------------------------------
void dreadGateUpdate(Moby* moby)
{
  struct DreadGateRuntime* runtime = dreadGateGetRuntime(moby);
  if (!runtime)
    return;

  if (!runtime->Collider || mobyIsDestroyed(runtime->Collider)) {
    dreadGateUpdateSound(runtime, 0);
    return;
  }

  // retry until the model's joint cache is available
  if (runtime->ClosedSpan <= 0 && !dreadGateFitClosedPose(runtime)) {
    runtime->Collider->CollActive = -1;
    dreadGateUpdateSound(runtime, 0);
    return;
  }

  // sync the initial state
  if (!runtime->Initialized && gameAmIHost())
    dreadGateBroadcastNewState(moby, moby->State);

  // detect state changes made without a controller event
  if (moby->State != runtime->AppliedState && dreadGateValidState(moby->State)) {
    runtime->StartProgress = dreadGateGetProgress(runtime, gameGetTime());
    runtime->TimeChanged = gameGetTime();
    runtime->AppliedState = moby->State;
  }

  // hide disabled gates and retain their current pose
  runtime->Progress = dreadGateGetProgress(runtime, gameGetTime());
  if (moby->State == DREAD_GATE_DISABLED) {
    moby->ModeBits |= MOBY_MODE_BIT_HIDDEN;
    runtime->Collider->CollActive = -1;
    dreadGateUpdateSound(runtime, 0);
    return;
  }

  // apply the pose before updating collision
  moby->ModeBits &= ~MOBY_MODE_BIT_HIDDEN;
  if (dreadGateSetPose(moby, runtime->Progress))
    dreadGateUpdateCollision(runtime);
  else
    runtime->Collider->CollActive = -1;

  // play movement audio until the gate reaches its target
  int moving = moby->State == DREAD_GATE_OPEN ? runtime->Progress < 1
    : moby->State == DREAD_GATE_CLOSED && runtime->Progress > 0;
  dreadGateUpdateSound(runtime, moving && runtime->Collider->CollActive == 0);
}

//--------------------------------------------------------------------------
struct Guber* dreadGateGetGuber(Moby* moby)
{
  return moby && moby->OClass == DREAD_GATE_OCLASS && moby->PVar ? moby->Guber : NULL;
}

//--------------------------------------------------------------------------
int dreadGateHandleEvent(Moby* moby, GuberEvent* event)
{
  struct DreadGateRuntime* runtime = dreadGateGetRuntime(moby);
  if (!runtime || !event || event->NetEvent.EventID != DREAD_GATE_EVENT_SET_STATE)
    return 0;

  // read event
  int state, time;
  float progress;
  guberEventRead(event, &state, 4);
  guberEventRead(event, &time, 4);
  guberEventRead(event, &progress, 4);

  if (!dreadGateValidState(state))
    return 0;

  // continue from the host's start pose and time
  runtime->StartProgress = clamp(progress, 0, 1);
  runtime->TimeChanged = time;
  runtime->AppliedState = state;
  runtime->Initialized = 1;
  mobySetState(moby, state, -1);
  return 0;
}

//--------------------------------------------------------------------------
void dreadGateDestroy(Moby* moby)
{
  if (!moby || moby->OClass != DREAD_GATE_OCLASS || mobyIsDestroyed(moby))
    return;

  // remove collision and audio before the gate's pvars are released
  struct DreadGateRuntime* runtime = dreadGateGetRuntime(moby);
  if (runtime) {
    dreadGateUpdateSound(runtime, 0);
    if (runtime->Collider && !mobyIsDestroyed(runtime->Collider))
      mobyDestroy(runtime->Collider);

    runtime->Collider = NULL;
  }

  guberMobyDestroy(moby);
}

//--------------------------------------------------------------------------
void dreadGateInit(void)
{
  Moby* temp = mobySpawn(DREAD_GATE_OCLASS, 0);
  if (!temp)
    return;

  // set vtable callbacks
  MobyFunctions* functions = mobyGetFunctions(temp);
  if (functions)
    mapInstallMobyFunctions(functions);

  mobyDestroy(temp);

  // set update functions and create gubers
  Moby* moby = mobyListGetStart();
  while ((moby = mobyFindNextByOClass(moby, DREAD_GATE_OCLASS))) {
    if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct DreadGatePVar* pvars = moby->PVar;
      struct DreadGateRuntime* runtime = &pvars->Runtime;

      // reset state
      memset(runtime, 0, sizeof(*runtime));
      runtime->SoundHandle = -1;

      // create a collision-only moby for this gate
      Moby* collider = mobySpawn(DREAD_GATE_COLLIDER_OCLASS, 0);
      if (collider && collider->CollData) {
        runtime->Moby = moby;
        runtime->Collider = collider;
        runtime->AppliedState = dreadGateValidState(pvars->DefaultState)
          ? pvars->DefaultState : DREAD_GATE_CLOSED;
        runtime->Progress = runtime->StartProgress = runtime->AppliedState == DREAD_GATE_OPEN ? 1 : 0;
        runtime->TimeChanged = gameGetTime();

        // the gate updates collision directly without a collider update
        collider->PUpdate = NULL;
        collider->PParent = moby;
        collider->AnimSeqId = collider->LSeq = 0;
        vector_write(collider->LSphere, 0);
        collider->LSphere[3] = sqrtf(3) * 1024;
        collider->CollActive = -1;
        collider->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_UPDATE | MOBY_MODE_BIT_NO_POST_UPDATE;

        // update the visible gate even when offscreen
        moby->PUpdate = &dreadGateUpdate;
        moby->ModeBits &= ~(MOBY_MODE_BIT_NO_UPDATE | MOBY_MODE_BIT_NO_POST_UPDATE);
        moby->UpdateDist = 255;
        moby->AnimSpeed = 0;

        // create guber and apply the initial state
        guberGetOrCreateObjectByMoby(moby, -1, 1);
        mobySetState(moby, runtime->AppliedState, -1);
        dreadGateUpdate(moby);
      } else {
        if (collider)
          mobyDestroy(collider);

        DPRINTF("dread gate %d missing collision helper class\n", moby->UID);
      }
    }

    ++moby;
  }
}
