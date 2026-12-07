/***************************************************
 * FILENAME :		vendor.c
 * 
 * DESCRIPTION :
 * 		Handles logic for the vendors.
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
#include <libdl/radar.h>
#include <libdl/team.h>
#include "utils.h"
#include "shared.h"
#include "mobys/vendor.h"
#include "game.h"

extern char LocalPlayerStrBuffer[GAME_MAX_LOCALS][64];

Moby* VendorInteractionMoby;

//--------------------------------------------------------------------------
int vendorGetBlockedButtons(Player* player)
{
  if (!MapConfig.State || isOnHubWorld() || !playerIsValid(player) || playerIsDead(player)
      || !VendorInteractionMoby || mobyIsDestroyed(VendorInteractionMoby)
      || vector_sqrdistance(player->PlayerPosition, VendorInteractionMoby->Position)
        >= (VENDOR_INTERACT_RADIUS * VENDOR_INTERACT_RADIUS))
    return 0;

  // keep the refill press reserved through the interaction cooldown
  if (MapConfig.State->PlayerStates[player->PlayerId].ActionCooldownTicks > 0
      || getAmmoRefillCost(player) >= 0)
    return PAD_TRIANGLE;

  return 0;
}

//--------------------------------------------------------------------------
void vendorUpdateAnimation(Moby* moby)
{
  // open for any living player, regardless of ammo or interaction cooldown
  int nearby = 0;
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (playerIsValid(player) && !playerIsDead(player)
        && vector_sqrdistance(player->PlayerPosition, moby->Position)
          < (VENDOR_INTERACT_RADIUS * VENDOR_INTERACT_RADIUS)) {
      nearby = 1;
      break;
    }
  }

  int animation = moby->AnimSeqId;
  int finished = moby->AnimSeq
    && moby->AnimSeqT >= *(u8*)((u8*)moby->AnimSeq + 0x10) - 1;
  if (nearby) {
    if (animation == VENDOR_ANIM_CLOSED || animation == VENDOR_ANIM_CLOSING)
      animation = VENDOR_ANIM_OPENING;
    else if (animation == VENDOR_ANIM_OPENING && finished)
      animation = VENDOR_ANIM_ACTIVE;
  } else {
    if (animation == VENDOR_ANIM_OPENING || animation == VENDOR_ANIM_ACTIVE)
      animation = VENDOR_ANIM_CLOSING;
    else if (animation == VENDOR_ANIM_CLOSING && finished)
      animation = VENDOR_ANIM_CLOSED;
  }

  if (moby->AnimSeqId != animation)
    mobyAnimTransition(moby, animation, 0, 0);
  moby->AnimSpeed = 1;
}

//--------------------------------------------------------------------------
void vendorUpdate(Moby* moby)
{
  if (!MapConfig.State)
    return;

  vendorUpdateAnimation(moby);

  // use survival's green weapon vendor blip
  int blipIdx = radarGetBlipIndex(moby);
  if (blipIdx >= 0) {
    RadarBlip* blip = radarGetBlips() + blipIdx;
    blip->X = moby->Position[0];
    blip->Y = moby->Position[1];
    blip->Life = 31;
    blip->Type = 4;
    blip->Team = TEAM_GREEN;
    blip->Moby = moby;
  }

  // hub world has infinite ammo
  if (isOnHubWorld()) return;

  Player* localPlayer = playerGetFromSlot(0);
  if (playerIsValid(localPlayer) && !playerIsDead(localPlayer)
      && vector_sqrdistance(localPlayer->PlayerPosition, moby->Position)
        < (VENDOR_INTERACT_RADIUS * VENDOR_INTERACT_RADIUS))
    VendorInteractionMoby = moby;

  VECTOR dt;
  int i;
  for (i = 0; i < GAME_MAX_LOCALS; ++i) {
    Player* player = playerGetFromSlot(i);
    if (!playerIsValid(player) || playerIsDead(player))
      continue;
    
	  struct RaidsPlayer * playerData = &MapConfig.State->PlayerStates[player->PlayerId];
    if (playerData->ActionCooldownTicks == 0) {
      vector_subtract(dt, player->PlayerPosition, moby->Position);
      if (vector_sqrmag(dt) < (VENDOR_INTERACT_RADIUS * VENDOR_INTERACT_RADIUS)) {
        
        // get cost
        int cost = getAmmoRefillCost(player);
        if (cost >= 0) {

          // draw help popup
          snprintf(LocalPlayerStrBuffer[i], sizeof(LocalPlayerStrBuffer[i]), "\x12 Refill Ammo \x0E%'d", cost);
          uiShowPopup(i, LocalPlayerStrBuffer[i]);
          playerData->MessageCooldownTicks = 3;

          if (padGetButtonDown(i, PAD_TRIANGLE) > 0 && bankTryChargeLocalAccount(player, cost)) {
            playerData->ActionCooldownTicks = TPS;
            replenishAmmo(player);
          }
        }
      }
    }

  }
}

//--------------------------------------------------------------------------
void vendorStart(void)
{
  
}

//--------------------------------------------------------------------------
void vendorInit(void)
{
  VendorInteractionMoby = NULL;

  // set update function for vendors
  Moby* moby = mobyListGetStart();
	while ((moby = mobyFindNextByOClass(moby, VENDOR_OCLASS)))
	{
		if (!mobyIsDestroyed(moby)) {
      DPRINTF("found vendor %08X\n", (u32)moby);

      moby->PUpdate = vendorUpdate;
      moby->ModeBits &= ~(MOBY_MODE_BIT_NO_UPDATE | MOBY_MODE_BIT_NO_POST_UPDATE);
      moby->UpdateDist = -1;
      mobyAnimTransition(moby, VENDOR_ANIM_CLOSED, 0, 0);
      moby->AnimSpeed = 1;
    }

		++moby;
	}
}
