/***************************************************
 * FILENAME :    banktitles.c
 *
 * DESCRIPTION :
 *      Shared title names, colors and bank requests.
 */

#include <tamtypes.h>
#include <libdl/net.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/ui.h>

#include "bank/banktitles.h"
#include "common.h"
#include "game.h"
#include "utils.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define TITLE_COLOR_WHITE (0x80FFFFFF)
#define TITLE_COLOR_GREEN (0x8050D070)
#define TITLE_COLOR_BLUE (0x80FFB060)
#define TITLE_COLOR_PURPLE (0x80E080D0)
#define TITLE_COLOR_GOLD (0x8050D8FF)
#define TITLE_COLOR_CYAN (0x80E8E060)
#define TITLE_COLOR_MINT (0x80B8E890)
#define TITLE_COLOR_ORANGE (0x8050A0FF)
#define TITLE_COLOR_RED (0x807078F0)

//--------------------------------------------------------------------------
// title catalog
//--------------------------------------------------------------------------
static char* const bankTitleNames[RAIDS_PLAYER_TITLE_COUNT] = {
  [RAIDS_PLAYER_TITLE_NONE] = "No Title",
  [RAIDS_PLAYER_TITLE_BAD_WITH_MONEY] = "Bad With Money",
  [RAIDS_PLAYER_TITLE_WILL_KILL_FOR_BOLTS] = "Will Kill for Bolts",
  [RAIDS_PLAYER_TITLE_SUNK_COST_ENTHUSIAST] = "Sunk Cost Enthusiast",
  [RAIDS_PLAYER_TITLE_CORPORATE_LIABILITY] = "Corporate Liability",
  [RAIDS_PLAYER_TITLE_LOOT_GOBLIN] = "Loot Goblin",
  [RAIDS_PLAYER_TITLE_LEGALLY_A_WEAPON] = "Legally a Weapon",
  [RAIDS_PLAYER_TITLE_MEGACORP_MIDDLE_MANAGER] = "Megacorp Middle Manager",
  [RAIDS_PLAYER_TITLE_WALKING_TAX_WRITE_OFF] = "Walking Tax Write-Off",
  [RAIDS_PLAYER_TITLE_TRUST_FUND_BABY] = "Trust Fund Baby",
  [RAIDS_PLAYER_TITLE_MORALLY_BANKRUPT] = "Morally Bankrupt",
  [RAIDS_PLAYER_TITLE_FINANCIALLY_UNSUPERVISED] = "Financially Unsupervised",
  [RAIDS_PLAYER_TITLE_SECRET_AGENT_CLANK] = "Secret Agent Clank",
  [RAIDS_PLAYER_TITLE_OOH_SHINY] = "Ooh, Shiny!",
  [RAIDS_PLAYER_TITLE_TOO_MUCH_FREE_TIME] = "Too Much Free Time",
  [RAIDS_PLAYER_TITLE_KING_LEVIATHAN_COMPLETIONIST] = "Royal Pain",
  [RAIDS_PLAYER_TITLE_KING_LEVIATHAN_EXTERMINATOR] = "Kingslayer",
  [RAIDS_PLAYER_TITLE_WARRANTY_VOIDER] = "Warranty Voider",
  [RAIDS_PLAYER_TITLE_UNLICENSED_ENGINEER] = "Unlicensed Engineer",
  [RAIDS_PLAYER_TITLE_SKILL_ISSUE] = "Skill Issue",
  [RAIDS_PLAYER_TITLE_MATERIAL_GIRL] = "Material Girl",
  [RAIDS_PLAYER_TITLE_COMPULSIVE_HOARDER] = "Compulsive Hoarder",
  [RAIDS_PLAYER_TITLE_RNGS_FAVORITE_CHILD] = "Blessed by RNGesus",
  [RAIDS_PLAYER_TITLE_THE_CHOSEN_ONE] = "The Chosen One",
  [RAIDS_PLAYER_TITLE_BUILT_DIFFERENT] = "Built Different",
  [RAIDS_PLAYER_TITLE_NO_LIFER] = "No Lifer",
  [RAIDS_PLAYER_TITLE_CHRONICALLY_ONLINE] = "Chronically Online",
  [RAIDS_PLAYER_TITLE_GRASS_AVOIDER] = "Grass Avoider",
  [RAIDS_PLAYER_TITLE_CERTIFIED_BUTTON_MASHER] = "Certified Button Masher",
  [RAIDS_PLAYER_TITLE_PROFESSIONALLY_UNQUALIFIED] = "Professionally Unqualified",
  [RAIDS_PLAYER_TITLE_PROBABLY_A_BOT] = "Probably a Bot",
  [RAIDS_PLAYER_TITLE_PUBLIC_NUISANCE] = "Public Nuisance",
  [RAIDS_PLAYER_TITLE_INSURANCE_NIGHTMARE] = "Insurance Nightmare",
  [RAIDS_PLAYER_TITLE_UNSUPERVISED_ADULT] = "Unsupervised Adult",
  [RAIDS_PLAYER_TITLE_COURTNEY_GEARS_NUMBER_ONE_FAN] = "Courtney Gears #1 Fan",
  [RAIDS_PLAYER_TITLE_CLANK_APOLOGIST] = "Clank Apologist",
  [RAIDS_PLAYER_TITLE_QWARKS_DEFENSE_ATTORNEY] = "Qwark's Defense Attorney",
  [RAIDS_PLAYER_TITLE_AI_SLOP] = "AI Slop",
  [RAIDS_PLAYER_TITLE_DEFINITELY_HUMAN] = "Definitely Human",
  [RAIDS_PLAYER_TITLE_DUCT_TAPE_ENGINEER] = "Duct Tape Engineer",
  [RAIDS_PLAYER_TITLE_CERTIFIED_FIRE_HAZARD] = "Certified Fire Hazard",
  [RAIDS_PLAYER_TITLE_WALKING_RECALL] = "Walking Recall",
  [RAIDS_PLAYER_TITLE_UNINSURABLE] = "Uninsurable",
  [RAIDS_PLAYER_TITLE_WARRANTY_CRIMINAL] = "Warranty Criminal",
  [RAIDS_PLAYER_TITLE_FAILED_SUCCESSFULLY] = "Failed Successfully",
  [RAIDS_PLAYER_TITLE_TAX_EVADER] = "Tax Evader",
  [RAIDS_PLAYER_TITLE_SLEEP_DEPRIVED] = "Sleep Deprived",
  [RAIDS_PLAYER_TITLE_PART_TIME_HUMAN] = "Part Time Human",
  [RAIDS_PLAYER_TITLE_COMMUNITY_PROBLEM] = "Community Problem",
  [RAIDS_PLAYER_TITLE_DISCOUNT_LOMBAX] = "Discount Lombax",
  [RAIDS_PLAYER_TITLE_DISPOSABLE_TALENT] = "Disposable Talent",
  [RAIDS_PLAYER_TITLE_SPONSORS_REGRET] = "Sponsor's Regret",
  [RAIDS_PLAYER_TITLE_RATINGS_LIABILITY] = "Ratings Liability",
  [RAIDS_PLAYER_TITLE_BARELY_SENTIENT] = "Barely Sentient",
  [RAIDS_PLAYER_TITLE_FACTORY_DEFECT] = "Factory Defect",
  [RAIDS_PLAYER_TITLE_PREVIOUSLY_BANNED] = "Previously Banned",
  [RAIDS_PLAYER_TITLE_THREE_BOLTS_IN_A_TRENCHCOAT] = "Three Bolts in a Trenchcoat",
  [RAIDS_PLAYER_TITLE_CATACROM_COMPLETIONIST] = "Grave Robber",
  [RAIDS_PLAYER_TITLE_RNGESUS] = "RNGesus",
  [RAIDS_PLAYER_TITLE_NVIDIA_SHAREHOLDER] = "Nvidia Shareholder",
  [RAIDS_PLAYER_TITLE_CIRCULAR_FINANCER] = "Circular Financer",
  [RAIDS_PLAYER_TITLE_GRAVEYARD_BULLY] = "Graveyard Bully",
  [RAIDS_PLAYER_TITLE_UNDERTAKER] = "Undertaker",
};

static const u32 bankTitleColors[RAIDS_PLAYER_TITLE_COUNT] = {
  [RAIDS_PLAYER_TITLE_NONE] = TITLE_COLOR_WHITE,
  [RAIDS_PLAYER_TITLE_BAD_WITH_MONEY] = TITLE_COLOR_WHITE,
  [RAIDS_PLAYER_TITLE_WILL_KILL_FOR_BOLTS] = TITLE_COLOR_WHITE,
  [RAIDS_PLAYER_TITLE_SUNK_COST_ENTHUSIAST] = TITLE_COLOR_GREEN,
  [RAIDS_PLAYER_TITLE_CORPORATE_LIABILITY] = TITLE_COLOR_GREEN,
  [RAIDS_PLAYER_TITLE_LOOT_GOBLIN] = TITLE_COLOR_GREEN,
  [RAIDS_PLAYER_TITLE_LEGALLY_A_WEAPON] = TITLE_COLOR_BLUE,
  [RAIDS_PLAYER_TITLE_MEGACORP_MIDDLE_MANAGER] = TITLE_COLOR_BLUE,
  [RAIDS_PLAYER_TITLE_WALKING_TAX_WRITE_OFF] = TITLE_COLOR_PURPLE,
  [RAIDS_PLAYER_TITLE_TRUST_FUND_BABY] = TITLE_COLOR_PURPLE,
  [RAIDS_PLAYER_TITLE_MORALLY_BANKRUPT] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_FINANCIALLY_UNSUPERVISED] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_SECRET_AGENT_CLANK] = TITLE_COLOR_BLUE,
  [RAIDS_PLAYER_TITLE_OOH_SHINY] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_TOO_MUCH_FREE_TIME] = TITLE_COLOR_BLUE,
  [RAIDS_PLAYER_TITLE_KING_LEVIATHAN_COMPLETIONIST] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_KING_LEVIATHAN_EXTERMINATOR] = TITLE_COLOR_PURPLE,
  [RAIDS_PLAYER_TITLE_WARRANTY_VOIDER] = TITLE_COLOR_CYAN,
  [RAIDS_PLAYER_TITLE_UNLICENSED_ENGINEER] = TITLE_COLOR_ORANGE,
  [RAIDS_PLAYER_TITLE_SKILL_ISSUE] = TITLE_COLOR_RED,
  [RAIDS_PLAYER_TITLE_MATERIAL_GIRL] = TITLE_COLOR_MINT,
  [RAIDS_PLAYER_TITLE_COMPULSIVE_HOARDER] = TITLE_COLOR_GREEN,
  [RAIDS_PLAYER_TITLE_RNGS_FAVORITE_CHILD] = TITLE_COLOR_PURPLE,
  [RAIDS_PLAYER_TITLE_THE_CHOSEN_ONE] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_BUILT_DIFFERENT] = TITLE_COLOR_ORANGE,
  [RAIDS_PLAYER_TITLE_NO_LIFER] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_CHRONICALLY_ONLINE] = TITLE_COLOR_CYAN,
  [RAIDS_PLAYER_TITLE_GRASS_AVOIDER] = TITLE_COLOR_GREEN,
  [RAIDS_PLAYER_TITLE_CERTIFIED_BUTTON_MASHER] = TITLE_COLOR_CYAN,
  [RAIDS_PLAYER_TITLE_PROFESSIONALLY_UNQUALIFIED] = TITLE_COLOR_WHITE,
  [RAIDS_PLAYER_TITLE_PROBABLY_A_BOT] = TITLE_COLOR_CYAN,
  [RAIDS_PLAYER_TITLE_PUBLIC_NUISANCE] = TITLE_COLOR_GREEN,
  [RAIDS_PLAYER_TITLE_INSURANCE_NIGHTMARE] = TITLE_COLOR_RED,
  [RAIDS_PLAYER_TITLE_UNSUPERVISED_ADULT] = TITLE_COLOR_ORANGE,
  [RAIDS_PLAYER_TITLE_COURTNEY_GEARS_NUMBER_ONE_FAN] = TITLE_COLOR_PURPLE,
  [RAIDS_PLAYER_TITLE_CLANK_APOLOGIST] = TITLE_COLOR_BLUE,
  [RAIDS_PLAYER_TITLE_QWARKS_DEFENSE_ATTORNEY] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_AI_SLOP] = TITLE_COLOR_CYAN,
  [RAIDS_PLAYER_TITLE_DEFINITELY_HUMAN] = TITLE_COLOR_MINT,
  [RAIDS_PLAYER_TITLE_DUCT_TAPE_ENGINEER] = TITLE_COLOR_CYAN,
  [RAIDS_PLAYER_TITLE_CERTIFIED_FIRE_HAZARD] = TITLE_COLOR_RED,
  [RAIDS_PLAYER_TITLE_WALKING_RECALL] = TITLE_COLOR_ORANGE,
  [RAIDS_PLAYER_TITLE_UNINSURABLE] = TITLE_COLOR_RED,
  [RAIDS_PLAYER_TITLE_WARRANTY_CRIMINAL] = TITLE_COLOR_ORANGE,
  [RAIDS_PLAYER_TITLE_FAILED_SUCCESSFULLY] = TITLE_COLOR_MINT,
  [RAIDS_PLAYER_TITLE_TAX_EVADER] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_SLEEP_DEPRIVED] = TITLE_COLOR_PURPLE,
  [RAIDS_PLAYER_TITLE_PART_TIME_HUMAN] = TITLE_COLOR_PURPLE,
  [RAIDS_PLAYER_TITLE_COMMUNITY_PROBLEM] = TITLE_COLOR_RED,
  [RAIDS_PLAYER_TITLE_DISCOUNT_LOMBAX] = TITLE_COLOR_WHITE,
  [RAIDS_PLAYER_TITLE_DISPOSABLE_TALENT] = TITLE_COLOR_WHITE,
  [RAIDS_PLAYER_TITLE_SPONSORS_REGRET] = TITLE_COLOR_ORANGE,
  [RAIDS_PLAYER_TITLE_RATINGS_LIABILITY] = TITLE_COLOR_ORANGE,
  [RAIDS_PLAYER_TITLE_BARELY_SENTIENT] = TITLE_COLOR_WHITE,
  [RAIDS_PLAYER_TITLE_FACTORY_DEFECT] = TITLE_COLOR_CYAN,
  [RAIDS_PLAYER_TITLE_PREVIOUSLY_BANNED] = TITLE_COLOR_RED,
  [RAIDS_PLAYER_TITLE_THREE_BOLTS_IN_A_TRENCHCOAT] = TITLE_COLOR_GREEN,
  [RAIDS_PLAYER_TITLE_CATACROM_COMPLETIONIST] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_RNGESUS] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_NVIDIA_SHAREHOLDER] = TITLE_COLOR_GREEN,
  [RAIDS_PLAYER_TITLE_CIRCULAR_FINANCER] = TITLE_COLOR_GOLD,
  [RAIDS_PLAYER_TITLE_GRAVEYARD_BULLY] = TITLE_COLOR_PURPLE,
  [RAIDS_PLAYER_TITLE_UNDERTAKER] = TITLE_COLOR_GOLD,
};

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct RaidsTitleRequest
{
  u32 Action;
  u32 Argument;
  u32 RequestId;
  u32 ReplyAddress;
  u32 AccountSize;
  u32 Bolts;
};

struct RaidsTitleReply
{
  u128 OwnedTitles;
  u32 RequestId;
  u32 Result;
  u32 Bolts;
  u32 EquippedTitle;
  RaidsTitleStatus_t Status;
};

typedef char RaidsTitleRequestSizeCheck[sizeof(struct RaidsTitleRequest) == 24 ? 1 : -1];
typedef char RaidsTitleReplySizeCheck[sizeof(struct RaidsTitleReply) == 480 ? 1 : -1];
typedef char RaidsTitleRequirementStatusSizeCheck[sizeof(RaidsTitleRequirementStatus_t) == 104 && offsetof(RaidsTitleRequirementStatus_t, Description) == 8 ? 1 : -1];
typedef char RaidsTitleStatusSizeCheck[sizeof(RaidsTitleStatus_t) == 448 && offsetof(RaidsTitleStatus_t, Requirements) == 24 ? 1 : -1];
typedef char RaidsTitleReplyPayloadCheck[sizeof(struct RaidsTitleReply) <= 504 ? 1 : -1];
typedef char RaidsTitleReplyTitlesOffsetCheck[offsetof(struct RaidsTitleReply, OwnedTitles) == 0 && offsetof(struct RaidsTitleReply, RequestId) == 16 && offsetof(struct RaidsTitleReply, EquippedTitle) == 28 && offsetof(struct RaidsTitleReply, Status) == 32 ? 1 : -1];

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct RaidsTitleRequest bankTitleRequest;
struct RaidsTitleReply bankTitleReply;
RaidsTitleStatus_t bankTitleStatus;
int bankHasTitleStatus;
int bankTitlePending;
long bankTitleLastSend;

//--------------------------------------------------------------------------
char* bankGetTitleName(int title)
{
  if (title < 0 || title >= RAIDS_PLAYER_TITLE_COUNT) title = RAIDS_PLAYER_TITLE_NONE;
  return bankTitleNames[title];
}

//--------------------------------------------------------------------------
u32 bankGetTitleColor(int title)
{
  if (title < 0 || title >= RAIDS_PLAYER_TITLE_COUNT) title = RAIDS_PLAYER_TITLE_NONE;
  return bankTitleColors[title];
}

//--------------------------------------------------------------------------
int bankHasTitle(int title)
{
  if (title == RAIDS_PLAYER_TITLE_NONE) return 1;
  if (!bankGetHasAccount() || title < 0 || title >= RAIDS_PLAYER_TITLE_COUNT) return 0;

  // check one word without relying on 128-bit shift helpers
  u32 words[BANK_TITLE_CAPACITY / 32];
  memcpy(words, &bankGetLocalBank()->Account.OwnedTitles, sizeof(words));
  return (words[title / 32] & (1u << (title % 32))) != 0;
}

//--------------------------------------------------------------------------
int bankTitleActionPending(void)
{
  return bankTitlePending;
}

//--------------------------------------------------------------------------
RaidsTitleStatus_t* bankGetTitleStatus(void)
{
  return bankHasTitleStatus ? &bankTitleStatus : NULL;
}

//--------------------------------------------------------------------------
void bankSendTitleAction(void)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  bankTitleLastSend = timerGetSystemTime();
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_RAIDS_TITLE_ACTION, sizeof(bankTitleRequest), &bankTitleRequest);
}

//--------------------------------------------------------------------------
int bankTitleAction(int action, u32 argument, u32 price)
{
  if (!bankGetHasAccount() || bankHasPendingAccountRequest() || bankHasPendingAccountAction() || shouldCloseHubMenu()
      || !netGetLobbyServerConnection()) return 0;

  if (argument >= RAIDS_PLAYER_TITLE_COUNT) return 0;
  RaidsPlayerAccount_t* account = &bankGetLocalBank()->Account;
  u32 owned[BANK_TITLE_CAPACITY / 32];
  memcpy(owned, &account->OwnedTitles, sizeof(owned));
  if (action == RAIDS_TITLE_BUY) {
    if (!argument || bankHasTitle(argument) || !bankHasTitleStatus) return 0;
    u32 eligible[BANK_TITLE_CAPACITY / 32];
    memcpy(eligible, &bankTitleStatus.EligibleTitles, sizeof(eligible));
    if (!(eligible[argument / 32] & (1u << (argument % 32)))) return 0;
    if (bankGetBolts() < price) return 0;
  } else if (action == RAIDS_TITLE_EQUIP) {
    if (!bankHasTitle(argument)) return 0;
  } else if (action != RAIDS_TITLE_GET_STATUS) {
    return 0;
  }

  if (action != RAIDS_TITLE_GET_STATUS) bankSendAccountToServer();
  if (action == RAIDS_TITLE_BUY) {
    if (!bankSpendBolts(price)) return 0;
    owned[argument / 32] |= 1u << (argument % 32);
    memcpy(&account->OwnedTitles, owned, sizeof(owned));
  }
  if (action != RAIDS_TITLE_GET_STATUS) account->EquippedTitle = argument;
  memset(&bankTitleReply, 0, sizeof(bankTitleReply));

  // retain the same request id on retries
  u32 previousId = bankTitleRequest.RequestId;
  bankTitleRequest.Action = action;
  bankTitleRequest.Argument = argument;
  bankTitleRequest.RequestId = (u32)(timerGetSystemTime() / SYSTEM_TIME_TICKS_PER_MS);
  if (bankTitleRequest.RequestId <= previousId) bankTitleRequest.RequestId = previousId + 1;
  if (!bankTitleRequest.RequestId) bankTitleRequest.RequestId = 1;
  bankTitleRequest.ReplyAddress = (u32)&bankTitleReply;
  bankTitleRequest.AccountSize = sizeof(RaidsPlayerAccount_t);
  bankTitleRequest.Bolts = account->Bolts;
  bankTitlePending = 1;
  if (action != RAIDS_TITLE_GET_STATUS) bankSendAccountToServer();
  bankSendTitleAction();
  return 1;
}

//--------------------------------------------------------------------------
void bankRequestTitleStatus(int title)
{
  if (title < 0 || title >= RAIDS_PLAYER_TITLE_COUNT) return;
  bankTitleAction(RAIDS_TITLE_GET_STATUS, title, 0);
}

//--------------------------------------------------------------------------
void bankTitlesTick(void)
{
  if (!MapConfig.State || !bankGetHasAccount()) return;

  if (bankTitlePending && bankTitleReply.RequestId == bankTitleRequest.RequestId) {
    RaidsPlayerAccount_t* account = &bankGetLocalBank()->Account;

    account->OwnedTitles = bankTitleReply.OwnedTitles;
    account->EquippedTitle = bankTitleReply.EquippedTitle;
    bankTitleStatus = bankTitleReply.Status;
    bankHasTitleStatus = 1;
    bankTitlePending = 0;

    if (bankTitleRequest.Action != RAIDS_TITLE_GET_STATUS) {
      uiPlaySound(bankTitleReply.Result ? UI_SOUND_ID_CONFIRM : UI_SOUND_ID_REJECT, 0);
      pushSnack(0, !bankTitleReply.Result ? "Unable to update title"
        : bankTitleRequest.Action == RAIDS_TITLE_BUY ? "Title purchased" : "Title updated", 180);
    }
  }

  // retry without repeating a charge
  if (bankTitlePending && timerGetSystemTime() - bankTitleLastSend >= 2 * TIME_SECOND * SYSTEM_TIME_TICKS_PER_MS)
    bankSendTitleAction();
}

//--------------------------------------------------------------------------
void bankTitlesInit(void)
{
  // raw map code loads do not clear uninitialized data
  memset(&bankTitleRequest, 0, sizeof(bankTitleRequest));
  memset(&bankTitleReply, 0, sizeof(bankTitleReply));
  memset(&bankTitleStatus, 0, sizeof(bankTitleStatus));
  bankHasTitleStatus = 0;
  bankTitlePending = 0;
  bankTitleLastSend = 0;
}
