#include <libdl/game.h>
#include <libdl/gamesettings.h>
#include <libdl/math.h>
#include <libdl/net.h>
#include <libdl/player.h>
#include <libdl/stdio.h>
#include <libdl/string.h>

#include "bank/bankinternal.h"
#include "game.h"
#include "utils.h"
#include "common.h"
#include "bank/banktitles.h"
#include "bank/bankconsumables.h"
#include "stats.h"
#include "interop.h"

//--------------------------------------------------------------------------
// globals
//--------------------------------------------------------------------------
int bankHasAccount = 0;
long bankLastAccountRequestTime = 0;
int bankAccountSavePending;
int bankProgressionRewardsSuppressed;

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
u32 bankReservedBolts;

struct {
  u64 Xp;
  int Valid;
} bankHeroXpNotification;

//--------------------------------------------------------------------------
void bankProgressionReward(int kind, u64 amount)
{
  if (!bankHasAccount || bankProgressionRewardsSuppressed || !amount || !MapConfig.State
      || !MapConfig.Functions.ModeProgressionRewardFunc) return;

  MapConfig.Functions.ModeProgressionRewardFunc(kind, amount);
}

//--------------------------------------------------------------------------
int bankOnSetPlayerAccountRemote(void * connection, void * data)
{
  struct RaidsBankSetPlayerAccountMsg msg;
  memcpy(&msg, data, sizeof(msg));

  struct RaidsState* state = MapConfig.State;
  if (!state) return sizeof(msg);

  GameSettings* gs = gameGetSettings();
  if (!gs || msg.ClientId < 0 || msg.ClientId == gameGetMyClientId()) return sizeof(msg);

  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if (gs->PlayerClients[i] != msg.ClientId) continue;

    state->PlayerStates[i].State.Level = msg.Level;
    state->PlayerStates[i].State.Bolts = msg.Bolts;
  }

  return sizeof(msg);
}

//--------------------------------------------------------------------------
void bankBroadcastAccount(void)
{
  struct RaidsState* state = MapConfig.State;
  Player* player = playerGetFromSlot(0);
  if (!bankHasAccount || !state || !player) return;

  // broadcast
  void* connection = netGetDmeServerConnection();
  if (connection) {
    struct RaidsBankSetPlayerAccountMsg msg = {
      .ClientId = gameGetMyClientId(),
      .Level = bankGetLevel(),
      .Bolts = state->PlayerStates[player->PlayerId].State.Bolts
    };
    netBroadcastCustomAppMessage(NET_DELIVERY_CRITICAL, connection, CUSTOM_MSG_SET_PLAYER_ACCOUNT, sizeof(msg), &msg);
  }
}

//--------------------------------------------------------------------------
int bankGetHasAccount(void)
{
  return bankHasAccount;
}

//--------------------------------------------------------------------------
int bankHasPendingAccountRequest(void)
{
  long dtMs = (timerGetSystemTime() - bankLastAccountRequestTime) / SYSTEM_TIME_TICKS_PER_MS;
  return bankLastAccountRequestTime && dtMs < (2*TIME_SECOND);
}

//--------------------------------------------------------------------------
int bankHasPendingAccountAction(void)
{
  return bankContractActionPending() || bankTitleActionPending() || bankConsumableActionPending()
    || statsHasPendingLoad();
}

//--------------------------------------------------------------------------
void bankRequestAccountFromServer(void)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  bankLastAccountRequestTime = timerGetSystemTime();
  bankHasAccount = 0;
  struct RaidsGetBankAccountRequest msg = {
    .DestAddress = (u32)&bankLocalBank.Account,
    .DestHasFlagAddress = (u32)&bankHasAccount,
    .DestTimeFlagAddress = (u32)&bankLastAccountRequestTime,
    .AccountSize = sizeof(bankLocalBank.Account)
  };
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_GET_RAIDS_BANK_ACCOUNT_REQUEST, sizeof(msg), &msg);
  DPRINTF("request account\n");
}

//--------------------------------------------------------------------------
void bankSendAccountToServer(void)
{
  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  if (!localBank) return;
  if (!bankHasAccount) return;

  // coalesce saves until pending actions have reconciled the live account
  bankAccountSavePending = 1;
  if (bankHasPendingAccountAction()) return;

  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_UPDATE_RAIDS_BANK_ACCOUNT_REQUEST, sizeof(localBank->Account), &localBank->Account);
  bankAccountSavePending = 0;
  DPRINTF("sent account\n");
}

//--------------------------------------------------------------------------
void bankRequestAccountReset(void)
{
  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  if (!localBank) return;
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_RAIDS_RESET_ACCOUNT_REQUEST, 0, NULL);
  DPRINTF("sent account reset request\n");
}

//--------------------------------------------------------------------------
u32 bankGetBolts(void)
{
  u32 bolts = bankLocalBank.Account.Bolts;
  return bolts > bankReservedBolts ? bolts - bankReservedBolts : 0;
}

//--------------------------------------------------------------------------
u32 bankAddBolts(u32 amount)
{
  u32 boltsBefore = bankLocalBank.Account.Bolts;
  bankLocalBank.Account.Bolts = safeAddU32(bankLocalBank.Account.Bolts, amount);
  bankProgressionReward(RAIDS_PROGRESSION_BOLTS_EARNED, bankLocalBank.Account.Bolts - boltsBefore);
  return bankLocalBank.Account.Bolts;
}

//--------------------------------------------------------------------------
int bankSpendBolts(u32 amount)
{
  if (!bankHasAccount || bankHasPendingAccountRequest()) return 0;
  if (amount > bankGetBolts()) return 0;

  bankLocalBank.Account.Bolts -= amount;
  bankProgressionReward(RAIDS_PROGRESSION_BOLTS_SPENT, amount);
  return 1;
}

//--------------------------------------------------------------------------
void bankRecordWeaponUpgrade(int successful)
{
  bankProgressionReward(successful ? RAIDS_PROGRESSION_UPGRADE_SUCCESS : RAIDS_PROGRESSION_UPGRADE_FAILED, 1);
}

//--------------------------------------------------------------------------
int bankReserveBolts(u32 amount)
{
  if (!bankHasAccount || bankHasPendingAccountRequest()) return 0;
  if (amount > bankGetBolts()) return 0;

  bankReservedBolts += amount;
  return 1;
}

//--------------------------------------------------------------------------
int bankReturnReservedBolts(u32 amount)
{
  if (amount > bankReservedBolts) return 0;

  bankReservedBolts -= amount;
  return 1;
}

//--------------------------------------------------------------------------
u64 bankGetXP(void)
{
  return bankHasAccount ? bankLocalBank.Account.Experience : 0;
}

//--------------------------------------------------------------------------
u64 bankAddXP(u64 amount)
{
  if (!bankHasAccount) return 0;
  u64 xp = bankGetXP();

  // add xp
  bankLocalBank.Account.Experience = safeAddU64(xp, amount);
  bankProgressionReward(RAIDS_PROGRESSION_HERO_XP, bankLocalBank.Account.Experience - xp);

  // persist locally earned levels; ticks also observe server rewards
  if (getLevelFromXp(bankLocalBank.Account.Experience) > getLevelFromXp(xp)) bankSendAccountToServer();

  return bankGetXP();
}

//--------------------------------------------------------------------------
int bankGetLevel(void)
{
  static u64 lastXp = 0;
  static int lastLevel = 0;

  u64 xp = bankLocalBank.Account.Experience;
  if (xp == lastXp) return lastLevel;

  lastXp = xp;
  return lastLevel = getLevelFromXp(xp);
}

//--------------------------------------------------------------------------
float bankGetLevelProgress(void)
{
  u64 xp = bankLocalBank.Account.Experience;
  int level = getLevelFromXp(xp);
  if (level >= LEVELUP_MAX_PLAYER_LEVEL) return 1.0f;

  u64 lastXp = getXpForLevel(level);
  u64 nextXp = getXpForLevel(level + 1);
  if (xp < lastXp) xp = lastXp;
  float xpPerc = (float)((xp - lastXp) / (double)(nextXp - lastXp));
  return xpPerc;
}

//--------------------------------------------------------------------------
void bankAccountTick(void)
{
  if (!MapConfig.State || !bankHasAccount) return;
  if (bankAccountSavePending) bankSendAccountToServer();
  u64 xp = bankGetXP();
  if (bankHeroXpNotification.Valid && bankHeroXpNotification.Xp == xp) return;

  int level = getLevelFromXp(bankHeroXpNotification.Xp);
  int nextLevel = getLevelFromXp(xp);
  int changed = bankHeroXpNotification.Valid && nextLevel != level;
  bankHeroXpNotification.Xp = xp;
  bankHeroXpNotification.Valid = 1;

  if (changed) {
    if (nextLevel > level) {
      snprintf(bankLevelUpBuf, sizeof(bankLevelUpBuf), "You have reached level %d", nextLevel + 1);
      pushSnack(0, bankLevelUpBuf, 120);
    }
    bankUpdateLocalState(playerGetFromSlot(0));
  }
}

//--------------------------------------------------------------------------
void bankAccountInit(void)
{
  bankReservedBolts = 0;
  bankAccountSavePending = 0;
  bankProgressionRewardsSuppressed = 0;
  memset(&bankHeroXpNotification, 0, sizeof(bankHeroXpNotification));
  netInstallCustomMsgHandler(CUSTOM_MSG_SET_PLAYER_ACCOUNT, &bankOnSetPlayerAccountRemote);
}

//--------------------------------------------------------------------------
void bankAccountCleanup(void)
{
  netUninstallCustomMsgHandler(CUSTOM_MSG_SET_PLAYER_ACCOUNT, &bankOnSetPlayerAccountRemote);
}
