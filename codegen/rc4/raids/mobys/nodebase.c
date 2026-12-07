/***************************************************
 * FILENAME :    nodebase.c
 *
 * DESCRIPTION :
 *      Handles node base gears and bolt crank capture feedback.
 */

#include <tamtypes.h>

#include <libdl/color.h>
#include <libdl/math.h>
#include <libdl/moby.h>
#include <libdl/sound.h>
#include <libdl/string.h>
#include <libdl/utils.h>

#include "mobys/nodebase.h"

#define NODEBASE_COLOR_UNCAPTURED (0xff804020)
#define NODEBASE_COLOR_CAPTURED (0xff204080)
#define NODEBASE_GLOW_UNCAPTURED (0x4fff8040)
#define NODEBASE_GLOW_CAPTURED (0x4f102040)
#define NODEBASE_GLOW_STEP (0.10471976f)
#define NODEBASE_SOUND_CAPTURED (0)
#define NODEBASE_SOUND_INCOMPLETE (1)
#define NODEBASE_CRANK_STATE_FORWARD (3)
#define NODEBASE_CRANK_STATE_REVERSE (4)

//--------------------------------------------------------------------------
void nodebaseInitMoby(Moby* moby)
{
  if (moby->PUpdate == nodebaseUpdate) return;

  // initialize capture feedback and native joint manipulators
  struct NodeBasePVar* pvars = (struct NodeBasePVar*)moby->PVar;
  pvars->Crank = NULL;
  pvars->CaptureProgress = 0;
  pvars->GlowPhase = 0;
  pvars->Completed = 0;
  pvars->CaptureInitialized = 0;
  memset(pvars->Manipulators, 0, sizeof(pvars->Manipulators));

  int i;
  for (i = 0; i < NODEBASE_JOINT_COUNT; ++i)
    pvars->Manipulators[i].TargetScale = 1.0f;

  // joint manipulators need the engine's post-update to reach the model
  moby->PUpdate = &nodebaseUpdate;
  moby->ModeBits &= ~(MOBY_MODE_BIT_NO_UPDATE | MOBY_MODE_BIT_NO_POST_UPDATE);
}

//--------------------------------------------------------------------------
int nodebaseCrankIsValid(Moby* moby, Moby* crank)
{
  if (!crank || crank < mobyListGetStart() || crank >= mobyListGetEnd()) return 0;
  if (mobyIsDestroyed(crank) || crank->OClass != MOBY_ID_BOLT_CRANK_MP || !crank->PVar) return 0;

  // the forge reference stores the node base's placed uid
  return ((struct NodeBaseCrankPVar*)crank->PVar)->NodeUid == moby->UID;
}

//--------------------------------------------------------------------------
void nodebaseUpdateCapture(Moby* moby)
{
  struct NodeBasePVar* pvars = (struct NodeBasePVar*)moby->PVar;
  float progress = 0;
  int capturing = 0;

  // read progress and interaction state from the linked crank
  if (pvars->Crank) {
    struct NodeBaseCrankPVar* crank = (struct NodeBaseCrankPVar*)pvars->Crank->PVar;

    // neutral mp cranks capture at either end of their signed bias
    progress = crank->Bias < 0 ? -crank->Bias : crank->Bias;
    if (!(progress >= 0)) progress = 0;
    if (progress > 1) progress = 1;
    capturing = crank->PlayerIdx >= 0 &&
      (pvars->Crank->State == NODEBASE_CRANK_STATE_FORWARD ||
       pvars->Crank->State == NODEBASE_CRANK_STATE_REVERSE);
  }

  // expose capture state to controllers
  int completed = progress >= 1;
  pvars->CaptureProgress = progress;
  int state = completed ? NODEBASE_STATE_CAPTURED :
    (capturing ? NODEBASE_STATE_CAPTURING : NODEBASE_STATE_UNCAPTURED);
  if (moby->State != state) mobySetState(moby, state, -1);

  // blend the sp capture palette and pulse the glow
  u32 color = colorLerp(NODEBASE_COLOR_UNCAPTURED, NODEBASE_COLOR_CAPTURED, progress);
  u32 glow = colorLerp(NODEBASE_GLOW_UNCAPTURED, NODEBASE_GLOW_CAPTURED, progress);
  float pulse = sinf(pvars->GlowPhase) * 0.5f + 0.5f;
  pvars->GlowPhase = clampAngle(pvars->GlowPhase + NODEBASE_GLOW_STEP);
  moby->GlowRGBA = colorLerp(color, glow, pulse);
  moby->ModeBits |= MOBY_MODE_BIT_HAS_GLOW;

  // use the native per-moby sound lookup so interrupted loops can restart
  if (pvars->Crank && !completed) {
    if (!((int (*)(short, Moby*))0x0058f0c0)(NODEBASE_SOUND_INCOMPLETE, moby))
      mobyPlaySound(NODEBASE_SOUND_INCOMPLETE, 4, moby);
  } else {
    soundKillById(NODEBASE_SOUND_INCOMPLETE, moby);
  }

  // play completion once per capture and rearm when the crank resets
  if (completed && !pvars->Completed && pvars->CaptureInitialized)
    mobyPlaySound(NODEBASE_SOUND_CAPTURED, 0, moby);
  pvars->Completed = completed;
  pvars->CaptureInitialized = 1;
}

//--------------------------------------------------------------------------
void nodebaseUpdateGears(Moby* moby)
{
  struct NodeBasePVar* pvars = (struct NodeBasePVar*)moby->PVar;

  // rotate the center gear with the crank and the outer gears against it
  if (pvars->Crank) {
    float angle = pvars->Crank->Rotation[2];
    int i;
    pvars->Manipulators[0].TargetRotation[0] = angle;
    for (i = 1; i < NODEBASE_JOINT_COUNT; ++i)
      pvars->Manipulators[i].TargetRotation[0] = clampAngle(-angle);
  }

  // use the native joint updater without the conquest node lifecycle
  int i;
  for (i = 0; i < NODEBASE_JOINT_COUNT && i < moby->JointCnt; ++i) {
    ((void (*)(float, float, Moby*, struct NodeBaseManipulator*, int))0x0050b228)(
      1.0f, 1.0f, moby, &pvars->Manipulators[i], i);
  }
  moby->AnimFlags = (moby->AnimFlags & ~0x80) | 0x20;
}

//--------------------------------------------------------------------------
void nodebaseUpdate(Moby* moby)
{
  if (!moby || mobyIsDestroyed(moby) || !moby->PVar || !moby->PClass) return;
  nodebaseInitMoby(moby);

  // stop feedback while disabled
  if (moby->ModeBits & MOBY_MODE_BIT_DISABLED) {
    soundKillById(NODEBASE_SOUND_INCOMPLETE, moby);
    return;
  }

  // match native bolt-crank nodes so the base cannot obstruct cranking
  moby->CollActive = 1;
  
  // validate the cached crank without searching for unlinked nodes
  struct NodeBasePVar* pvars = (struct NodeBasePVar*)moby->PVar;
  if (pvars->Crank && !nodebaseCrankIsValid(moby, pvars->Crank))
    pvars->Crank = NULL;

  nodebaseUpdateCapture(moby);
  nodebaseUpdateGears(moby);
}

//--------------------------------------------------------------------------
void nodebaseLoad(void)
{
  // stop native guber creation and events from spawning conquest children
  POKE_U32(0x003cfc28, 0x03e00008);
  POKE_U32(0x003cfc2c, 0x0000102d);
  POKE_U32(0x003cfa38, 0x03e00008);
  POKE_U32(0x003cfa3c, 0x0000102d);

  // cover native updates before init and any node bases spawned later
  HOOK_J(0x003d13c0, &nodebaseUpdate);
  POKE_U32(0x003d13c4, 0);
}

//--------------------------------------------------------------------------
void nodebaseInit(void)
{
  // overlay hooks must be installed again after each map load
  nodebaseLoad();

  // find node base mobys
  Moby* moby = mobyListGetStart();
  while ((moby = mobyFindNextByOClass(moby, NODEBASE_OCLASS))) {
    if (!mobyIsDestroyed(moby) && moby->PVar && moby->PUpdate != nodebaseUpdate) {
      nodebaseInitMoby(moby);
    }
    ++moby;
  }

  // resolve each crank's configured node uid once after the map has loaded
  Moby* crank = mobyListGetStart();
  while ((crank = mobyFindNextByOClass(crank, MOBY_ID_BOLT_CRANK_MP))) {
    if (crank->PVar) {
      struct NodeBaseCrankPVar* crankPVars = crank->PVar;
      Moby* node = crankPVars->NodeUid >= 0 ? mobyFindByUID(crankPVars->NodeUid) : NULL;
      if (node && !mobyIsDestroyed(node) && node->OClass == NODEBASE_OCLASS && node->PVar) {
        struct NodeBasePVar* pvars = node->PVar;
        if (!pvars->Crank) pvars->Crank = crank;
      }
    }
    ++crank;
  }
}
