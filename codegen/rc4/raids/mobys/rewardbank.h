/***************************************************
 * FILENAME :    rewardbank.h
 *
 * DESCRIPTION :
 *      Local reward storage and controller-driven cash out.
 */

#ifndef RAIDS_REWARD_BANK_H
#define RAIDS_REWARD_BANK_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <tamtypes.h>
#include <libdl/moby.h>

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define REWARD_BANK_OCLASS (0x4019)

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
enum RewardBankField
{
  REWARD_BANK_FIELD_BOLTS,
  REWARD_BANK_FIELD_XP,
  REWARD_BANK_FIELD_DREADPOINTS,
  REWARD_BANK_FIELD_COUNT,
};

enum RewardBankAction
{
  REWARD_BANK_ACTION_ADD,
  REWARD_BANK_ACTION_RESET,
  REWARD_BANK_ACTION_SUBMIT,
};

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct RewardBankPVar
{
  s32 Values[REWARD_BANK_FIELD_COUNT];
  u32 TitleOffset; // offset from pvars; zero uses the default popup title
};

typedef char RewardBankPVarSizeCheck[sizeof(struct RewardBankPVar) == 16 ? 1 : -1];

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
struct RewardBankPVar* rewardBankGetPVar(Moby* moby);
int rewardBankHasRewards(Moby* moby);
// values are nonnegative integers, saturated at INT_MAX; reset preserves the title
// stored xp is awarded to both hero and weapon xp on submission
int rewardBankUpdate(Moby* moby, int action, int field, s32 amount);

#endif // RAIDS_REWARD_BANK_H
