/***************************************************
 * FILENAME :		maputils.c
 * 
 * DESCRIPTION :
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
#include <libdl/hud.h>
#include <libdl/sound.h>
#include <libdl/patch.h>
#include <libdl/collision.h>
#include <libdl/ui.h>
#include <libdl/random.h>
#include <libdl/graphics.h>
#include <libdl/color.h>
#include <libdl/utils.h>
#include "maputils.h"
#include "common.h"

#if SURVIVAL
#include "utils.h"
#endif

#if RAIDS
#include "utils.h"
#include "ambience/announcers.h"
#endif

char LocalPlayerStrBuffer[2][64];

//--------------------------------------------------------------------------
Moby * spawnExplosion(VECTOR position, float size, u32 color)
{
	// SpawnMoby_5025
  Moby* moby = mobySpawnExplosion(
    vector_read(position), 0, 0, 0, 0, 16, 0, 16, 0, 1, 0, 0, 0, 0,
    0, 0, color, color, color, color, color, color, color, color,
    0, 0, 0, 0, 0, size / 2.5, 0, 0, 0
  );
  
  mobyPlaySoundByClass(0, 0, moby, MOBY_ID_ARBITER_ROCKET0);

	return moby;
}

//--------------------------------------------------------------------------
Moby * spawnExplosionDamage(VECTOR position, float size, u32 color, Moby* damager, float damage, u32 damageFlags)
{
	// SpawnMoby_5025
  Moby* moby = mobySpawnExplosion(
    vector_read(position), 0, 0, 0, 0, 16, 0, 16, 0, 1, 0, 0, 0, 0,
    damageFlags, 0, color, color, color, color, color, color, color, color,
    0, 0, damager, 0, 0, size / 2.5, 0, damage, size
  );
  
  mobyPlaySoundByClass(0, 0, moby, MOBY_ID_ARBITER_ROCKET0);

	return moby;
}

//--------------------------------------------------------------------------
void damageRadius(Moby* moby, VECTOR position, u32 damageFlags, float damage, float damageRadius)
{
	MobyColDamageIn in;

  vector_write(in.Momentum, 0);
  in.Damager = moby;
  in.DamageFlags = damageFlags;
  in.DamageClass = 0;
  in.DamageStrength = 1;
  in.DamageIndex = moby->OClass;
  in.Flags = 1;
  in.DamageHp = damage;

  CollMobysSphere_Fix(position, COLLISION_FLAG_IGNORE_NONDAMAGEABLE, moby, &in, damageRadius);
}

//--------------------------------------------------------------------------
GuberEvent* guberCreateEvent(Moby* moby, u32 eventType)
{
	GuberEvent * event = NULL;

	// create guber object
	Guber* guber = guberGetObjectByMoby(moby);
	if (guber)
		event = guberEventCreateEvent(guber, eventType, 0, 0);

	return event;
}

//--------------------------------------------------------------------------
struct PartInstance * spawnParticle(VECTOR position, u32 color, char opacity, int idx)
{
	u32 a3 = *(u32*)0x002218E8;
	u32 t0 = *(u32*)0x002218E4;
	float f12 = *(float*)0x002218DC;
	float f1 = *(float*)0x002218E0;

	return ((struct PartInstance* (*)(VECTOR, u32, char, u32, u32, int, int, int, float))0x00533308)(position, color, opacity, a3, t0, -1, 0, 0, f12 + (f1 * idx));
}

//--------------------------------------------------------------------------
void destroyParticle(struct PartInstance* particle)
{
	((void (*)(struct PartInstance*))0x005284d8)(particle);
}

//--------------------------------------------------------------------------
float getSignedRelativeSlope(VECTOR forward, VECTOR normal)
{
  VECTOR up = {0,0,1,0}, right;
  VECTOR projectedNormal;

  vector_outerproduct(right, forward, up);
  vector_projectonplane(projectedNormal, normal, right);
  vector_outerproduct(up, forward, projectedNormal);
  return atan2f(vector_length(up), vector_innerproduct(forward, projectedNormal)) - MATH_PI/2;
}

//--------------------------------------------------------------------------
float getSignedSlope(VECTOR forward, VECTOR normal)
{
  VECTOR up, hForward;

  vector_projectonhorizontal(hForward, forward);
  vector_normalize(hForward, hForward);
  vector_outerproduct(up, hForward, normal);
  return atan2f(vector_length(up), vector_innerproduct(hForward, normal)) - MATH_PI/2;
}

//--------------------------------------------------------------------------
u8 decTimerU8(u8* timeValue)
{
	int value = *timeValue;
	if (value == 0)
		return 0;

	*timeValue = --value;
	return value;
}

//--------------------------------------------------------------------------
u16 decTimerU16(u16* timeValue)
{
	int value = *timeValue;
	if (value == 0)
		return 0;

	*timeValue = --value;
	return value;
}

//--------------------------------------------------------------------------
u32 decTimerU32(u32* timeValue)
{
	long value = *timeValue;
	if (value == 0)
		return 0;

	*timeValue = --value;
	return value;
}

//--------------------------------------------------------------------------
void pushSnack(int localPlayerIdx, char* string, int ticksAlive)
{
#if SURVIVAL
  if (MapConfig.Functions.ModePushSnackFunc)
    MapConfig.Functions.ModePushSnackFunc(string, ticksAlive, localPlayerIdx);
  else
    uiShowPopup(localPlayerIdx, string);
#elif RAIDS
  if (MapConfig.Functions.ModePushSnackFunc)
    MapConfig.Functions.ModePushSnackFunc(string, ticksAlive, localPlayerIdx);
  else
    uiShowPopup(localPlayerIdx, string);
#else
  uiShowPopup(localPlayerIdx, string);
#endif
}

//--------------------------------------------------------------------------
int isInDrawDist(Moby* moby)
{
  int i;
  VECTOR delta;
  if (!moby)
    return 0;

  int drawDistSqr = moby->DrawDist*moby->DrawDist;

  for (i = 0; i < 2; ++i) {
    GameCamera* camera = cameraGetGameCamera(i);
    if (!camera)
      continue;
    
    // check if in range of camera
    vector_subtract(delta, camera->pos, moby->Position);
    if (vector_sqrmag(delta) < drawDistSqr)
      return 1;
  }

  return 0;
}

//--------------------------------------------------------------------------
Moby* mobyGetFromIdxOrNull(int mobyIdx)
{
  if (mobyIdx < 0) return NULL;

  Moby* moby = mobyListGetStart() + mobyIdx;
  if (mobyIsDestroyed(moby)) return NULL;

  return moby;
}

//--------------------------------------------------------------------------
Player* mobyGetPlayer(Moby* moby)
{
  if (!moby) return 0;
  
  int i;

  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!player) continue;

    if (player->PlayerMoby == moby) return player;
    if (player->SkinMoby == moby) return player;
  }

  return NULL;
}

//--------------------------------------------------------------------------
Moby* playerGetTargetMoby(Player* player)
{
  if (!player) return NULL;
  if (player->InVehicle && player->Vehicle && player->Vehicle->pMoby)
    return player->Vehicle->pMoby;

  return player->SkinMoby;
}

//--------------------------------------------------------------------------
void draw3DMarker(VECTOR position, float scale, u32 color, char* str)
{
  int x,y;
  if (gfxWorldSpaceToScreenSpace(position, &x, &y)) {
    gfxScreenSpaceText(x, y, scale, scale, color, str, -1, 4);
  }
}

//--------------------------------------------------------------------------
int dialogGetPlaybackHandle(void)
{
  return *(int*)0x002226a8;
}

//--------------------------------------------------------------------------
int dialogIsPlaying(int handle)
{
  if (handle == -1) return 0;

  // stream handles stay valid while queued, playing, or paused
  return ((int (*)(void*, int, int*))0x00520b90)((void*)0x00222878, handle, NULL);
}

//--------------------------------------------------------------------------
int dialogIsBusy(void)
{
  // help speech has its own queue and stream alongside menu speech
  return *(s16*)0x00245aec > 0 || dialogIsPlaying(*(int*)0x00245adc)
    || dialogIsPlaying(dialogGetPlaybackHandle());
}

//--------------------------------------------------------------------------
int dialogStop(int handle, float fade)
{
  if (handle == -1) return 0;

  // stop only this stream
  return ((int (*)(void*, int, float))0x00520c58)((void*)0x00222878, handle, fade);
}

//--------------------------------------------------------------------------
int playDialog(short dialogId, int force)
{
#if RAIDS
  announcersBeforeDialog();
#endif

  const int flag = 1;
  u32 lastPlayedFrame = *(u32*)0x002226a0;

  // reset play count and bypass the 61-frame cooldown for this call
  if (force) {
    POKE_U16(0x001f1400 + (flag * 12), 0);
    POKE_U32(0x002226a0, *(u32*)0x002228f4 - 61);
  }

  int played = ((int (*)(short, short))0x004e3da8)(dialogId, flag);
  
  // successful playback sets the timestamp; leave it unchanged on failure
  if (force && !played) POKE_U32(0x002226a0, lastPlayedFrame);
  return played;
}

//--------------------------------------------------------------------------
void transformToSplitscreenPixelCoordinates(int localPlayerIndex, float *x, float *y)
{
  int localCount = playerGetNumLocals();

  //
  switch (localCount)
  {
    case 0: // 1 player
    case 1: return;
    case 2: // 2 players
    {
      // vertical split
      *y *= 0.5;
      if (localPlayerIndex == 1)
        *y += 0.5 * SCREEN_HEIGHT;

      break;
    }
    case 3: // 3 players
    {
      // player 1 on top
      // player 2/3 horizontal split on bottom
      *y *= 0.5;
      if (localPlayerIndex > 0) {
        *x *= 0.5;
        *y += 0.5 * SCREEN_HEIGHT;
        if (localPlayerIndex == 2)
          *x += 0.5 * SCREEN_WIDTH;
      }
      break;
    }
    case 4: // 4 players
    {
      // player 1/2 horizontal split on top
      // player 2/3 horizontal split on bottom
      *x *= 0.5;
      *y *= 0.5;
      if ((localPlayerIndex % 2) == 1)
        *x += 0.5 * SCREEN_WIDTH;
      if ((localPlayerIndex / 2) == 1)
        *y += 0.5 * SCREEN_HEIGHT;

      break;
    }
  }
}

//--------------------------------------------------------------------------
int selectRandomIndex(int count, void* userdata, CanSelectIndex_func canSelectIndexFunc)
{
  if (!canSelectIndexFunc) return -1;

  int idx = -1;
  int ticker = rand(count) + 1;
  int iterations = 0, hasAny = 0;
  while (ticker > 0) {
    
    // looped all spawn cuboids and none exist
    if (iterations > count && !hasAny) return -1;
    
    idx = iterations++ % count;
    if (canSelectIndexFunc(userdata, idx)) {
      hasAny = 1;
      --ticker;
    }
  }

  return idx;
}

//--------------------------------------------------------------------------
void replenishAmmo(Player* player)
{
  // if any weapon ran out of ammo, return back to max
  if (!player || !player->GadgetBox) return;

  int j;
  for (j = WEAPON_SLOT_VIPERS; j < WEAPON_SLOT_COUNT; ++j) {
    int gadgetId = weaponSlotToId(j);
    int maxAmmo = playerGetWeaponMaxAmmo(player->GadgetBox, gadgetId);
    if (player->GadgetBox->Gadgets[gadgetId].Level >= 0 && player->GadgetBox->Gadgets[gadgetId].Ammo < maxAmmo) {
      player->GadgetBox->Gadgets[gadgetId].Ammo = maxAmmo;
    }
  }
}

//--------------------------------------------------------------------------
void respawnAllPlayers(void)
{
  // respawn all players
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!playerIsValid(player)) continue;
    
    // respawn player
    // reuse hooked respawn method
    u32 addr = (*(u32*)0x00610724 & 0x03ffffff) << 2;
    VECTOR p,r;
    ((void (*)(Player*, VECTOR, VECTOR, int))addr)(player, p, r, 1);
    //playerGetSpawnpoint(player, player->PlayerPosition, player->PlayerRotation, 1);
    playerSetPosRot(player, p, r);

    if (!player->IsLocal) {
      memset((void*)((u32)player->pNetPlayer + 0x38), 0, 0xAD0 - 0x38);
      player->pNetPlayer->lastActiveSeqNum = -1;
    }
  }
}

//--------------------------------------------------------------------------
void * mobyGetClassPtr(int oClass)
{
  int mClass = *(u8*)(0x0024a110 + oClass);
  return (void*)*(u32*)(0x002495c0 + mClass*4);
}

//--------------------------------------------------------------------------
void blowCorn(Moby* moby)
{
  if (!moby || !moby->PClass) return;

  int cornCob = *(short*)(moby->PClass + 0x2e);
  if (!cornCob) return;

  mobyBlowCorn(
    moby
  , cornCob
  , 0
  , 3.0
  , 6.0
  , 3.0
  , 6.0
  , -1
  , -1.0
  , -1.0
  , 255
  , 1
  , 0
  , 1
  , 1.0
  , 0x23
  , 3
  , 1.0
  , NULL
  , 0
  );
}

//--------------------------------------------------------------------------
int countBits(u32 value)
{
  int bits = 0;
  while (value) {
    if (value&1) ++bits;
    value >>= 1;
  }
  return bits;
}

//--------------------------------------------------------------------------
int allClientsReady(void)
{
  if (PATCH_INTEROP && PATCH_INTEROP->PatchStateContainer)
    return PATCH_INTEROP->PatchStateContainer->AllClientsReady;

  return 1;
}

//--------------------------------------------------------------------------
void mobyApplyTransformationToAttachedPlayers(Moby* moby, MATRIX mWorldBeforeTransformation)
{
  // carry players standing on this moby
  // multiplayer doesn't track moving ground mobys
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* p = playerGetFromIndex(i);
    if (!p || !p->SkinMoby || !p->PlayerMoby || p->Ground.pMoby != moby) continue;
    if (!p->Ground.onGood) continue;

    // transform the player into moby local space
    MATRIX w2l, l2w;
    VECTOR pos, dt;
    matrix_unit(w2l);
    memcpy(w2l, mWorldBeforeTransformation, 3 * sizeof(VECTOR));
    matrix_transpose(w2l, w2l);
    vector_subtract(pos, p->PlayerPosition, &mWorldBeforeTransformation[12]);
    vector_apply(pos, pos, w2l);

    // transform back using the new moby pose
    matrix_unit(l2w);
    matrix_rotate_x(l2w, l2w, moby->Rotation[0]);
    matrix_rotate_y(l2w, l2w, moby->Rotation[1]);
    matrix_rotate_z(l2w, l2w, moby->Rotation[2]);
    vector_apply(pos, pos, l2w);
    vector_add(pos, pos, moby->Position);

    int j;
    vector_subtract(dt, pos, p->PlayerPosition);
    for (j = 0; j < 6; ++j) {
      if (p->Gadgets[j].pMoby) {
        vector_add(p->Gadgets[j].pMoby->Position, p->Gadgets[j].pMoby->Position, dt);
      }
      if (p->Gadgets[j].pMoby2) {
        vector_add(p->Gadgets[j].pMoby2->Position, p->Gadgets[j].pMoby2->Position, dt);
      }
    }

    vector_copy(p->PlayerPosition, pos);
    vector_copy(p->PlayerMoby->Position, pos);
    vector_copy(p->Ground.point, pos);

    p->Ground.stickLanding = 5;
  }
}
