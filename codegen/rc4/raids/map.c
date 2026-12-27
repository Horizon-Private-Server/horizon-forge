/***************************************************
 * FILENAME :		map.c
 * 
 * DESCRIPTION :
 * 		
 * AUTHOR :			Daniel "Dnawrkshp" Gerendasy
 */

#include <libdl/moby.h>
#include <libdl/guber.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/game.h>
#include <libdl/collision.h>
#include <libdl/ui.h>
#include <libdl/hud.h>
#include <libdl/utils.h>
#include <libdl/spawnpoint.h>
#include <libdl/graphics.h>
#include <libdl/time.h>
#include <libdl/math.h>
#include <libdl/player.h>
#include "mover.h"
#include "gate.h"
#include "dummy.h"
#include "pathfind.h"
#include "controller.h"
#include "hackerorb.h"
#include "checkpoint.h"
#include "mobs/mob.h"
#include "game.h"
#include "shared.h"
#include "utils.h"
#include "menus/menu.h"

extern struct RaidsMapConfig MapConfig;

typedef struct HudBoss_CommonData
{ // 0x38
	/* 0x00 */ int iShown;
	/* 0x04 */ int iState;
	/* 0x08 */ float fHP;
	/* 0x0c */ float fDisplayHP;
	/* 0x10 */ unsigned int iColor;
	/* 0x14 */ unsigned int iColor2;
	/* 0x18 */ int iIcon;
	/* 0x1c */ float fHideX;
	/* 0x20 */ float fShown;
	/* 0x24 */ char bShown;
	/* 0x25 */ char bFancy;
	/* 0x28 */ int iDelay;
	/* 0x2c */ char bUpdate;
	/* 0x30 */ float fPulse;
	/* 0x34 */ int iFillMode;
} HudBoss_CommonData_t;

Moby* mapBossMoby = NULL;
float mapBossLastHealth = -1;
int mapCurrentZoneIdx = -1;
int mapZoneOverlayEndTime = 0;

u8 mobPlaySoundCooldownTicks[MAX_MOB_SPAWN_PARAMS][MOBS_PLAY_SOUND_COOLDOWN_MAX_SOUNDIDS] = {};

//--------------------------------------------------------------------------
int mapPathCanBeSkippedForTarget(struct PathGraph* path, Moby* moby)
{
  return 1;
}

//--------------------------------------------------------------------------
int mapWhoKilledMeHook(Player* player, Moby* moby, int b)
{
  if (!moby)
    return 0;

  // only allow mobs or special mobys
  if (mobyIsMob(moby) || moby->Bolts == -1) {
    return ((int (*)(Player*, Moby*, int))0x005dff08)(player, moby, b);
  }

	return 0;
}

//--------------------------------------------------------------------------
void mapPlayerOnPushedIntoWall(Player* player)
{
  if (!player || !player->SkinMoby || !player->PlayerMoby) return;
  
  // push mobs away
  //mobReactToExplosionAt(player->PlayerId, player->PlayerPosition, 1, 8);

  // move player out of clipped wall
  // using lastGoodPos doesn't always return us to before the clip
  if (player->IsLocal) {
    playerSetPosRot(player, player->Ground.lastGoodPos, player->PlayerRotation);
  }
}

//--------------------------------------------------------------------------
// TODO: Move this into the code segment, overwriting GuiMain_GetGadgetVersionName at (0x00541850)
char * mapCustomGetGadgetVersionName(int localPlayerIndex, int weaponId, int showWeaponLevel, int capitalize, int minLevel)
{
	Player* p = playerGetFromSlot(localPlayerIndex);
	char* buf = (char*)(0x2F9D78 + localPlayerIndex*0x40);
  struct GadgetDef* gadgetDef = weaponGetDef(weaponId, 0);
	int level = 0;
  int msgId = capitalize ? gadgetDef->uppercaseTag : gadgetDef->quickSelectTag;
	if (p && p->GadgetBox) {
		level = p->GadgetBox->Gadgets[weaponId].Level;
	}

	if (level >= 9)
    msgId = capitalize ? gadgetDef->upgUCTag : gadgetDef->upgQSTag;

  RaidsInventoryItem_t* item = bankGetLocalEquippedWeapon(weaponId);
  if (!item) {
    return uiMsgString(msgId);
  }

	char* str = uiMsgString(msgId);
  snprintf(buf, 0x40, "%s V%d", str, item->WeaponData.Proficiency+1);
  return buf;
}

//--------------------------------------------------------------------------
void mapCustomMineMobyUpdate(Moby* moby)
{
	// handle auto destructing v10 child mines after N seconds
	// and auto destroy v10 child mines if they came from a remote client
	u32 pvar = (u32)moby->PVar;
	if (pvar) {
		int mLayer = *(int*)(pvar + 0x200);
		Player * p = playerGetAll()[*(short*)(pvar + 0xC0)];
		int createdLocally = p && p->IsLocal;
		int gameTime = gameGetTime();
		int timeCreated = *(int*)(&moby->Rotation[3]);

		// set initial time created
		if (timeCreated == 0) {
			timeCreated = gameTime;
			*(int*)(&moby->Rotation[3]) = timeCreated;
		}

		// don't spawn child mines if mine was created by remote client
		if (!createdLocally) {
			*(int*)(pvar + 0x200) = 2;
		} else if (p && mLayer > 0 && (gameTime - timeCreated) > (5 * TIME_SECOND)) {
			*(int*)(&moby->Rotation[3]) = gameTime;
			((void (*)(Moby*, Player*, int))0x003C90C0)(moby, p, 0);
			return;
		}
	}
	
	// call base
	((void (*)(Moby*))0x003C6C28)(moby);
}

//--------------------------------------------------------------------------
int mapPlayerOnSpawnHoloshield(int playerId)
{
  // Each player has four holoshields, ordered from oldest to newest.
  Moby** cacheList = (Moby**)0x003360e0 + (playerId * 4);
  int i;
  int count = 0;
  for (i = 0; i < 4; ++i) {
    if (cacheList[i] && !mobyIsDestroyed(cacheList[i]))
      cacheList[count++] = cacheList[i];
  }
  for (i = count; i < 4; ++i) cacheList[i] = NULL;

  // Make room for the new shield by destroying the oldest one.
  if (count == 4) {
    guberMobyDestroy(cacheList[0]);
    memmove(&cacheList[0], &cacheList[1], 3 * sizeof(Moby*));
    cacheList[3] = NULL;
  }

  return 0;
}

//--------------------------------------------------------------------------
void mapOnV10MagDamageMoby(Moby* target, MobyColDamageIn* in)
{
  if (in->Damager) {
    VECTOR dt;
    vector_subtract(dt, target->Position, in->Damager->Position);
    float dist = vector_length(dt);
    float min = 0.2;
    Player* damager = guberMobyGetPlayerDamager(in->Damager);
    if (damager) min += 0.05 * playerGetWeaponAlphaModCount(damager->GadgetBox, WEAPON_ID_MAGMA_CANNON, ALPHA_MOD_AREA);

    float falloff = minf(1, maxf(min, minf(1, 1 - (dist / 32))));
    in->DamageHp *= falloff;
  }

  mobyCollDamageDirect(target, in);
}

//--------------------------------------------------------------------------
void mapOnV10VipersHitSurface(Moby* moby)
{
  ((void (*)(Moby*))0x003C05D8)(moby);

  Player* player = guberMobyGetPlayerDamager(moby);
  if (player && player->GadgetBox) {
    RaidsInventoryItem_t* item = bankGetLocalEquippedWeapon(WEAPON_ID_VIPERS);
    if (item && bankGetRarityFromQuality(item->Quality) == RAIDS_ITEM_RARITY_MYTHIC) {
      ((void (*)(float radius, float damage, VECTOR p, u32 damageFlags, Moby* moby, Moby* hitMoby))0x003c3a48)(item->WeaponData.AlphaModCounts[ALPHA_MOD_AREA-1] * 0.5, bankGetWeaponDamage(item) * 0.25, moby->Position, 0x801, moby, NULL);
    }
  }
}

//--------------------------------------------------------------------------
int mapOnMobyPlayDesiredSound(int sound, int a1, Moby* moby)
{
  // catch mobs
  if (mobyIsMob(moby) && moby->PVar) {
    struct MobVars* vars = &((struct MobPVar*)moby->PVar)->MobVars;
    // don't replay the hit layer from the flinch animation
    if (vars->HitSoundCooldownTicks && sound >= 0
        && (sound == vars->HitSoundId || sound == vars->HitSoundId2))
      return -1;

    // cooldown per sound id per mob
    // disabled because we want to hear mob sounds
    // int midx = vars->SpawnParamsIdx;
    // if (midx >= 0) {
    //   int sidx = sound % MOBS_PLAY_SOUND_COOLDOWN_MAX_SOUNDIDS;
    //   if (mobPlaySoundCooldownTicks[midx][sidx]) return -1;
    //   mobPlaySoundCooldownTicks[midx][sidx] = MOBS_PLAY_SOUND_COOLDOWN;
    // }
  }

  // pass to mobyPlaySound
  return mobyPlaySound(sound, a1, moby);
}

//--------------------------------------------------------------------------
void mapGetResurrectPoint(Player* player, VECTOR outPos, VECTOR outRot, int firstRes)
{
  // pass to base if we don't have a player start
  playerGetSpawnpoint(player, outPos, outRot, firstRes);

  playerSetHealth(player, player->MaxHealth);
}

//--------------------------------------------------------------------------
Moby* mapOnSetPlayerTargetMoby(void)
{
  Moby* targetMoby = CollLine_Fix_GetHitMoby();
  if (!targetMoby) return NULL; // this should never happen

  // intercept moby target
  // grab guber moby instead
  // most cases this will return the same moby
  // special cases (like 2 moby mobs) will return parent moby
  Guber* guber = guberGetObjectByMoby(targetMoby);
  if (guber) {
    Moby* guberMoby = guber->VTable->GetMoby(guber);
    if (guberMoby)
      return guberMoby;
  }

  return targetMoby;
}

//--------------------------------------------------------------------------
Moby* mapOnGuberEventCreateMoby(int oclass, int pvarSize)
{
  if (mobyGetNumSpawnableMobys() < 50) {
    Moby* m = mobyFindNextByOClass(mobyListGetStart(), 0x13A1);
    if (!m) return NULL;
    if (m) {
      mobyDestroy(m);
      m->CollCnt = 0; // lets the moby be reused instantly
    }
  }

  return mobySpawn(oclass, pvarSize);
}

//--------------------------------------------------------------------------
void mapApplyFixes(void)
{
  HOOK_JAL(0x0061c3ec, &mapOnGuberEventCreateMoby);
}

//--------------------------------------------------------------------------
void mapApplyZoning(void)
{
  Player* player = playerGetFromSlot(0);
  if (!player || !MapConfig.State) {
    mapCurrentZoneIdx = -1;
    mapZoneOverlayEndTime = 0;
    return;
  }

  int zoneIdx = -1;
  int i;
  for (i = 0; i < mapDifficultyZonesCount; ++i) {
    int cuboidIdx = mapDifficultyZones[i].CuboidIdx;
    if (cuboidIdx < 0) continue;

    SpawnPoint* cuboid = spawnPointGet(cuboidIdx);
    if (!cuboid) continue;

    if (spawnPointIsPointInside(cuboid, player->PlayerPosition, NULL)) {
      zoneIdx = i;
      break;
    }
  }
  
  // entry notifications belong to the local player, independent of difficulty changes
  if (zoneIdx != mapCurrentZoneIdx) {
    mapCurrentZoneIdx = zoneIdx;
    mapZoneOverlayEndTime = zoneIdx >= 0 && mapDifficultyZones[zoneIdx].ShowEntryOverlay
      ? gameGetTime() + 3 * TIME_SECOND : 0;
  }

  if (missionIsOpenWorld()) {
    if (zoneIdx >= 0) MapConfig.State->DifficultyStars = mapDifficultyZones[zoneIdx].Difficulty;
    MapConfig.State->LivesLeft = 2;
  }
}

//--------------------------------------------------------------------------
void mapDrawZoneOverlay(void)
{
  if (!MapConfig.State || shouldCloseMenu() || MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE) return;
  if (mapCurrentZoneIdx < 0 || mapCurrentZoneIdx >= mapDifficultyZonesCount) return;
  if (gameGetTime() >= mapZoneOverlayEndTime) return;

  struct RaidsDifficultyZone* zone = &mapDifficultyZones[mapCurrentZoneIdx];
  Window_t window;
  windowCreate(&window, SCREEN_WIDTH * 0.5, SCREEN_HEIGHT * 0.2, 0, 0, 280, 52, TEXT_ALIGN_TOPCENTER);
  menuDrawFittedText(&window, window.Width * 0.5, 10, window.Width, 0.9, RAIDS_MENU_TEXT_COLOR, zone->Name, TEXT_ALIGN_MIDDLECENTER);
  windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, (window.Width - 180) * 0.5, 24, 180, 1, RAIDS_MENU_SECONDARY_COLOR, TEXT_ALIGN_TOPLEFT);

  int stars = clamp(zone->Difficulty + 1, 1, RAIDS_DIFFICULTY_COUNT);
  int i;
  gfxSetupGifPaging(0);
  for (i = 0; i < stars; ++i) {
    windowDrawSprite(&window, TEXT_ALIGN_TOPLEFT, window.Width * 0.5 + (i - (stars - 1) * 0.5) * 20, 38, 16, 16, 88, 0x80008080, TEXT_ALIGN_MIDDLECENTER);
  }
  gfxDoGifPaging();
}

//--------------------------------------------------------------------------
void mapStart(void)
{
  // tick down mob sound cooldown
  int i,j;
  for (i = 0; i < MAX_MOB_SPAWN_PARAMS; ++i) {
    for (j = 0; j < MOBS_PLAY_SOUND_COOLDOWN_MAX_SOUNDIDS; ++j) {
      if (mobPlaySoundCooldownTicks[i][j] > 0) {
        --mobPlaySoundCooldownTicks[i][j];
      }
    }
  }
}

//--------------------------------------------------------------------------
void mapUpdateBossMeter(void)
{
  int i;
  HudBoss_CommonData_t* hudBossData = (HudBoss_CommonData_t*)0x00310400;

  // Keep the current boss until it dies, then select the next boss in mob order.
  if (!mapBossMoby) {
    Moby* moby = mobyListGetStart();
    Moby* end = mobyListGetEnd();
    int order = 0xFF;
    for (; moby < end; ++moby) {
      if (mobyIsDestroyed(moby) || !mobyIsMob(moby) || mobyIsNpc(moby)) continue;
      struct MobPVar* pvars = (struct MobPVar*)moby->PVar;
      if (!mobIsBoss(moby) || pvars->MobVars.Health <= 0 || pvars->MobVars.Destroy || pvars->MobVars.Respawn) continue;
      if ((u8)pvars->MobVars.Order <= order) {
        mapBossMoby = moby;
        order = (u8)pvars->MobVars.Order;
      }
    }
  }

  // show/hide boss meter
  for (i = 0; i < GAME_MAX_LOCALS; ++i) {
    PlayerHUDFlags* hud = hudGetPlayerFlags(i);
    if (hud)
      hud->Flags.Meter = mapBossMoby ? 1 : 0;
  }

  if (!mapBossMoby)
    return;

  struct MobPVar* pvars = (struct MobPVar*)mapBossMoby->PVar;
  float health = pvars->MobVars.Health / pvars->MobVars.Config.MaxHealth;

  // update meter and icon
  hudBossData->fHP = health;
  if (mapBossLastHealth != health) {
    mapBossLastHealth = health;
    hudBossData->bUpdate = 1;
  }

  u32 id = hudPanelGetElement((void*)0x222b18, 6);
  struct HUDWidgetRectangleObject* bossImgRectObject = (struct HUDWidgetRectangleObject*)hudCanvasGetObject(hudGetCanvas(4), id);
  if (bossImgRectObject)
    ((void (*)(struct HUDWidgetRectangleObject*, int))0x005ca3e8)(bossImgRectObject, mobGetSpawnParams(mapBossMoby)->BossTexUid);
}

//--------------------------------------------------------------------------
void mapUpdateBoltCounter(void)
{
  static struct HUDWidgetTextObject* lastWidget = NULL;
  static float baseScaleX = 0;
  static float baseScaleY = 0;

  // update the native animated balance before measuring its text
  ((void (*)(void))0x00557BD8)();

  u32 canvas = hudGetCurrentCanvas();
  if (canvas != 0) return;

  u32 id = hudPanelGetElement((void*)0x00222A50, 3);
  struct HUDWidgetTextObject* widget = (struct HUDWidgetTextObject*)hudCanvasGetObject(hudGetCanvas(canvas), id);
  if (!widget || !widget->ExternalStringMemory) return;

  if (widget != lastWidget) {
    lastWidget = widget;
    baseScaleX = widget->iFrame.ScaleX;
    baseScaleY = widget->iFrame.ScaleY;
  }

  // keep the original eight-digit width, including the native leading space
  float maxWidth = gfxGetFontWidth(" 99,999,999", -1, 1.0f);
  float textWidth = gfxGetFontWidth(widget->ExternalStringMemory, -1, 1.0f);
  float scale = 1.0f;
  if (maxWidth > 0 && textWidth > maxWidth)
    scale = maxWidth / textWidth;

  hudElementSetScale(id, baseScaleX * scale, baseScaleY * scale);
}

//--------------------------------------------------------------------------
void mapTick(void)
{
  mapApplyFixes();
}

//--------------------------------------------------------------------------
void mapTickEnd(void)
{
  mapUpdateBossMeter();
}

//--------------------------------------------------------------------------
void mapInit(void)
{
  int i;

  // disable native bolt counter clamp at 99,999,999
  POKE_U32(0x00598ADC, 0);

  // fit the native bolt counter text after each balance update
  HOOK_JAL(0x005579A4, &mapUpdateBoltCounter);

  // spawn area mod explosion on each ricochet of the v10 vipers
  HOOK_JAL(0x003C283C, &mapOnV10VipersHitSurface);

  // disable holoshields from disappearing
  //*(u16*)0x00401478 = 2;

  // Allow firing at the shield limit, replacing the oldest shield on spawn.
  HOOK_JAL(0x00400A48, &mapPlayerOnSpawnHoloshield);
  POKE_U32(0x003CF04C, 0x0000102D);

  // disable ammo drop despawn
  //POKE_U32(0x004FE814, 0);

  // disable jump pad effect
  POKE_U32(0x0042608C, 0);

  // bypass the two-node requirement and team check for teleporters
  POKE_U32(0x003DFD20, 0x10000006);
  POKE_U32(0x003DFD6C, 0);

  // disable team based holoshield toggling
  // enables players to shoot through eachothers shields
  POKE_U32(0x005A3830, 0x2402FFFF);
  POKE_U32(0x005A3834, 0x14500018);

  // force holoshield hit testing
  *(u32*)0x00401194 = 0;
  *(u32*)0x003FFDE8 = 0x1000000D;
  POKE_U32(0x003FFD98, 0x120000DD); // fix holo crash when owner leaves

	// Disables end game draw dialog
	*(u32*)0x0061fe84 = 0;

	// sets start of colored weapon icons to v10
	*(u32*)0x005420E0 = 0x2A020009;
	*(u32*)0x005420E4 = 0x10400005;

	// Removes MP check on HudAmmo weapon icon color (so v99 is pinkish)
	*(u32*)0x00542114 = 0;

	// Enable sniper to shoot through multiple enemies
	*(u32*)0x003FC2A8 = 0;

	// Disable sniper shot corn
	//*(u32*)0x003FC410 = 0;
	*(u32*)0x003FC5A8 = 0;

	// Fix v10 arb overlapping shots
	*(u32*)0x003F2E70 = 0x24020000;

  // fix bolt crank moby (1A27) resetting itself on capture
  POKE_U32(0x003D74C0, 0);
  POKE_U16(0x003D7844, 0xBF80);
  POKE_U32(0x003D7848, 0);
  POKE_U16(0x003D7850, 0x3F80);
  POKE_U32(0x003D7854, 0);

  // hook when MobyPlayDesiredSound plays a sound for a moby
  // lets us reduce the # of mob sounds
  HOOK_JAL(0x004f790c, &mapOnMobyPlayDesiredSound);
  HOOK_J(0x004fa800, &mapOnMobyPlayDesiredSound);

  // fix emp
  //POKE_U32(0x0042075C, 0x2C42010B);
  //POKE_U32(0x00420610, 0x24050001);
  //HOOK_JAL(0x00420634, &onEmpHitMoby);
  //HOOK_JAL(0x004209bc, &onEmpExplode);
  //HOOK_JAL(0x0041fb8c, &onEmpFired);

  // hook when v10 mag shot hits
  HOOK_JAL(0x0044B374, &mapOnV10MagDamageMoby);

	// Change mine update function to ours
  u32 mineUpdateFunc = 0x003c6c28;
  u32* updateFuncs = (u32*)0x00249980;
  for (i = 0; i < 113; ++i) {
    if (*updateFuncs == mineUpdateFunc) { *updateFuncs = (u32)&mapCustomMineMobyUpdate; }
    updateFuncs++;
  }

	// Change bangelize weapons call to ours
	//*(u32*)0x005DD890 = 0x0C000000 | ((u32)&customBangelizeWeapons >> 2);

	// Enable weapon version and v10 name variant in places that display weapon name
  HOOK_J_OP(0x00541850, &mapCustomGetGadgetVersionName, 0);

	// patch who killed me to prevent damaging others
  HOOK_JAL(0x005E07C8, &mapWhoKilledMeHook);
  HOOK_JAL(0x005E11B0, &mapWhoKilledMeHook);

  // patch mobs pushing you into walls and killing you
  POKE_U32(0x005e4188, 0);
  POKE_U32(0x005e419c, 0);
  HOOK_JAL(0x005e41bc, &mapPlayerOnPushedIntoWall);

  // disable contextual MP help (mp_PlayHelp)
  POKE_U32(0x005F85E8, 0x03E00008); // jr ra
  POKE_U32(0x005F85EC, 0); // nop delay slot

  // disable MP game mode introductions (Help_QueueMessageOnce)
  POKE_U32(0x00620E70, 0);
  POKE_U32(0x00620E88, 0);

	// set default ammo for flail to 8
	//*(u8*)0x0039A3B4 = 8;

	// disable targeting players
	*(u32*)0x005F8A80 = 0x10A20002;
	*(u32*)0x005F8A84 = 0x0000102D;
	*(u32*)0x005F8A88 = 0x24440001;
  
  // hook spawn
  HOOK_JAL(0x00610724, &mapGetResurrectPoint);
  HOOK_JAL(0x005e2d44, &mapGetResurrectPoint);

  // hook set player target moby
  HOOK_JAL(0x005f7dcc, &mapOnSetPlayerTargetMoby);

  // set health
  Player** players = playerGetAll();
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = players[i];
    if (!playerIsValid(player) || playerIsDead(player)) continue;
    
    playerSetHealth(player, player->MaxHealth);
  }
}
