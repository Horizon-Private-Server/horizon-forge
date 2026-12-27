/***************************************************
 * FILENAME :		gate.c
 * 
 * DESCRIPTION :
 * 		Handles logic for the gates.
 * 		
 * AUTHOR :			Daniel "Dnawrkshp" Gerendasy
 */

#include <tamtypes.h>

#include <libdl/dl.h>
#include <libdl/player.h>
#include <libdl/pad.h>
#include <libdl/time.h>
#include <libdl/net.h>
#include <libdl/game.h>
#include <libdl/string.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/stdio.h>
#include <libdl/gamesettings.h>
#include <libdl/dialog.h>
#include <libdl/sound.h>
#include <libdl/patch.h>
#include <libdl/ui.h>
#include <libdl/graphics.h>
#include <libdl/color.h>
#include <libdl/utils.h>
#include <libdl/random.h>
#include "maputils.h"
#include "gate.h"

#if SHIELD
#include "shield.h"
#endif

#if SURVIVAL
#include "utils.h"
#endif

Moby* gateMobies[GATE_MAX_COUNT] = {};
void * gateCollisionData = NULL;
enum GateCollisionMode gateCollisionMode = GATE_COLLISION_PROJECTILES;
int gateHasProjectileBlockers = 0;
int gatePlayerCollisionDepth = 0;
enum GateCollisionMode gatePlayerPreviousCollisionMode;

void gateOnGuberCreated(Moby* moby);

//--------------------------------------------------------------------------
void gateUpdateCollision(Moby* moby)
{
  if (!moby || mobyIsDestroyed(moby) || moby->OClass != GATE_OCLASS || !moby->PVar) return;
  struct GatePVar* pvars = (struct GatePVar*)moby->PVar;
  if (pvars->BlockProjectiles) gateHasProjectileBlockers = 1;

  int enabled = gateCollisionMode == GATE_COLLISION_ENABLED
    || (gateCollisionMode == GATE_COLLISION_PROJECTILES && pvars->BlockProjectiles);
  moby->CollData = enabled ? gateCollisionData : NULL;
}

//--------------------------------------------------------------------------
int gateSetCollision(enum GateCollisionMode mode)
{
  enum GateCollisionMode previous = gateCollisionMode;
  gateCollisionMode = mode;
  if (previous == mode) return previous;

#if SHIELD
  shieldSetCollision(mode);
#endif

  // without blockers, projectile and mob queries share the same collision state
  if (!gateHasProjectileBlockers && previous != GATE_COLLISION_ENABLED && mode != GATE_COLLISION_ENABLED)
    return previous;

  int i;
  for (i = 0; i < GATE_MAX_COUNT; ++i) {
    gateUpdateCollision(gateMobies[i]);
  }
  return previous;
}

//--------------------------------------------------------------------------
void gateBeginPlayerCollision(void)
{
  if (gatePlayerCollisionDepth++ == 0)
    gatePlayerPreviousCollisionMode = gateSetCollision(GATE_COLLISION_ENABLED);
}

//--------------------------------------------------------------------------
void gateEndPlayerCollision(void)
{
  if (gatePlayerCollisionDepth > 0 && --gatePlayerCollisionDepth == 0)
    gateSetCollision(gatePlayerPreviousCollisionMode);
}

//--------------------------------------------------------------------------
void gatePlayerCollision(Player* player)
{
  gateBeginPlayerCollision();
  ((void (*)(Player*))0x005EC6F0)(player);
  gateEndPlayerCollision();
}

//--------------------------------------------------------------------------
void gateRegisterGateMoby(Moby* moby)
{
  int i;

  for (i = 0; i < GATE_MAX_COUNT; ++i) {
    if (!gateMobies[i] || mobyIsDestroyed(gateMobies[i]) || gateMobies[i]->OClass != GATE_OCLASS) {
      gateMobies[i] = moby;
      return;
    }
  }
}

//--------------------------------------------------------------------------
void gateDrawQuad(Moby* moby, float direction)
{
  if (!moby || !moby->PVar)
    return;

  struct GatePVar* pvars = (struct GatePVar*)moby->PVar;
  struct QuadDef quad;
	MATRIX m2;
	VECTOR pTL = {0,-0.5,0.5,1};
	VECTOR pTR = {0,0.5,0.5,1};
	VECTOR pBL = {0,-0.5,-0.5,1};
	VECTOR pBR = {0,0.5,-0.5,1};
	VECTOR scale = {1,pvars->Height,pvars->Height,0};

  float uScale = direction * 1.5;
  float vScale = direction * 1.0;
  float uOff = direction * (gameGetTime() / 4000.0);
  float vOff = 0;

	float u0 = fastmodf(uOff*uScale, 1);
	float u1 = uScale + u0;
	float v0 = vOff*vScale;
	float v1 = (1+vOff)*vScale;

  u32 color = colorLerp(0, moby->PrimaryColor, pvars->Opacity);

	// init
  gfxResetQuad(&quad);

	// color of each corner?
	vector_copy(quad.VertexPositions[0], pTL);
	vector_copy(quad.VertexPositions[1], pTR);
	vector_copy(quad.VertexPositions[2], pBL);
	vector_copy(quad.VertexPositions[3], pBR);
	quad.VertexColors[0] = quad.VertexColors[1] = quad.VertexColors[2] = quad.VertexColors[3] = color;
	quad.VertexUVs[0] = (struct UV){u0,v0};
	quad.VertexUVs[1] = (struct UV){u1,v0};
	quad.VertexUVs[2] = (struct UV){u0,v1};
	quad.VertexUVs[3] = (struct UV){u1,v1};
	quad.Clamp = 0;
	quad.Tex0 = gfxGetEffectTex(13, 1);
	quad.Tex1 = 0;
	quad.Alpha = 0x8000000058;

	// copy matrix from moby
  matrix_unit(m2);
  matrix_scale(m2, m2, scale);
  matrix_multiply(m2, m2, moby->M0_03);
	memcpy(&m2[12], moby->Position, sizeof(VECTOR));

	// draw
	gfxDrawQuad((void*)0x00222590, &quad, m2, 0);
}

//--------------------------------------------------------------------------
void gateDraw(Moby* moby)
{
  gateDrawQuad(moby, 1);
  gateDrawQuad(moby, -1);
}

//--------------------------------------------------------------------------
void gatePlayOpenSound(Moby* moby)
{
  mobyPlaySoundByClass(0, 0, moby, MOBY_ID_NODE_BASE);
}

//--------------------------------------------------------------------------
void gatePayToken(Moby* moby, int playerIdx)
{
	// create event
	GuberEvent * guberEvent = guberCreateEvent(moby, GATE_EVENT_PAY_TOKEN);
  if (guberEvent) {
    guberEventWrite(guberEvent, &playerIdx, 4);
  }
}

//--------------------------------------------------------------------------
void gateOnStateChanged(Moby* moby)
{
  if (moby->State == GATE_STATE_DEACTIVATED) {
    gatePlayOpenSound(moby);
  }
}

//--------------------------------------------------------------------------
void gateBroadcastNewState(Moby* moby, enum GateState state)
{
	// create event
	GuberEvent * guberEvent = guberCreateEvent(moby, GATE_EVENT_SET_STATE);
  if (guberEvent) {
    guberEventWrite(guberEvent, &state, 4);
  }
}

//--------------------------------------------------------------------------
int gateCanInteract(Moby* moby, VECTOR point)
{
  VECTOR delta, gateTangent, gateClosestToPoint;
  if (!moby || !moby->PVar)
    return 0;

  struct GatePVar* pvars = (struct GatePVar*)moby->PVar;

  // get delta from center of gate to point
  vector_subtract(delta, point, moby->Position);

  // outside vertical range
  if (fabsf(delta[2]) > ((pvars->Height/2) + 0.5))
    return 0;

  // get closest point on gate to point
  float gateLength = pvars->Length;
  vector_normalize(gateTangent, moby->M1_03);
  //vector_scale(gateTangent, gateTangent, 1 / gateLength);

  vector_subtract(delta, point, moby->Position);
  float dot = vector_innerproduct_unscaled(delta, gateTangent);
  if (dot < (-gateLength/2 - GATE_INTERACT_CAP_RADIUS))
    return 0;

  if (dot > (gateLength/2 + GATE_INTERACT_CAP_RADIUS))
    return 0;

  vector_scale(gateClosestToPoint, gateTangent, dot);
  vector_add(gateClosestToPoint, gateClosestToPoint, moby->Position);
  vector_subtract(delta, point, gateClosestToPoint);
  delta[2] = 0;
  return vector_sqrmag(delta) < (GATE_INTERACT_RADIUS*GATE_INTERACT_RADIUS);
}

//--------------------------------------------------------------------------
void gateHandleInteract(Moby* moby)
{
  struct GatePVar* pvars = (struct GatePVar*)moby->PVar;
  int i;
  
  // handle interact
  if (pvars->CurrentCost > 0 && moby->State == GATE_STATE_ACTIVATED) {
    for (i = 0; i < GAME_MAX_LOCALS; ++i) {
      Player* lp = playerGetFromSlot(i);
      if (!playerIsValid(lp)) continue;
      
      // draw help popup
      if (gateCanInteract(moby, lp->PlayerPosition)) {
#if SURVIVAL
        char buf[32];
        snprintf(buf, sizeof(buf), "\x11 %d Tokens to Open", pvars->CurrentCost);
        if (tryPlayerInteract(moby, lp, buf, NULL, 0, 1, 15, 10000, PAD_CIRCLE, 1)) {
          gatePayToken(moby, lp->PlayerId);
          break;
        }
#endif
      }
    }
  }
}

//--------------------------------------------------------------------------
void gateResetRandomGate(void)
{
  int i = 0;
  int r = 1 + rand(GATE_MAX_COUNT);
  int loops = 0;
  Moby* gateToReset = NULL;

  while (r > 0) {
    gateToReset = gateMobies[i];

    // skip mobies that are NULL, don't have pvars, or gates that aren't deactivated yet
    // we only want to reset an open gate
    if (!gateToReset || !gateToReset->PVar || gateToReset->State != GATE_STATE_DEACTIVATED) {
      i = (i+1) % GATE_MAX_COUNT;

      // we've looped through the entire list without finding
      // a gate that we can reset
      // so stop
      if (loops == 0 && i == 0) {
        return;
      }

      continue;
    }

    // increment gate index
    // and decrement random number
    i = (i+1) % GATE_MAX_COUNT;
    --r;

    ++loops;
  }
  
  // create event set cost event
  if (gateToReset) {
    struct GatePVar* pvars = (struct GatePVar*)gateToReset->PVar;
    GuberEvent * guberEvent = guberCreateEvent(gateToReset, GATE_EVENT_SET_COST);
    if (guberEvent) {
      guberEventWrite(guberEvent, &pvars->InitialCost, 4);
    }
  }
}

//--------------------------------------------------------------------------
void gateUpdate(Moby* moby)
{
  if (!moby || !moby->PVar)
    return;
    
  struct GatePVar* pvars = (struct GatePVar*)moby->PVar;

  // detect when state was changed
  if ((moby->Triggers & 1) == 0) {
    gateOnStateChanged(moby);
    moby->Triggers |= 1;
  }

	// draw gate
  if (pvars->Opacity > 0) {
    gfxRegisterDrawFunction((void**)0x0022251C, (gfxDrawFuncDef*)&gateDraw, moby);
  }

  // keep the one-second fade at any maximum opacity
  float fadeStep = pvars->MaxOpacity * MATH_DT;
  if (moby->State == GATE_STATE_ACTIVATED) {
    pvars->Opacity = clamp(pvars->Opacity + fadeStep, 0, pvars->MaxOpacity);
  } else if (moby->State == GATE_STATE_DEACTIVATED) {
    pvars->Opacity = clamp(pvars->Opacity - fadeStep, 0, pvars->MaxOpacity);
  }
  
  gateHandleInteract(moby);

  // closed gates block even when invisible, and keep blocking through fade-out
  if (moby->State == GATE_STATE_ACTIVATED || pvars->Opacity > 0)
    moby->CollActive = 0;
  else
    moby->CollActive = -1;

  // update moby rotation/scale
  moby->Scale = pvars->Height * 0.02083333395;

  // update bounds before the engine refreshes collision grid membership
  // local sphere radius is scaled by moby->Scale during post-update
  float radius = 0.5f * sqrtf(pvars->Length * pvars->Length + pvars->Height * pvars->Height) + 1;
  vector_write(moby->LSphere, 0);
  moby->LSphere[3] = 1024 * radius / moby->Scale;

  // moving gates need their collision mesh present to refresh grid membership
  moby->CollData = gateCollisionData;
  moby->ModeBits &= ~MOBY_MODE_BIT_LOCK_ROTATION;
  mobyUpdateTransform(moby);
  moby->ModeBits |= MOBY_MODE_BIT_LOCK_ROTATION;

  // scale length
  vector_scale(moby->M1_03, moby->M1_03, pvars->Length / pvars->Height);
  gateUpdateCollision(moby);
}

//--------------------------------------------------------------------------
int gateHandleEvent_Spawned(Moby* moby, GuberEvent* event)
{
  DPRINTF("gate spawned: %08X\n", (u32)moby);
  struct GatePVar* pvars = (struct GatePVar*)moby->PVar;
  if (!pvars)
    return 0;
  
	// read event
	guberEventRead(event, moby->Position, 12);
	guberEventRead(event, moby->Rotation, 12);
	guberEventRead(event, &pvars->Height, 4);
	guberEventRead(event, &pvars->Length, 4);
  pvars->MaxOpacity = 1;
  mobyUpdateTransform(moby);

  gateOnGuberCreated(moby);
  return 0;
}

//--------------------------------------------------------------------------
int gateHandleEvent_SetState(Moby* moby, GuberEvent* event)
{
  int state;
  if (!moby || !moby->PVar)
    return 0;

	// read event
	guberEventRead(event, &state, 4);
  mobySetState(moby, state, -1);
  
  // struct GatePVar* pvars = (struct GatePVar*)moby->PVar;
  return 0;
}

//--------------------------------------------------------------------------
int gateHandleEvent_PayToken(Moby* moby, GuberEvent* event)
{
  int pIdx;
  
  DPRINTF("gate token paid: %08X\n", (u32)moby);
  struct GatePVar* pvars = (struct GatePVar*)moby->PVar;
  if (!pvars)
    return 0;
  
  guberEventRead(event, &pIdx, 4);

  // increment stat
#if SURVIVAL
  if (pIdx >= 0 && MapConfig.State) {
    MapConfig.State->PlayerStates[pIdx].State.TokensUsedOnGates += 1;
  }
#endif
  
  // reduce cost by 1
  // open gate if cost reduced to 0
  if (pvars->CurrentCost > 0 && moby->State == GATE_STATE_ACTIVATED) {
    pvars->CurrentCost -= 1;
    if (pvars->CurrentCost == 0) {
      mobySetState(moby, GATE_STATE_DEACTIVATED, -1);
      gatePlayOpenSound(moby);
    }

    // charge player
#if SURVIVAL
    if (MapConfig.State) {
      MapConfig.State->PlayerStates[pIdx].State.CurrentTokens -= 1;
    }

    playPaidSound(playerGetFromIndex(pIdx));
#endif
  }

  return 0;
}

//--------------------------------------------------------------------------
int gateHandleEvent_SetCost(Moby* moby, GuberEvent* event)
{
  struct GatePVar* pvars = (struct GatePVar*)moby->PVar;
  if (!pvars)
    return 0;
  
  guberEventRead(event, &pvars->CurrentCost, 4);

  DPRINTF("gate cost set: %08X => %d\n", (u32)moby, pvars->CurrentCost);

  // reactivate
  if (moby->State != GATE_STATE_ACTIVATED) {
    mobySetState(moby, GATE_STATE_ACTIVATED, -1);
  }

  return 0;
}

//--------------------------------------------------------------------------
void gateOnGuberCreated(Moby* moby)
{
  struct GatePVar* pvars = (struct GatePVar*)moby->PVar;

	moby->PUpdate = &gateUpdate;
  moby->ModeBits = MOBY_MODE_BIT_LOCK_ROTATION | MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;
  pvars->MaxOpacity = clamp(pvars->MaxOpacity, 0, 1);
  pvars->Opacity = 0;
  pvars->CurrentCost = pvars->InitialCost;
  mobySetState(moby, pvars->DefaultState, -1);

  // update global collision data ptr
  if (!gateCollisionData)
    gateCollisionData = moby->CollData;

  // add to list
  gateRegisterGateMoby(moby);
  gateUpdateCollision(moby);
}

//--------------------------------------------------------------------------
struct Guber* gateGetGuber(Moby* moby)
{
	if (moby->OClass == GATE_OCLASS && moby->PVar)
		return (Guber*)moby->GuberMoby;
	
	return 0;
}

//--------------------------------------------------------------------------
int gateHandleEvent(Moby* moby, GuberEvent* event)
{
	if (!moby || !event)
		return 0;

	if (isInGame() && !mobyIsDestroyed(moby) && moby->OClass == GATE_OCLASS && moby->PVar) {
		u32 upgradeEvent = event->NetEvent.EventID;

		switch (upgradeEvent)
		{
			case GATE_EVENT_SPAWN: return gateHandleEvent_Spawned(moby, event);
      case GATE_EVENT_SET_STATE: return gateHandleEvent_SetState(moby, event);
			case GATE_EVENT_PAY_TOKEN: return gateHandleEvent_PayToken(moby, event);
			case GATE_EVENT_SET_COST: return gateHandleEvent_SetCost(moby, event);
			default:
			{
				DPRINTF("unhandle gate event %d\n", upgradeEvent);
				break;
			}
		}
	}

	return 0;
}

//--------------------------------------------------------------------------
int gateCreate(VECTOR position, VECTOR rotation, float length, float height)
{
	// create guber object
	GuberEvent * guberEvent = 0;
	guberMobyCreateSpawned(GATE_OCLASS, sizeof(struct GatePVar), &guberEvent, NULL);
	if (guberEvent)
	{
		guberEventWrite(guberEvent, position, 12);
		guberEventWrite(guberEvent, rotation, 12);
    guberEventWrite(guberEvent, &height, 4);
    guberEventWrite(guberEvent, &length, 4);
	}
	else
	{
		DPRINTF("failed to guberevent gate\n");
	}
  
  return guberEvent != NULL;
}

//--------------------------------------------------------------------------
void gateStart(void)
{
  
}

//--------------------------------------------------------------------------
void gateInit(void)
{
  // player movement and the separate wall checks live in the map overlay
  HOOK_JAL(0x005E4048, &gatePlayerCollision);
  HOOK_JAL(0x005D8810, &gateBeginPlayerCollision);
  HOOK_JAL(0x005D8AAC, &gateEndPlayerCollision);

#if GATE
  Moby* temp = mobySpawn(GATE_OCLASS, 0);
  if (!temp)
    return;

  // set vtable callbacks
  MobyFunctions* mobyFunctionsPtr = mobyGetFunctions(temp);
  if (mobyFunctionsPtr) {
    mapInstallMobyFunctions(mobyFunctionsPtr);
    DPRINTF("GATE oClass:%04X mClass:%02X func:%08X getGuber:%08X handleEvent:%08X\n", temp->OClass, temp->MClass, (u32)mobyFunctionsPtr, (u32)mobyFunctionsPtr->GetGuberObject, (u32)mobyFunctionsPtr->MobyEventHandler);
  }
  mobyDestroy(temp);

  // create gubers for gates
  Moby* moby = mobyListGetStart();
	while ((moby = mobyFindNextByOClass(moby, GATE_OCLASS)))
	{
		if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct Guber* guber = guberGetOrCreateObjectByMoby(moby, -1, 1);
      DPRINTF("found gate %08X %08X\n", (u32)moby, (u32)guber);
      if (guber) {
        gateOnGuberCreated(moby);
      }
    }

		++moby;
	}
#endif
}
