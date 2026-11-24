/***************************************************
 * FILENAME :    shield.c
 *
 * DESCRIPTION :
 *      Configurable spherical barriers using the native player shield effect.
 */

#include <tamtypes.h>

#include <libdl/color.h>
#include <libdl/game.h>
#include <libdl/graphics.h>
#include <libdl/math3d.h>
#include <libdl/string.h>
#include <libdl/stdio.h>
#include "gate.h"
#include "shield.h"

Moby* shieldMobies[SHIELD_MAX_COUNT] = {};
void* shieldCollisionData = NULL;
int shieldCollisionMode = GATE_COLLISION_PROJECTILES;

//--------------------------------------------------------------------------
void shieldUpdateCollision(Moby* moby)
{
  if (!moby || mobyIsDestroyed(moby) || moby->OClass != SHIELD_OCLASS || !moby->PVar)
    return;

  struct ShieldPVar* pvars = moby->PVar;
  int flag;

  // gates select the query type around player and mob collision checks
  switch (shieldCollisionMode) {
    case GATE_COLLISION_ENABLED: flag = SHIELD_BLOCK_PLAYERS; break;
    case GATE_COLLISION_DISABLED: flag = SHIELD_BLOCK_MOBS; break;
    default: flag = SHIELD_BLOCK_SHOTS; break;
  }

  // expose the baked collider only to the selected query type
  int enabled = moby->State == SHIELD_STATE_ON && moby->Scale > 0 &&
    !(moby->ModeBits & MOBY_MODE_BIT_DISABLED);
  moby->CollActive = enabled ? 0 : -1;
  moby->CollData = enabled && (pvars->BlockFlags & flag) ? shieldCollisionData : NULL;
}

//--------------------------------------------------------------------------
void shieldSetCollision(int mode)
{
  int i;

  shieldCollisionMode = mode;
  for (i = 0; i < SHIELD_MAX_COUNT; ++i)
    shieldUpdateCollision(shieldMobies[i]);
}

//--------------------------------------------------------------------------
void shieldDraw(Moby* moby)
{
  if (!moby || mobyIsDestroyed(moby) || !moby->PVar || moby->State != SHIELD_STATE_ON ||
      (moby->ModeBits & MOBY_MODE_BIT_DISABLED) || !(moby->Scale > 0))
    return;

  // scale the unit sphere to the moby's radius
  MATRIX world;
  matrix_unit(world);
  world[0] = world[5] = world[10] = moby->Scale;
  vector_copy(&world[12], moby->Position);
  world[15] = 1;

  // copy the player shield settings without changing its shared parameter block
  u32 settings[15];
  memcpy(settings, (void*)0x00397C40, sizeof(settings));

  // native texture modulation treats 0x80 as neutral, with brighter colors up to 0xff
  u32 color = colorScale(moby->PrimaryColor & 0x00FFFFFF, SHIELD_COLOR_BRIGHTNESS);

  // keep the tint visible across the surface with a stronger fresnel rim
  u32 opacity = SHIELD_OPACITY > 0x80 ? 0x80 : SHIELD_OPACITY;
  u32 centerOpacity = SHIELD_CENTER_OPACITY > 0x80 ? 0x80 : SHIELD_CENTER_OPACITY;
  settings[1] = settings[13] = color | (centerOpacity << 24);
  settings[2] = settings[14] = color | (opacity << 24);

  // a zero row limit draws the full sphere instead of the player's capped shield
  float time = (gameGetTime() % 30000) / 30000.0f;
  ((void (*)(void*, MATRIX, u32*, int, float))0x004CDB98)((void*)0x002225A8, world, settings, 0, time);
}

//--------------------------------------------------------------------------
void shieldUpdate(Moby* moby)
{
  // keep the collider present while refreshing transform and collision grid membership
  if (moby->Scale > 0) {
    moby->CollData = shieldCollisionData;
    moby->ModeBits &= ~MOBY_MODE_BIT_LOCK_ROTATION;
    mobyUpdateTransform(moby);
    moby->ModeBits |= MOBY_MODE_BIT_LOCK_ROTATION;
  }

  // restore collision for the current query type
  shieldUpdateCollision(moby);

  // draw shield
  if (moby->State == SHIELD_STATE_ON && !(moby->ModeBits & MOBY_MODE_BIT_DISABLED))
    gfxRegisterDrawFunction((void**)0x0022251C, (gfxDrawFuncDef*)&shieldDraw, moby);
}

//--------------------------------------------------------------------------
void shieldInitMoby(Moby* moby)
{
  struct ShieldPVar* pvars = moby->PVar;

  // update collision and register the native shield effect manually
  moby->PUpdate = &shieldUpdate;
  moby->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;

  // map loading replaces the authored tint with the local lighting color
  moby->PrimaryColor = pvars->Color;

  // keep the stationary sequence and bounds stable during custom updates
  moby->AnimSeqId = moby->LSeq = 0;
  moby->AnimFlags = 0;
  vector_write(moby->LSphere, 0);
  moby->LSphere[3] = 1024;

  // apply default state
  mobySetState(moby, pvars->DefaultState, -1);
  shieldUpdate(moby);
}

//--------------------------------------------------------------------------
void shieldInit(void)
{
  int count = 0;
  Moby* moby = mobyListGetStart();

  // register placed shields and install their update functions
  while ((moby = mobyFindNextByOClass(moby, SHIELD_OCLASS))) {
    if (!mobyIsDestroyed(moby) && moby->PVar) {
      // all instances use the same baked collision geometry
      if (!shieldCollisionData) shieldCollisionData = moby->CollData;

      if (count >= SHIELD_MAX_COUNT) {
        // disable collision on instances that cannot participate in query filtering
        moby->CollData = NULL;
        moby->CollActive = -1;
      } else {
        shieldMobies[count++] = moby;
        shieldInitMoby(moby);
      }
    }

    ++moby;
  }
}
