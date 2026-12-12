#include <libdl/net.h>
#include <libdl/player.h>
#include <libdl/string.h>
#include "bank/bankinternal.h"
#include "game.h"
#include "utils.h"
#include "common.h"
#include "bank/banktitles.h"
#include "bank/bankconsumables.h"

// send as binary payload from server
RaidsPlayerBank_t bankLocalBank = {};

struct BankVTable bankVTable = {
  .GetLocalBank = &bankGetLocalBank,
  .GetPlayerEquippedClass = &bankGetPlayerEquippedClass,
  .GetClassName = &classesGetName,
  .GetPlayerClassSkillRank = &bankGetPlayerClassSkillRank,
  .GetPlayerClassSkillMultiplier = &bankGetPlayerClassSkillMultiplier,
  .GetPlayerTemporaryClassSkillPoints = &bankGetPlayerTemporaryClassSkillPoints,
  .SetPlayerTemporaryClassSkillPoints = &bankSetPlayerTemporaryClassSkillPoints,
  .AddPlayerTemporaryClassSkillPoints = &bankAddPlayerTemporaryClassSkillPoints,
  .ResetPlayerTemporaryClassSkillPoints = &bankResetPlayerTemporaryClassSkillPoints,
  .GetItemName = &bankGetItemName,
  .GetRarityFromQuality = &bankGetRarityFromQuality,
  .GetEquippedWeaponModRarity = &bankGetEquippedWeaponModRarity,
  .GetEquippedWeaponFromGadgetBox = &bankGetEquippedWeaponFromGadgetBox,

  .RequestInventoryFromServer = &bankRequestInventoryFromServer,
  .SendInventoryItemToServer = &bankSendInventoryItemToServer,
  .RequestEquippedInventoryFromServer = &bankRequestEquippedInventoryFromServer,
  .RequestAccountFromServer = &bankRequestAccountFromServer,
  .SendAccountToServer = &bankSendAccountToServer,
  .RequestEquippedClassProgressFromServer = &bankRequestEquippedClassProgressFromServer,
  .RequestAllClassProgressFromServer = &bankRequestAllClassProgressFromServer,
  .SpendClassSkillPoint = &bankSpendClassSkillPoint,
  .ResetClassSkills = &bankResetClassSkills,
  .RequestContractsFromServer = &bankRequestContractsFromServer,
  .SendContractStatsToServer = &bankSendContractStatsToServer,
  .RequestMapStats = &bankRequestMapStats,

  .GetHasEquippedInventory = &bankGetHasEquippedInventory,
  .HasPendingEquippedInventoryRequest = &bankHasPendingEquippedInventoryRequest,
  .GetHasAccount = &bankGetHasAccount,
  .HasPendingAccountRequest = &bankHasPendingAccountRequest,
  .GetHasEquippedClassProgress = &bankGetHasEquippedClassProgress,
  .HasPendingEquippedClassProgressRequest = &bankHasPendingEquippedClassProgressRequest,
  .GetHasAllClassProgress = &bankGetHasAllClassProgress,
  .HasPendingAllClassProgressRequest = &bankHasPendingAllClassProgressRequest,
  .GetHasContracts = &bankGetHasContracts,
  .HasPendingContractsRequest = &bankHasPendingContractsRequest,

  .GetXP = &bankGetXP,
  .AddXP = &bankAddXP,
  .GetLevel = &bankGetLevel,
  .GetBolts = &bankGetBolts,
  .AddBolts = &bankAddBolts,
  .GetWeaponXP = &bankGetWeaponXP,
  .AddWeaponXP = &bankAddWeaponXP,
  .GetClassXP = &bankGetClassXP,
  .AddDreadpoints = &bankAddDreadpoints,
  .GetClassLevel = &bankGetClassLevel,
  .GetClassDefinition = &classesGetDefinition,
  .HasPendingAccountAction = &bankHasPendingAccountAction,
  .SpendBolts = &bankSpendBolts,
  .ReserveBolts = &bankReserveBolts,
  .ReturnReservedBolts = &bankReturnReservedBolts,
};

char bankLevelUpBuf[64];

//--------------------------------------------------------------------------
RaidsPlayerBank_t* bankGetLocalBank(void)
{
  return &bankLocalBank;
}

//--------------------------------------------------------------------------
void bankUpdateLocalState(Player * player)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  if (!player || !player->PlayerMoby || !player->pNetPlayer || !player->IsLocal) return;
  if (!playerIsConnected(player)) return;

  int playerId = player->PlayerId;
  RaidsPlayerBank_t* localBank = bankGetLocalBank();

  // save level
  state->PlayerStates[playerId].State.Level = bankGetLevel();

  // save to equipped
  int i;
  for (i = 0; i < WEAPON_SLOT_OMNI_SHIELD; ++i) {
    memcpy(&state->PlayerStates[playerId].Inventory, &localBank->EquippedInventory, sizeof(RaidsPlayerEquippedInventory_t));
  }

  if (player->LocalPlayerIndex == 0) {
    bankBroadcastEquippedInventory();
    bankBroadcastAccount();
    bankBroadcastEquippedClassProgress();
  }
}

//--------------------------------------------------------------------------
void bankStart(void)
{
  static int sentBank = 0;
  if (sentBank && !bankLocalBank.EquippedInventory.RefreshLocalInventory) return;
  if (!bankHasAccount || !bankHasEquippedInventory || !bankHasEquippedClassProgress || bankHasPendingEquippedClassProgressRequest() || !classesGetDefinition(bankLocalBank.EquippedClassProgress.ClassType)) return;

  Player* player = playerGetFromSlot(0);
  if (!playerIsValid(player) || !player->IsLocal || !bankGetPlayerEquippedClass(player->PlayerId) || !netGetDmeServerConnection()) return;

  // Publish the initial bank together, then only when inventory changes.
  bankUpdateLocalState(player);
  bankLocalBank.EquippedInventory.RefreshLocalInventory = 0;
  sentBank = 1;
}

//--------------------------------------------------------------------------
void bankTick(void)
{
  int i;

  bankTitlesTick();
  bankConsumablesTick();
  bankContractsTick();
  bankAccountTick();
  bankWeaponsTick();
  bankClassesTick();

  // process players
  Player** players = playerGetAll();
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    bankTickPlayer(players[i]);
  }
}

//--------------------------------------------------------------------------
void bankInit(void)
{
  memset(bankLevelUpBuf, 0, sizeof(bankLevelUpBuf));
  bankTitlesInit();
  bankConsumablesInit();
  bankContractsInit();
  bankInventoryInit();
  bankAccountInit();
  bankClassesInit();
  bankWeaponsInit();
  MapConfig.BankVTable = &bankVTable;
}

//--------------------------------------------------------------------------
void bankCleanup(void)
{
  bankContractsCleanup();
  bankInventoryCleanup();
  bankAccountCleanup();
  bankClassesCleanup();
}
