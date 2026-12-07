/***************************************************
 * FILENAME :    cameraoperator.c
 *
 * DESCRIPTION :
 *      Handles local camera floating, tracking, and destruction.
 */

#include <stddef.h>
#include <tamtypes.h>

#include <libdl/collision.h>
#include <libdl/gamesettings.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/moby.h>
#include <libdl/player.h>

#include "maputils.h"
#include "mobys/cameraoperator.h"

#define CAMERAOPERATOR_TRACK_RADIUS (40.0f)
#define CAMERAOPERATOR_BOB_HEIGHT (0.15f)
#define CAMERAOPERATOR_BOB_SPEED (1.5f)
#define CAMERAOPERATOR_TURN_SPEED (0.05f)
#define CAMERAOPERATOR_GRAVITY (15.0f)
#define CAMERAOPERATOR_FALL_TIMEOUT (10.0f)

//--------------------------------------------------------------------------
void cameraoperatorFall(Moby* moby)
{
  struct CameraOperatorPVar* pvars = (struct CameraOperatorPVar*)moby->PVar;

  // apply gravity
  pvars->FallTime += MATH_DT;
  pvars->FallSpeed -= CAMERAOPERATOR_GRAVITY * MATH_DT;

  // check for impact
  VECTOR next;
  vector_copy(next, moby->Position);
  next[2] += pvars->FallSpeed * MATH_DT;
  if (CollLine_Fix(moby->Position, next,
      COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS | COLLISION_FLAG_IGNORE_SURFACE_80, moby, NULL)) {

    // play crash sound and break camera
    vector_copy(moby->Position, CollLine_Fix_GetHitPosition());
    mobyPlaySoundByClass(1, 0, moby, moby->OClass);
    blowCorn(moby);
    mobyDestroy(moby);
    return;
  }

  // remove cameras that fall out of the map
  vector_copy(moby->Position, next);
  if (pvars->FallTime >= CAMERAOPERATOR_FALL_TIMEOUT)
    mobyDestroy(moby);
}

//--------------------------------------------------------------------------
void cameraoperatorUpdate(Moby* moby)
{
  if (mobyIsDestroyed(moby) || !moby->PVar) return;
  struct CameraOperatorPVar* pvars = (struct CameraOperatorPVar*)moby->PVar;

  // handle falling
  if (moby->State == CAMERAOPERATOR_STATE_FALLING) {
    cameraoperatorFall(moby);
    return;
  }

  // check damage
  MobyColDamage* damage = moby->CollDamage >= 0 ? mobyGetDamage(moby, 0x0FFFFFFF, 0) : NULL;
  moby->CollDamage = -1;
  if (damage && damage->DamageHp > 0) {

    // play hit sound and start falling
    mobyPlaySoundByClass(0, 0, moby, moby->OClass);
    mobySetState(moby, CAMERAOPERATOR_STATE_FALLING, -1);
    moby->ModeBits &= ~(MOBY_MODE_BIT_CAN_BE_DAMAGED | MOBY_MODE_BIT_CAN_BE_AUTO_TARGETED);
    pvars->FallTime = 0;
    pvars->FallSpeed = 0;
    return;
  }

  // bob around the stored height
  pvars->BobPhase = clampAngle(pvars->BobPhase + CAMERAOPERATOR_BOB_SPEED * MATH_DT);
  moby->Position[2] = pvars->BaseZ + CAMERAOPERATOR_BOB_HEIGHT * sinf(pvars->BobPhase);

  // find nearest living player
  Player** players = playerGetAll();
  Player* target = NULL;
  float nearest = CAMERAOPERATOR_TRACK_RADIUS * CAMERAOPERATOR_TRACK_RADIUS;
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = players[i];
    if (!playerIsValid(player) || playerIsDead(player) || mobyIsDestroyed(player->PlayerMoby)) continue;

    float distance = vector_sqrdistance(moby->Position, player->PlayerPosition);
    if (distance < nearest) {
      nearest = distance;
      target = player;
    }
  }
  if (!target) return;

  // aim at the player's center
  VECTOR delta;
  vector_subtract(delta, target->PlayerPosition, moby->Position);
  delta[2] += (target->Coll.top + target->Coll.bot) * 0.5f;
  float horizontal = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
  if (horizontal < 0.001f) return;

  // turn toward player
  // native cameras use a quarter-turn yaw offset and x-axis pitch
  float yaw = clampAngle(atan2f(delta[1], delta[0]) + MATH_PI * 0.5f);
  float pitch = -atan2f(delta[2], horizontal);
  moby->Rotation[2] = lerpfAngle(moby->Rotation[2], yaw, CAMERAOPERATOR_TURN_SPEED);
  moby->Rotation[0] = lerpfAngle(moby->Rotation[0], pitch, CAMERAOPERATOR_TURN_SPEED);
}

//--------------------------------------------------------------------------
void cameraoperatorInit(void)
{
  // find camera mobys
  Moby* start = mobyListGetStart();
  Moby* end = mobyListGetEnd();
  Moby* moby;
  for (moby = start; moby < end; ++moby) {
    if (mobyIsDestroyed(moby) || !moby->PVar
        || (moby->OClass != CAMERAOPERATOR_OCLASS && moby->OClass != CAMERAOPERATOR_ALT_OCLASS)) continue;

    // initialize local motion state
    struct CameraOperatorPVar* pvars = (struct CameraOperatorPVar*)moby->PVar;
    pvars->BobPhase = clampAngle(moby->UID * 0.7f);
    pvars->BaseZ = moby->Position[2] - CAMERAOPERATOR_BOB_HEIGHT * sinf(pvars->BobPhase);
    pvars->FallTime = 0;
    pvars->FallSpeed = 0;

    // set update and default state
    moby->PUpdate = &cameraoperatorUpdate;
    moby->UpdateDist = -1;
    moby->CollDamage = -1;
    mobySetState(moby, CAMERAOPERATOR_STATE_FLOATING, -1);
    moby->ModeBits |= MOBY_MODE_BIT_CAN_BE_DAMAGED;
    moby->ModeBits &= ~(MOBY_MODE_BIT_DISABLED | MOBY_MODE_BIT_NO_UPDATE
        | MOBY_MODE_BIT_NO_POST_UPDATE | MOBY_MODE_BIT_LOCK_ROTATION);
  }
}
