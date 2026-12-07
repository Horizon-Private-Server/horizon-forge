/***************************************************
 * FILENAME :    banktitles.h
 *
 * DESCRIPTION :
 *      Shared title catalog and bank requests.
 */

#ifndef RAIDS_BANK_TITLES_H
#define RAIDS_BANK_TITLES_H

#include "bank/bank.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define BANK_TITLE_MAX_REQUIREMENTS (4)
#define BANK_TITLE_REQUIREMENT_DESCRIPTION_LENGTH (96)

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
enum RaidsTitleAction
{
  RAIDS_TITLE_BUY = 0,
  RAIDS_TITLE_EQUIP,
  RAIDS_TITLE_GET_STATUS,
};

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
typedef struct RaidsTitleRequirementStatus
{
  u32 Progress;
  u32 Target;
  char Description[BANK_TITLE_REQUIREMENT_DESCRIPTION_LENGTH];
} RaidsTitleRequirementStatus_t;

typedef struct RaidsTitleStatus
{
  u128 EligibleTitles;
  u32 Title;
  u32 RequirementCount;
  RaidsTitleRequirementStatus_t Requirements[BANK_TITLE_MAX_REQUIREMENTS];
} RaidsTitleStatus_t;

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
char* bankGetTitleName(int title);
u32 bankGetTitleColor(int title);
int bankHasTitle(int title);
// purchases validate eligibility and spend locally; pass zero price for equip/status
int bankTitleAction(int action, u32 argument, u32 price);
int bankTitleActionPending(void);
void bankRequestTitleStatus(int title);
RaidsTitleStatus_t* bankGetTitleStatus(void);
void bankTitlesTick(void);
void bankTitlesInit(void);

#endif // RAIDS_BANK_TITLES_H
