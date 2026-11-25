#include <libdl/game.h>
#include <libdl/gamesettings.h>
#include <libdl/hud.h>
#include <libdl/net.h>
#include <libdl/player.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/ui.h>
#include <libdl/weapon.h>
#include "bank/bankconsumables.h"
#include "bank/bankinternal.h"
#include "game.h"
#include "utils.h"
#include "common.h"

u32 bankRarityColors[] = {
  [RAIDS_ITEM_RARITY_COMMON] 0x80D0D0D0,
  [RAIDS_ITEM_RARITY_UNCOMMON] 0x80000000,
  [RAIDS_ITEM_RARITY_RARE] 0x80000000,
  [RAIDS_ITEM_RARITY_LEGENDARY] 0x80000000,
  [RAIDS_ITEM_RARITY_MYTHIC] 0x80000000,
};

char bankRarityCode[] = {
  [RAIDS_ITEM_RARITY_COMMON] '\x08',
  [RAIDS_ITEM_RARITY_UNCOMMON] '\x0A',
  [RAIDS_ITEM_RARITY_RARE] '\x09',
  [RAIDS_ITEM_RARITY_LEGENDARY] '\x0B',
  [RAIDS_ITEM_RARITY_MYTHIC] '\x0E'
};

int bankHasEquippedInventory = 0;
long bankLastEquippedInventoryRequestTime = 0;
u32 bankInventoryRequestId;

//--------------------------------------------------------------------------
int bankOnSetPlayerEquippedInventoryRemote(void * connection, void * data)
{
  struct RaidsBankSetPlayerEquippedInventoryMsg msg;
  memcpy(&msg, data, sizeof(msg));

  struct RaidsState* state = MapConfig.State;
  if (!state) return sizeof(msg);

  GameSettings* gs = gameGetSettings();
  if (!gs) return sizeof(msg);

  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if (gs->PlayerClients[i] != msg.ClientId) continue;

    memcpy(&state->PlayerStates[i].Inventory, &msg.EquippedInventory, sizeof(state->PlayerStates[i].Inventory));
  }

  return sizeof(msg);
}

//--------------------------------------------------------------------------
void bankBroadcastEquippedInventory(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  Player* player = playerGetFromSlot(0);
  if (!player) return;

  int playerId = player->PlayerId;

  // broadcast
  void* connection = netGetDmeServerConnection();
  if (connection) {
    struct RaidsBankSetPlayerEquippedInventoryMsg msg = {
      .ClientId = gameGetMyClientId()
    };
    memcpy(&msg.EquippedInventory, &state->PlayerStates[playerId].Inventory, sizeof(msg.EquippedInventory));
    netBroadcastCustomAppMessage(NET_DELIVERY_CRITICAL, connection, CUSTOM_MSG_SET_PLAYER_EQUIPPED_INVENTORY, sizeof(msg), &msg);
  }
}

//--------------------------------------------------------------------------
int bankGetHasEquippedInventory(void)
{
  return bankHasEquippedInventory;
}

//--------------------------------------------------------------------------
int bankHasPendingEquippedInventoryRequest(void)
{
  long dtMs = (timerGetSystemTime() - bankLastEquippedInventoryRequestTime) / SYSTEM_TIME_TICKS_PER_MS;
  return bankLastEquippedInventoryRequestTime && dtMs < (2*TIME_SECOND);
}

//--------------------------------------------------------------------------
void bankRequestEquippedInventoryFromServer(void)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  bankLastEquippedInventoryRequestTime = timerGetSystemTime();
  bankHasEquippedInventory = 0;
  struct RaidsGetBankRequest msg = {
    .DestAddress = (u32)&bankLocalBank.EquippedInventory,
    .DestHasFlagAddress = (u32)&bankHasEquippedInventory,
    .DestTimeFlagAddress = (u32)&bankLastEquippedInventoryRequestTime
  };
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_GET_RAIDS_BANK_EQUIPPED_INVENTORY_REQUEST, sizeof(msg), &msg);
  DPRINTF("request equipped inventory\n");
}

//--------------------------------------------------------------------------
void bankRequestInventoryFromServer(RaidsPlayerInventoryPage_t* inventory, int filter, int page, int sort)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  inventory->LastRequestTime = timerGetSystemTime();
  inventory->HasFlag = 0;
  struct RaidsGetBankInventoryRequest msg = {
    .DestAddress = (u32)inventory,
    .DestHasFlagAddress = (u32)&inventory->HasFlag,
    .DestTimeFlagAddress = (u32)&inventory->LastRequestTime,
    .Filter = filter,
    .Page = page,
    .Sort = sort
  };
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_GET_RAIDS_BANK_INVENTORY_REQUEST, sizeof(msg), &msg);
  DPRINTF("request inventory\n");
}

//--------------------------------------------------------------------------
void bankSendInventoryItemToServer(RaidsInventoryItem_t* item, enum RaidsItemUpdateAction action)
{
  struct RaidsUpdateBankInventoryItemRequest msg;

  if (!item) return;
  if (!item->Type) return;

  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  if (!localBank) return;
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  memset(&msg, 0, sizeof(msg));
  memcpy(&msg.Item, item, sizeof(RaidsInventoryItem_t));
  u32 requestId = (u32)(timerGetSystemTime() / SYSTEM_TIME_TICKS_PER_MS);
  if (requestId <= bankInventoryRequestId) requestId = bankInventoryRequestId + 1;
  if (!requestId) requestId = 1;
  bankInventoryRequestId = requestId;
  msg.RequestId = requestId;
  msg.Action = action;
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_UPDATE_RAIDS_BANK_INVENTORY_ITEM_REQUEST, sizeof(msg), &msg);
  DPRINTF("sent inventory item %08X action:%d\n", item->Uid, action);
}

//--------------------------------------------------------------------------
int bankItemIsWeapon(RaidsInventoryItem_t* item)
{
  return item && item->Type == RAIDS_ITEM_WEAPON;
}

//--------------------------------------------------------------------------
int bankItemIsMisc(RaidsInventoryItem_t* item)
{
  return item && item->Type == RAIDS_ITEM_MISC;
}

//--------------------------------------------------------------------------
int bankCanUseItem(RaidsInventoryItem_t* item)
{
  RaidsPlayerClassProgress_t* playerClass = bankHasAccount && bankHasEquippedClassProgress ? &bankLocalBank.EquippedClassProgress : NULL;
  int level = playerClass ? bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType)) : 0;
  Player* player = playerGetFromSlot(0);
  return bankClassCanUseItem(playerClass, item, level, player ? player->PlayerId : -1);
}

//--------------------------------------------------------------------------
enum RaidsItemRarity bankGetRarityFromQuality(int quality)
{
  if (quality < 64) return RAIDS_ITEM_RARITY_COMMON;
  if (quality < 128) return RAIDS_ITEM_RARITY_UNCOMMON;
  if (quality < 192) return RAIDS_ITEM_RARITY_RARE;
  if (quality < 255) return RAIDS_ITEM_RARITY_LEGENDARY;
  return RAIDS_ITEM_RARITY_MYTHIC;
}

//--------------------------------------------------------------------------
int bankGetItemTexIdOverride(RaidsInventoryItem_t* item)
{
  if (!bankItemIsMisc(item)) return 0;

  switch (item->MiscData.Type) {
    case RAIDS_MISC_ITEM_SALVAGERS_SIGNAL: return 37; // aiming alpha mod
    case RAIDS_MISC_ITEM_FORTUNES_FAVOR: return 46; // jackpot alpha mod
    case RAIDS_MISC_ITEM_DOUBLE_XP: return 41; // xp alpha mod
  }

  return 0;
}

//--------------------------------------------------------------------------
void bankGetItemName(RaidsInventoryItem_t* item, char* buf, int bufSize)
{
  if (!item) return;

  int rarity = bankGetRarityFromQuality(item->Quality);
  if (bankItemIsMisc(item)) {
    char* name = "Misc Item";
    switch (item->MiscData.Type) {
      case RAIDS_MISC_ITEM_DOUBLE_XP: name = "Double XP"; break;
      case RAIDS_MISC_ITEM_SALVAGERS_SIGNAL: name = "Salvager's Signal"; break;
      case RAIDS_MISC_ITEM_FORTUNES_FAVOR: name = "Fortune's Favor"; break;
    }
    snprintf(buf, bufSize, "%c%s\x08", bankRarityCode[rarity], name);
    return;
  }
  if (!bankItemIsWeapon(item)) {
    snprintf(buf, bufSize, "Unknown Item");
    return;
  }

  struct GadgetDef* gadgetDef = weaponGetDef(item->WeaponData.GadgetId, 0);
  snprintf(buf, bufSize, "%c%s V%d\x08", bankRarityCode[rarity], uiMsgString(rarity > RAIDS_ITEM_RARITY_LEGENDARY ? gadgetDef->upgQSTag : gadgetDef->quickSelectTag), item->WeaponData.Proficiency + 1);
}

//--------------------------------------------------------------------------
int bankGetPlayerIdxFromGadgetBox(GadgetBox* gbox)
{
  if (!gbox) return -1;

  Player** players = playerGetAll();
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if (players[i] && players[i]->GadgetBox == gbox) return i;
  }

  return -1;
}

//--------------------------------------------------------------------------
RaidsPlayerEquippedInventory_t* bankGetEquippedFromGadgetBox(GadgetBox* gbox)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return NULL;

  int playerId = bankGetPlayerIdxFromGadgetBox(gbox);
  if (playerId < 0) return NULL;

  return &state->PlayerStates[playerId].Inventory;
}

//--------------------------------------------------------------------------
int bankSellItem(RaidsInventoryItem_t* item)
{
  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  if (!localBank) return 0;
  if (!bankGetHasAccount() || bankHasPendingAccountRequest()) return 0;
  if (!bankGetHasEquippedInventory() || bankHasPendingEquippedInventoryRequest()) return 0;
  if (!item) return 0;
  if (!bankItemIsWeapon(item) && !bankItemIsMisc(item)) return 0;
  if (bankItemIsConsumable(item)) return 0;
  if (item->Notify == RAIDS_ITEM_NOTIFY_FAV) return 0;

  if (bankItemIsWeapon(item)) {
    RaidsInventoryItem_t* weapon = bankGetLocalEquippedWeapon(item->WeaponData.GadgetId);
    if (weapon != NULL && weapon->Uid == item->Uid) return 0;
  }

  // broadcast
  bankSendInventoryItemToServer(item, RAIDS_ITEM_UPDATE_SELL);

  // apply sell
  localBank->Account.Bolts += item->Price;
  memset(item, 0, sizeof(RaidsInventoryItem_t));

  return 1;
}

//--------------------------------------------------------------------------
int bankEquipItem(RaidsInventoryItem_t* item)
{
  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  if (!localBank) return 0;
  if (!bankGetHasEquippedInventory() || bankHasPendingEquippedInventoryRequest()) return 0;
  if (!item) return 0;
  if (!bankItemIsWeapon(item)) return 0;

  memcpy(&localBank->EquippedInventory.Items[bankGetEquipSlotFromGadgetId(item->WeaponData.GadgetId)], item, sizeof(RaidsInventoryItem_t));

  bankSendInventoryItemToServer(item, RAIDS_ITEM_UPDATE_EQUIP);
  bankRequestEquippedInventoryFromServer();
  //localBank->EquippedInventory.RefreshLocalInventory = 1;
  return 1;
}

//--------------------------------------------------------------------------
int bankUnequipItem(RaidsInventoryItem_t* item)
{
  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  if (!localBank || !bankGetHasEquippedInventory() || bankHasPendingEquippedInventoryRequest()) return 0;
  if (!bankItemIsWeapon(item) || !netGetLobbyServerConnection()) return 0;

  RaidsInventoryItem_t* equippedWeapon = bankGetLocalEquippedWeapon(item->WeaponData.GadgetId);
  if (!equippedWeapon || equippedWeapon->Uid != item->Uid) return 0;

  bankSendInventoryItemToServer(item, RAIDS_ITEM_UPDATE_UNEQUIP);
  memset(equippedWeapon, 0, sizeof(RaidsInventoryItem_t));
  bankRequestEquippedInventoryFromServer();
  return 1;
}

//--------------------------------------------------------------------------
void bankInventoryInit(void)
{
  bankInventoryRequestId = 0;

  netInstallCustomMsgHandler(CUSTOM_MSG_SET_PLAYER_EQUIPPED_INVENTORY, &bankOnSetPlayerEquippedInventoryRemote);

  bankRarityColors[RAIDS_ITEM_RARITY_UNCOMMON] = hudGetTeamColor(TEAM_GREEN, 0);
  bankRarityColors[RAIDS_ITEM_RARITY_RARE] = hudGetTeamColor(TEAM_BLUE, 0);
  bankRarityColors[RAIDS_ITEM_RARITY_LEGENDARY] = hudGetTeamColor(TEAM_PURPLE, 0);
  bankRarityColors[RAIDS_ITEM_RARITY_MYTHIC] = hudGetTeamColor(TEAM_RED, 0);
}

//--------------------------------------------------------------------------
void bankInventoryCleanup(void)
{
  netUninstallCustomMsgHandler(CUSTOM_MSG_SET_PLAYER_EQUIPPED_INVENTORY, &bankOnSetPlayerEquippedInventoryRemote);
}
