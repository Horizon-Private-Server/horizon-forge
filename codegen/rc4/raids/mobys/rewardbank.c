/***************************************************
 * FILENAME :    rewardbank.c
 *
 * DESCRIPTION :
 *      Local reward storage and controller-driven cash out.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <limits.h>
#include <libdl/net.h>
#include <libdl/string.h>

#include "bank/bank.h"
#include "game.h"
#include "menus/rewards.h"
#include "mobys/rewardbank.h"
#include "utils.h"

//--------------------------------------------------------------------------
struct RewardBankPVar* rewardBankGetPVar(Moby* moby)
{
  if (!moby || mobyIsDestroyed(moby) || moby->OClass != REWARD_BANK_OCLASS) return NULL;

  return moby->PVar;
}

//--------------------------------------------------------------------------
int rewardBankHasRewards(Moby* moby)
{
  struct RewardBankPVar* pvars = rewardBankGetPVar(moby);
  if (!pvars) return 0;

  int i;
  for (i = 0; i < REWARD_BANK_FIELD_COUNT; ++i) {
    if (pvars->Values[i] > 0) return 1;
  }

  return 0;
}

//--------------------------------------------------------------------------
int rewardBankUpdate(Moby* moby, int action, int field, s32 amount)
{
  struct RewardBankPVar* pvars = rewardBankGetPVar(moby);
  if (!pvars) return 0;

  switch (action) {
    case REWARD_BANK_ACTION_ADD:
    {
      if (field < 0 || field >= REWARD_BANK_FIELD_COUNT || amount < 0) return 0;

      s64 value = (s64)pvars->Values[field] + amount;
      pvars->Values[field] = value > INT_MAX ? INT_MAX : value < 0 ? 0 : (s32)value;
      return 1;
    }
    case REWARD_BANK_ACTION_RESET:
    {
      memset(pvars->Values, 0, sizeof(pvars->Values));
      return 1;
    }
    case REWARD_BANK_ACTION_SUBMIT:
    {
      // a broadcast controller must replay submission even when the host's bank is empty
      if (!rewardBankHasRewards(moby)) return 1;

      void* connection = netGetLobbyServerConnection();
      if (!MapConfig.State || !connection || !bankGetHasAccount() || bankHasPendingAccountAction()) return 1;

      u32 bolts = pvars->Values[REWARD_BANK_FIELD_BOLTS];
      u32 remainingBolts = (u32)-1 - bankGetBolts();
      bankAddBolts(bolts > remainingBolts ? remainingBolts : bolts);
      bankAddXP(pvars->Values[REWARD_BANK_FIELD_XP]);
      bankAddWeaponXP(pvars->Values[REWARD_BANK_FIELD_XP]);
      bankAddDreadpoints(pvars->Values[REWARD_BANK_FIELD_DREADPOINTS], bankGetLocalBank()->Account.EquippedClass);

      // fetch the server-clamped account after saving the local payout
      bankSendAccountToServer();
      bankRequestAccountFromServer();

      const char* title = pvars->TitleOffset ? (const char*)pvars + pvars->TitleOffset : NULL;
      rewardsShowPopup(pvars->Values[REWARD_BANK_FIELD_BOLTS], pvars->Values[REWARD_BANK_FIELD_XP],
        pvars->Values[REWARD_BANK_FIELD_XP], pvars->Values[REWARD_BANK_FIELD_DREADPOINTS], title);

      memset(pvars->Values, 0, sizeof(pvars->Values));
      return 1;
    }
    default: return 0;
  }
}
