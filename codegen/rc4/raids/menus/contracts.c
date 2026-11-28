/***************************************************
 * FILENAME :    contracts.c
 *
 * DESCRIPTION :
 *      Contract menus, progress displays and vendor interaction.
 *
 * AUTHOR :      Daniel "Dnawrkshp" Gerendasy
 */

#include <libdl/game.h>
#include <libdl/net.h>
#include <libdl/pad.h>
#include <libdl/player.h>
#include <libdl/stdio.h>
#include <libdl/stdlib.h>
#include <libdl/string.h>
#include <libdl/ui.h>
#include <libdl/hud.h>
#include <libdl/graphics.h>

#include "bank/bank.h"
#include "menus/contracts.h"
#include "controller.h"
#include "game.h"
#include "menus/levelselect.h"
#include "menus/menu.h"
#include "utils.h"
#include "window.h"
#include "common.h"

struct ContractsState
{
  int SelectedMap;
  int* Maps;
  int MapCount;
  int MapTabOffset;
  int Difficulty;
  int MissionType;
  int HasOpened;

#if DEBUG
  int SelectedContract;
#endif

  u32 RewardPopupVersion;
  long RewardPopupStarted;
  int RewardPopupPending;
} contractsState;

extern int mapContractRulesCount;

#if DEBUG
//--------------------------------------------------------------------------
RaidsContract_t* contractsGetRerollContract(void)
{
  if (!isOnHubWorld() || !gameAmIHost() || !bankGetHasAccount() || !bankGetHasContracts()
      || bankHasPendingContractsRequest() || bankContractActionPending() || contractsState.SelectedMap < 0
      || !PATCH_INTEROP || !PATCH_INTEROP->GetCustomMapDef)
    return NULL;

  // wait for the selected map's board before allowing a reroll
  CustomMapDef_t* def = PATCH_INTEROP->GetCustomMapDef(contractsState.SelectedMap);
  RaidsContractPage_t* page = &bankGetLocalBank()->ContractPage;
  if (!def || strncmp(page->MapFilename, def->Filename, 64) != 0
      || page->Difficulty != contractsState.Difficulty || !page->Count || page->Count > BANK_MAX_CONTRACTS)
    return NULL;

  // keep the selection valid after a board refresh
  if (contractsState.SelectedContract < 0 || contractsState.SelectedContract >= page->Count)
    contractsState.SelectedContract = 0;

  RaidsContract_t* contract = &page->Contracts[contractsState.SelectedContract];
  return contract->Uid && contract->OwnerAccountId == page->OwnerAccountId ? contract : NULL;
}
#endif

//--------------------------------------------------------------------------
int contractsIsContractCompleted(RaidsContract_t* contract)
{
  return contract && contract->Uid && (contract->Flags & RAIDS_CONTRACT_COMPLETE);
}

//--------------------------------------------------------------------------
int contractsIsContractExpired(RaidsContract_t* contract)
{
  return contract && contract->Uid && !contractsIsContractCompleted(contract) && !contract->RemainingSeconds;
}

//--------------------------------------------------------------------------
int contractsReadMapExtraData(CustomMapDef_t* def, struct RaidsCustomMapExtraData* extra)
{
  if (!def || !PATCH_INTEROP || !PATCH_INTEROP->ReadCustomMapExtraData
      || def->ForcedCustomModeId != CUSTOM_MODE_RAIDS || !(def->CustomModeExtraDataMask & (1 << CUSTOM_MODE_RAIDS)))
    return 0;

  // the fixed header includes the enabled contract rule count
  return PATCH_INTEROP->ReadCustomMapExtraData(def->Filename, extra, sizeof(*extra), CUSTOM_MODE_RAIDS) == sizeof(*extra)
    && extra->RaidsVersion == RAIDS_VERSION
    && extra->MissionType >= RAIDS_MISSION_HUB && extra->MissionType <= RAIDS_MISSION_MINIGAME;
}

//--------------------------------------------------------------------------
int contractsGetMapMissionType(CustomMapDef_t* def)
{
  struct RaidsCustomMapExtraData extra;
  return contractsReadMapExtraData(def, &extra) ? extra.MissionType : -1;
}

//--------------------------------------------------------------------------
int contractsMapIsCompatible(int index)
{
  if (!PATCH_INTEROP || !PATCH_INTEROP->GetCustomMapDef)
    return 0;

  struct RaidsCustomMapExtraData extra;
  return contractsReadMapExtraData(PATCH_INTEROP->GetCustomMapDef(index), &extra)
    && extra.ContractRulesCount > 0 && extra.ContractRulesCount <= RAIDS_CONTRACT_MAX_RULES;
}

//--------------------------------------------------------------------------
void contractsRefreshMaps(void)
{
  contractsCleanup();
  contractsState.MapCount = 0;
  if (!PATCH_INTEROP || !PATCH_INTEROP->GetCustomMapDefCount || !PATCH_INTEROP->GetCustomMapDef)
    return;

  int count = PATCH_INTEROP->GetCustomMapDefCount();
  if (count <= 0)
    return;

  contractsState.Maps = malloc(count * sizeof(*contractsState.Maps));
  if (!contractsState.Maps)
    return;

  // include only compatible maps with enabled contract rules
  int i;
  for (i = 0; i < count; ++i) {
    if (contractsMapIsCompatible(i))
      contractsState.Maps[contractsState.MapCount++] = i;
  }
}

//--------------------------------------------------------------------------
void contractsSaveVisitedMap(CustomMapDef_t* def)
{
  if (!MapConfig.State || isOnHubWorld() || !def || !mapContractRulesCount)
    return;

  struct RaidsContractsMenuState* saved = &MapConfig.State->ContractsMenu;
  safe_strcpy(saved->MapFilename, def->Filename, sizeof(saved->MapFilename));
  saved->Difficulty = contractsState.Difficulty;
}

//--------------------------------------------------------------------------
void contractsSelectMap(int direction)
{
  if (!isOnHubWorld() || !PATCH_INTEROP || !PATCH_INTEROP->GetCustomMapDef)
    return;

  // translate the map index into a position in the compatible-map list
  CustomMapDef_t* def = NULL;
  int selected = -1;
  int i;
  for (i = 0; i < contractsState.MapCount; ++i) {
    if (contractsState.Maps[i] == contractsState.SelectedMap)
      selected = i;
  }

  if (contractsState.MapCount) {
    if (selected < 0)
      selected = direction < 0 ? contractsState.MapCount - 1 : 0;
    else if (direction) {
      selected = (selected + (direction < 0 ? contractsState.MapCount - 1 : 1)) % contractsState.MapCount;
    }

    contractsState.SelectedMap = contractsState.Maps[selected];
    def = PATCH_INTEROP->GetCustomMapDef(contractsState.SelectedMap);
  }

  if (!def)
    contractsState.SelectedMap = -1;

  // request the selected board
  contractsState.MissionType = contractsGetMapMissionType(def);
  if (contractsState.MissionType == RAIDS_MISSION_MINIGAME)
    contractsState.Difficulty = 0;
  bankSelectContractMap(def ? def->Filename : NULL, contractsState.Difficulty, 0);
}

//--------------------------------------------------------------------------
void contractsOpen(void)
{
  if (!MapConfig.State || (!isOnHubWorld() && !mapContractRulesCount)
      || shouldCloseMenu() || MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE)
    return;

  MapConfig.State->MenuOpen = RAIDS_CUSTOM_MENU_CONTRACTS;

  if (isOnHubWorld()) {
    contractsRefreshMaps();

    // start with the last visited contract map, then keep the hub's selection
    if (!contractsState.HasOpened) {
      struct RaidsContractsMenuState* saved = &MapConfig.State->ContractsMenu;
      contractsState.Difficulty = saved->Difficulty >= 0 && saved->Difficulty < 5 ? saved->Difficulty : 0;
      contractsState.SelectedMap = -1;

      int i;
      for (i = 0; i < contractsState.MapCount; ++i) {
        CustomMapDef_t* def = PATCH_INTEROP->GetCustomMapDef(contractsState.Maps[i]);
        if (def && strncmp(def->Filename, saved->MapFilename, sizeof(saved->MapFilename)) == 0) {
          contractsState.SelectedMap = contractsState.Maps[i];
          break;
        }
      }
      contractsState.HasOpened = 1;
    }

    contractsSelectMap(0);
  } else {
    // follow the loaded map during missions
    contractsState.SelectedMap = -1;
    contractsState.Difficulty = MapConfig.State->DifficultyStars;
    contractsState.MissionType = MapConfig.State->MissionType;
    CustomMapDef_t* def = MapConfig.State->CurrentMapDef;
    contractsSaveVisitedMap(def);

    RaidsContractPage_t* page = &bankGetLocalBank()->ContractPage;
    if (def && (!bankGetHasContracts() || strncmp(page->MapFilename, def->Filename, 64) != 0
        || page->Difficulty != contractsState.Difficulty)) {
      bankSelectContractMap(def->Filename, contractsState.Difficulty, 0);
    }
  }

  padDisableInput();
  uiPlaySound(UI_SOUND_ID_OPEN_MENU, 0);
}

//--------------------------------------------------------------------------
void contractsClose(void)
{
  if (!MapConfig.State || MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_CONTRACTS)
    return;

  MapConfig.State->MenuOpen = RAIDS_CUSTOM_MENU_NONE;
  contractsCleanup();
  restoreInputAfterMenu();
}

//--------------------------------------------------------------------------
void contractsDrawMapTabs(Window_t* window)
{
  int selected = -1;
  int i;
  for (i = 0; i < contractsState.MapCount; ++i) {
    if (contractsState.Maps[i] == contractsState.SelectedMap)
      selected = i;
  }

  // scroll whole tabs to keep the selected map visible
  int visibleTabs = contractsState.MapCount < 3 ? contractsState.MapCount : 3;
  if (!visibleTabs)
    return;
  if (selected < contractsState.MapTabOffset)
    contractsState.MapTabOffset = selected;
  if (selected >= contractsState.MapTabOffset + visibleTabs)
    contractsState.MapTabOffset = selected - visibleTabs + 1;

  // clamp the tab range after maps have been added or removed
  int maxOffset = contractsState.MapCount - visibleTabs;
  if (contractsState.MapTabOffset > maxOffset)
    contractsState.MapTabOffset = maxOffset;
  if (contractsState.MapTabOffset < 0)
    contractsState.MapTabOffset = 0;

  const float arrowWidth = 12;
  const float spacing = RAIDS_MENU_SHADOW_OFFSET + RAIDS_MENU_LIST_SPACING + 2;
  float tabWidth = (window->Width - 2*arrowWidth - (visibleTabs - 1)*spacing - RAIDS_MENU_SHADOW_OFFSET) / visibleTabs;
  for (i = contractsState.MapTabOffset; i < contractsState.MapTabOffset + visibleTabs; ++i) {
    CustomMapDef_t* def = PATCH_INTEROP->GetCustomMapDef(contractsState.Maps[i]);
    if (!def)
      continue;

    Window_t tab;
    windowCreateFrom(&tab, window, arrowWidth + (i - contractsState.MapTabOffset)*(tabWidth + spacing), 0,
      tabWidth, window->Height - RAIDS_MENU_SHADOW_OFFSET, TEXT_ALIGN_TOPLEFT);
    menuDrawShadowedBox(&tab, 0, 0, tab.Width, tab.Height, RAIDS_MENU_OPTION_COLOR);
    if (i == selected)
      menuDrawSelection(&tab, 0, 0, tab.Width, tab.Height, 1);
    menuDrawFittedTextEx(&tab, 6, 4, tab.Width - 12, 0.7, RAIDS_MENU_TEXT_COLOR, def->Name, TEXT_ALIGN_TOPLEFT, i == selected);
    menuDrawFittedTextEx(&tab, 6, 18, tab.Width - 12, 0.5, RAIDS_MENU_SECONDARY_COLOR,
      levelselectGetMissionTypeName(def->Subsort / 10000), TEXT_ALIGN_TOPLEFT, i == selected);
  }

  if (contractsState.MapTabOffset > 0)
    menuDrawFittedText(window, 2, window->Height/2, arrowWidth - 4, 0.7, RAIDS_MENU_TEXT_COLOR, "<", TEXT_ALIGN_MIDDLELEFT);
  if (contractsState.MapTabOffset < maxOffset)
    menuDrawFittedText(window, window->Width - 2, window->Height/2, arrowWidth - 4, 0.7, RAIDS_MENU_TEXT_COLOR, ">",
      TEXT_ALIGN_MIDDLERIGHT);
}

//--------------------------------------------------------------------------
void contractsDrawText(Window_t* window, float x, float y, float width, float scale, u32 color, char* text, enum TextAlign alignment)
{
  float textWidth = gfxGetFontWidth(text, -1, scale);
  if (textWidth > width)
    scale *= (width - 1) / textWidth;

  menuDrawFittedText(window, x, y, width, scale, color, text, alignment);
}

//--------------------------------------------------------------------------
void contractsDrawStars(Window_t* window, float x, float y, float size, int difficulty)
{
  int i;
  gfxSetupGifPaging(0);
  for (i = 0; i < RAIDS_DIFFICULTY_COUNT; ++i) {
    windowDrawSprite(window, TEXT_ALIGN_TOPLEFT, x + i*(size + 2), y, size, size,
      LEVELSELECT_STAR_SPRITE_ID, i <= difficulty ? 0x8000C0C0 : 0x80808080, TEXT_ALIGN_TOPLEFT);
  }
  gfxDoGifPaging();
}

//--------------------------------------------------------------------------
void contractsDrawReward(Window_t* window, float x, float rewardY, float width, char* label, u32 amount, u32 bonus, int includeBonus)
{
  char text[32];

  // include the speed bonus without overflowing the displayed reward
  if (includeBonus)
    amount = bonus > (u32)-1 - amount ? (u32)-1 : amount + bonus;

  contractsDrawText(window, x + width/2, rewardY - 14, width - 8, 0.55, 0x80989898, label, TEXT_ALIGN_TOPCENTER);
  snprintf(text, sizeof(text), "%'u", amount);
  contractsDrawText(window, x + width/2, rewardY, width - 8, 0.8, RAIDS_MENU_TEXT_COLOR, text, TEXT_ALIGN_TOPCENTER);
}

//--------------------------------------------------------------------------
void contractsDrawRewardDifficulty(Window_t* window, int difficulty, int completed)
{
  const float starSize = 9;
  float starsWidth = RAIDS_DIFFICULTY_COUNT * (starSize + 2) - 2;
  float badgeY = window->Height * 0.55 - 44;
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, 8, badgeY, window->Width - 16, 28,
    RAIDS_MENU_TRACK_COLOR, TEXT_ALIGN_TOPLEFT);
  contractsDrawText(window, window->Width/2, badgeY + 3, window->Width - 24, 0.5,
    RAIDS_MENU_SECONDARY_COLOR, completed ? "Completed at" : "Rewards shown for", TEXT_ALIGN_TOPCENTER);
  contractsDrawStars(window, (window->Width - starsWidth)/2, badgeY + 15, starSize, difficulty);
}

//--------------------------------------------------------------------------
void contractsDrawCard(Window_t* window, RaidsContract_t* contract)
{
  char text[96];
  float width = window->Width - 16;
  float progressY = window->Height - 24;
  menuDrawShadowedBox(window, 0, 0, window->Width, window->Height, RAIDS_MENU_OPTION_COLOR);
  windowBorder(window, contractsIsContractExpired(contract) ? RAIDS_MENU_WARNING_COLOR : RAIDS_MENU_TRACK_COLOR, 1, 1, 1, 1);

  if (!contract->Uid) {
    menuDrawFittedText(window, window->Width/2, window->Height/2, width, 0.65, RAIDS_MENU_SECONDARY_COLOR,
      "No contract", TEXT_ALIGN_MIDDLECENTER);
    return;
  }

  // resolve the contract state before choosing labels and colors
  int completed = contractsIsContractCompleted(contract);
  int expired = contractsIsContractExpired(contract);
  int isClear = contract->Type == RAIDS_CONTRACT_CLEAR;
  u32 targetCount = !isClear ? bankGetContractTargetCount(contract) : 0;
  u32 count = !isClear ? *bankGetContractCountValue(contract) : 0;
  int awaitingConfirmation = (contract->Type == RAIDS_CONTRACT_KILL || contract->Type == RAIDS_CONTRACT_TASK)
    && targetCount && count >= targetCount && !completed && !expired;
  char* status = (contract->Flags & RAIDS_CONTRACT_CLAIMED) ? "Claimed"
    : (contract->Flags & RAIDS_CONTRACT_CLAIMABLE) ? "Ready to claim"
    : completed ? "Completed before joining" : expired ? "Expired"
    : awaitingConfirmation ? "Awaiting confirmation"
    : contract->Type == RAIDS_CONTRACT_TASK && !(contract->Flags & RAIDS_CONTRACT_TASK_STARTED)
      ? "Not started" : "ACTIVE";
  int active = !completed && !expired && !awaitingConfirmation
    && !(contract->Flags & (RAIDS_CONTRACT_CLAIMED | RAIDS_CONTRACT_CLAIMABLE));
  int readyToClaim = (contract->Flags & RAIDS_CONTRACT_CLAIMABLE) && !(contract->Flags & RAIDS_CONTRACT_CLAIMED);

  // stack the objective, status and timer above the rewards
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, 1, 1, window->Width - 2, 41, 0x78202020, TEXT_ALIGN_TOPLEFT);
  if (isClear)
    snprintf(text, sizeof(text), "Complete Raid");
  else if (contract->Type == RAIDS_CONTRACT_TASK)
    snprintf(text, sizeof(text), "Complete %u", targetCount);
  else
    snprintf(text, sizeof(text), "Kill %u", targetCount);
  contractsDrawText(window, window->Width/2, 7, width, 0.8, RAIDS_MENU_TEXT_COLOR, text, TEXT_ALIGN_TOPCENTER);
  contractsDrawText(window, window->Width/2, 25, width, 0.65, RAIDS_MENU_TEXT_COLOR,
    isClear ? "Any difficulty" : contract->Name, TEXT_ALIGN_TOPCENTER);

  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, 8, 49, width, 16,
    readyToClaim ? 0x60203810 : active ? 0x60382010 : RAIDS_MENU_TRACK_COLOR, TEXT_ALIGN_TOPLEFT);
  contractsDrawText(window, window->Width/2, 57, width - 8, 0.6,
    readyToClaim ? 0x8060E080 : active ? 0x80FFB060 : RAIDS_MENU_SECONDARY_COLOR, status, TEXT_ALIGN_MIDDLECENTER);

  // show a clear time for finished raids, otherwise the remaining contract lifetime
  char statusTime[32];
  char* timeLabel = NULL;
  if (completed && isClear && contract->Completion.CompletedTimeMs) {
    timeLabel = "Clear time";
    formatDuration(statusTime, sizeof(statusTime), contract->Completion.CompletedTimeMs / 1000);
  } else if (!completed && !awaitingConfirmation && !expired) {
    timeLabel = "Expires in";
    formatDuration(statusTime, sizeof(statusTime), contract->RemainingSeconds);
  }

  if (timeLabel) {
    contractsDrawText(window, window->Width/2, 71, width, 0.5, RAIDS_MENU_SECONDARY_COLOR, timeLabel, TEXT_ALIGN_TOPCENTER);
    contractsDrawText(window, window->Width/2, 83, width, 0.65, RAIDS_MENU_TEXT_COLOR, statusTime, TEXT_ALIGN_TOPCENTER);
  }

  // completion contracts split their payout between completion and speed
  float progress = completed ? 1 : 0;
  int includeBonus = 0;
  float completionPercent = 100;
  int speedEarned = 0;
  int hasSpeedRequirement = 0;
  RaidsContractReward_t bonus = {};
  if (isClear) {
    bonus = contract->Completion.SpeedBonus;
    hasSpeedRequirement = contract->Completion.SpeedTargetMs && contract->Completion.BonusRewardFactor > 0;
    if (hasSpeedRequirement) {
      completionPercent = (1 - contract->Completion.BonusRewardFactor) * 100;
      speedEarned = completed && ((contract->Flags & RAIDS_CONTRACT_SPEED_BONUS)
        || (contract->Completion.CompletedTimeMs && contract->Completion.CompletedTimeMs <= contract->Completion.SpeedTargetMs));
    }

    // active previews show full rewards; completed snapshots already contain the payout
    includeBonus = !completed || !hasSpeedRequirement || speedEarned;
  } else if (targetCount) {
    progress = count / (float)targetCount;
  }

  // use two reward rows so amounts stay readable on portrait cards
  float rewardY = window->Height * 0.55 + 4;
  float rewardWidth = width / 2;
  int rewardDifficulty = completed ? contract->CompletedDifficulty : bankGetLocalBank()->ContractPage.Difficulty;
  if (isClear && rewardDifficulty >= 0 && rewardDifficulty < RAIDS_DIFFICULTY_COUNT)
    contractsDrawRewardDifficulty(window, rewardDifficulty, completed);
  else
    contractsDrawText(window, window->Width/2, rewardY - 38, width, 0.55,
      RAIDS_MENU_SECONDARY_COLOR, completed ? "Earned" : "Rewards", TEXT_ALIGN_TOPCENTER);

  contractsDrawReward(window, 8, rewardY, rewardWidth, "Bolts", contract->Reward.Bolts, bonus.Bolts, includeBonus);
  contractsDrawReward(window, 8 + rewardWidth, rewardY, rewardWidth, "Dread Points", contract->Reward.ClassXp, bonus.ClassXp, includeBonus);
  contractsDrawReward(window, 8, rewardY + 34, rewardWidth, "Hero XP", contract->Reward.PlayerXp, bonus.PlayerXp, includeBonus);
  contractsDrawReward(window, 8 + rewardWidth, rewardY + 34, rewardWidth, "Weapon XP", contract->Reward.WeaponXp,
    bonus.WeaponXp, includeBonus);

  // explain the completion reward and optional time target below the reward rows
  if (isClear) {
    if (completed) {
      snprintf(text, sizeof(text), "%s", !hasSpeedRequirement ? "No time requirement"
        : speedEarned ? "Target time met" : "Target time not met");
    } else {
      snprintf(text, sizeof(text), "%.0f%% on completion", completionPercent);
    }

    u32 color = completed && speedEarned ? RAIDS_MENU_HIGHLIGHT_COLOR : RAIDS_MENU_SECONDARY_COLOR;
    contractsDrawText(window, window->Width/2, progressY - 36, width, 0.55, color, text, TEXT_ALIGN_TOPCENTER);
    if (completed) {
      snprintf(text, sizeof(text), "%.0f%% reward earned", speedEarned ? 100 : completionPercent);
    } else if (hasSpeedRequirement) {
      char targetTime[32];
      formatDuration(targetTime, sizeof(targetTime), contract->Completion.SpeedTargetMs / 1000);
      snprintf(text, sizeof(text), "100%% in %s or less", targetTime);
    } else {
      snprintf(text, sizeof(text), "No time limit");
    }
    contractsDrawText(window, window->Width/2, progressY - 24, width, 0.55, color, text, TEXT_ALIGN_TOPCENTER);
  }

  if (expired || readyToClaim)
    contractsDrawText(window, window->Width/2, progressY - 12, width, 0.45, RAIDS_MENU_SECONDARY_COLOR,
      readyToClaim ? "Talk to Clank to collect" : "Talk to Clank to refresh", TEXT_ALIGN_TOPCENTER);

  // the progress bar uses counts for kill/task rules and completion state for raids
  float progressHeight = 16;
  u32 progressColor = readyToClaim ? 0x8060C080 : expired ? RAIDS_MENU_WARNING_COLOR : 0x80FFB060;
  menuDrawProgressBarEx(window, 8, progressY, width, progressHeight, progress,
    expired ? progressColor : RAIDS_MENU_TRACK_COLOR, progressColor);
  if (isClear)
    snprintf(text, sizeof(text), "%s", completed ? "Completed" : "Awaiting completion");
  else
    snprintf(text, sizeof(text), "%u/%u", count, targetCount);
  contractsDrawText(window, window->Width/2, progressY + progressHeight/2, width - 8, 0.65, RAIDS_MENU_TEXT_COLOR, text,
    TEXT_ALIGN_MIDDLECENTER);
}

//--------------------------------------------------------------------------
void contractsDrawHud(float x, float y)
{
  struct RaidsState* state = MapConfig.State;
  if (!state || !isInGame() || gameHasEnded())
    return;
  if (state->MissionType != RAIDS_MISSION_RAID && state->MissionType != RAIDS_MISSION_OPEN_WORLD
      && state->MissionType != RAIDS_MISSION_MINIGAME)
    return;
  if (state->Settings && !(state->Settings->Flags & RAIDS_USER_SETTINGS_CONTRACT_PROGRESS_BARS))
    return;

  RaidsPlayerBank_t* bank = bankGetLocalBank();
  if (!bank || !bankGetHasAccount() || !bankGetHasContracts() || !state->CurrentMapDef)
    return;

  RaidsContractPage_t* page = &bank->ContractPage;
  if (strncmp(page->MapFilename, state->CurrentMapDef->Filename, sizeof(page->MapFilename)) != 0)
    return;
  if (state->MissionType == RAIDS_MISSION_RAID && page->Difficulty != state->DifficultyStars)
    return;

  // keep compact bars just above the tracker
  Window_t window;
  const float padding = 4;
  const float rowHeight = 16;
  const float barHeight = 12;
  windowCreate(&window, x, y, 0, 0,
    100, BANK_MAX_CONTRACTS * rowHeight, TEXT_ALIGN_BOTTOMLEFT);

  int i, row = 0;
  for (i = 0; i < page->Count && i < BANK_MAX_CONTRACTS; ++i) {
    RaidsContract_t* contract = &page->Contracts[i];
    if (!contract->Uid || (contract->Flags & RAIDS_CONTRACT_CLAIMED))
      continue;
    if (contract->Type != RAIDS_CONTRACT_KILL && contract->Type != RAIDS_CONTRACT_CLEAR && contract->Type != RAIDS_CONTRACT_TASK)
      continue;

    // completed offers stay visible only while their reward can be collected
    int readyToClaim = contract->Flags & RAIDS_CONTRACT_CLAIMABLE;
    if (contractsIsContractCompleted(contract) && !readyToClaim)
      continue;

    int expired = (contract->Flags & RAIDS_CONTRACT_EXPIRED) || contractsIsContractExpired(contract);

    char text[64];
    float progress = 0;
    u32 color = 0x80B0B050; // tracker color
    if (readyToClaim) {
      snprintf(text, sizeof(text), "Ready to claim");
      progress = 1;
      color = 0x8060C080;
    } else if (expired) {
      snprintf(text, sizeof(text), "Expired");
      progress = 1;
      color = RAIDS_MENU_WARNING_COLOR;
    } else if (contract->Type == RAIDS_CONTRACT_KILL || contract->Type == RAIDS_CONTRACT_TASK) {
      snprintf(text, sizeof(text), "%.31s", contract->Name);
      u32 targetCount = bankGetContractTargetCount(contract);
      if (targetCount)
        progress = *bankGetContractCountValue(contract) / (float)targetCount;
    } else {
      if (contract->Completion.SpeedTargetMs) {
        char duration[32];
        formatDuration(duration, sizeof(duration), contract->Completion.SpeedTargetMs / 1000);
        snprintf(text, sizeof(text), "Target: %s", duration);
      } else
        snprintf(text, sizeof(text), "No time limit");
    }

    float y = row++ * rowHeight;
    if (progress > 1)
      progress = 1;

    windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 0, y, window.Width, barHeight, RAIDS_MENU_TRACK_COLOR, TEXT_ALIGN_TOPLEFT);
    if (progress > 0)
      windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 0, y, window.Width * progress, barHeight, color, TEXT_ALIGN_TOPLEFT);
    menuDrawFittedText(&window, window.Width/2, y + barHeight/2, window.Width - 2*padding, 0.5,
      RAIDS_MENU_TEXT_COLOR, text, TEXT_ALIGN_MIDDLECENTER);
  }
}

//--------------------------------------------------------------------------
u32 contractsFadeColor(u32 color, float opacity)
{
  return (color & 0x00FFFFFF) | ((u32)((color >> 24) * opacity) << 24);
}

//--------------------------------------------------------------------------
void contractsDrawRewardPopup(void)
{
  if (!MapConfig.State || !isInGame() || gameHasEnded())
    return;

  char* summary = bankGetContractSummary();
  const int duration = 5000;
  const int fade = 300;
  long now = timerGetSystemTime();
  u32 version = bankGetContractSummaryVersion();

  // queue new rewards
  if (version != contractsState.RewardPopupVersion) {
    contractsState.RewardPopupVersion = version;
    contractsState.RewardPopupPending = 1;
  }
  if (!version)
    return;

  // defer new or interrupted notifications until all menus close
  int elapsed = (now - contractsState.RewardPopupStarted) / SYSTEM_TIME_TICKS_PER_MS;
  if (MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE || shouldCloseMenu()) {
    if (elapsed >= 0 && elapsed < duration)
      contractsState.RewardPopupPending = 1;
    return;
  }

  // start the pending notification
  if (contractsState.RewardPopupPending) {
    contractsState.RewardPopupPending = 0;
    contractsState.RewardPopupStarted = now;
    elapsed = 0;
  }
  if (elapsed < 0 || elapsed >= duration)
    return;

  // fade in and out
  float opacity = elapsed < fade
    ? elapsed / (float)fade
    : elapsed > duration - fade
      ? (duration - elapsed) / (float)fade
      : 1;

  char* title = "Your DreadZone Payout";
  const float padding = 6;
  const float rowPadding = 4;
  const float columnGap = 12;
  const float bodyY = 20;
  const float rowHeight = 12;
  const float rowStride = rowHeight + RAIDS_MENU_SHADOW_OFFSET + RAIDS_MENU_LIST_SPACING;
  const float textScale = 0.6;
  char labels[4][32];
  char amounts[4][64];
  float labelWidth = 0;
  float amountWidth = 0;
  int rows = 0;
  char* line = summary;

  // split each reward into label and amount columns
  while (line && rows < 4) {
    int length = 0;
    while (line[length] && line[length] != '\x01')
      ++length;

    int labelLength = 0;
    while (labelLength < length && line[labelLength] != ':')
      ++labelLength;

    int amountOffset = labelLength < length ? labelLength + 1 : length;
    while (amountOffset < length && line[amountOffset] == ' ')
      ++amountOffset;

    snprintf(labels[rows], sizeof(labels[rows]), "%.*s", labelLength, line);
    snprintf(amounts[rows], sizeof(amounts[rows]), "%.*s", length - amountOffset, line + amountOffset);

    // measure the widest label and amount
    float textWidth = gfxGetFontWidth(labels[rows], -1, textScale);
    if (textWidth > labelWidth)
      labelWidth = textWidth;

    textWidth = gfxGetFontWidth(amounts[rows], -1, textScale);
    if (textWidth > amountWidth)
      amountWidth = textWidth;

    ++rows;
    line = line[length] ? line + length + 1 : NULL;
  }

  // size the popup to fit the title and reward rows
  float width = labelWidth + amountWidth + columnGap + 2*(padding + rowPadding) + RAIDS_MENU_SHADOW_OFFSET;
  float titleWidth = gfxGetFontWidth(title, -1, 0.65) + 2*padding;
  if (titleWidth > width)
    width = titleWidth;

  float height = bodyY + rows*rowStride - RAIDS_MENU_LIST_SPACING + padding;

  // draw the frame and title
  // this notification owns no input or menu state
  Window_t window, row;
  windowCreate(&window, SCREEN_WIDTH * 0.5, SCREEN_HEIGHT * 0.2, 0, 0, width, height, TEXT_ALIGN_TOPCENTER);
  windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 2, 2, window.Width, window.Height,
    contractsFadeColor(RAIDS_MENU_SHADOW_COLOR, opacity), TEXT_ALIGN_TOPLEFT);
  windowFill(&window, contractsFadeColor(RAIDS_MENU_BACKGROUND_COLOR, opacity));
  windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 0, 0, window.Width, 16,
    contractsFadeColor(RAIDS_MENU_TITLE_COLOR, opacity), TEXT_ALIGN_TOPLEFT);
  menuDrawFittedText(&window, padding, 3, window.Width - 2*padding, 0.65,
    contractsFadeColor(RAIDS_MENU_TEXT_COLOR, opacity), title, TEXT_ALIGN_TOPLEFT);

  // draw each reward in a shadowed row
  int i;
  for (i = 0; i < rows; ++i) {
    windowCreateFrom(&row, &window, padding, bodyY + i*rowStride,
      window.Width - 2*padding - RAIDS_MENU_SHADOW_OFFSET, rowHeight, TEXT_ALIGN_TOPLEFT);
    windowDrawBox(&row, TEXT_ALIGN_TOPLEFT, RAIDS_MENU_SHADOW_OFFSET, RAIDS_MENU_SHADOW_OFFSET,
      row.Width, row.Height, contractsFadeColor(RAIDS_MENU_SHADOW_COLOR, opacity), TEXT_ALIGN_TOPLEFT);
    windowFill(&row, contractsFadeColor(RAIDS_MENU_OPTION_COLOR, opacity));

    menuDrawFittedText(&row, rowPadding, row.Height/2, row.Width - 2*rowPadding - amountWidth - columnGap,
      textScale, contractsFadeColor(RAIDS_MENU_SECONDARY_COLOR, opacity), labels[i], TEXT_ALIGN_MIDDLELEFT);
    menuDrawFittedText(&row, row.Width - rowPadding, row.Height/2, amountWidth,
      textScale, contractsFadeColor(RAIDS_MENU_TEXT_COLOR, opacity), amounts[i], TEXT_ALIGN_MIDDLERIGHT);
  }

  windowBorder(&window, contractsFadeColor(RAIDS_MENU_BORDER_COLOR, opacity), 1, 1, 1, 1);
}

//--------------------------------------------------------------------------
void contractsFrameTick(void)
{
  if (!MapConfig.State || MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_CONTRACTS)
    return;

  RaidsContractPage_t* page = &bankGetLocalBank()->ContractPage;
  Window_t window, body, card, mapTabs;
  windowCreate(&window, SCREEN_WIDTH/2, SCREEN_HEIGHT/2, 0, 0, 440, 352, TEXT_ALIGN_MIDDLECENTER);
  menuDrawFrame(&window, "DreadZone Contracts", RAIDS_MENU_TITLE_HEIGHT);

  // the hub browses maps; missions always show the loaded map
  int onHub = isOnHubWorld();
  CustomMapDef_t* def = onHub
    ? (contractsState.SelectedMap >= 0 && PATCH_INTEROP && PATCH_INTEROP->GetCustomMapDef
      ? PATCH_INTEROP->GetCustomMapDef(contractsState.SelectedMap) : NULL)
    : MapConfig.State->CurrentMapDef;
  int noMaps = !def;
  int showDifficulty = onHub && def && contractsState.MissionType == RAIDS_MISSION_RAID;
  const float spacing = RAIDS_MENU_SHADOW_OFFSET + RAIDS_MENU_LIST_SPACING + 2;
  const float tabsY = RAIDS_MENU_TITLE_HEIGHT + 4;
  const float tabsHeight = 32;
  float bodyY = tabsY + tabsHeight + spacing;
  float bodyHeight = window.Height - RAIDS_MENU_FOOTER_HEIGHT - 8 - bodyY;

  windowCreateFrom(&mapTabs, &window, 8, tabsY, window.Width - 16, tabsHeight, TEXT_ALIGN_TOPLEFT);
  if (onHub) {
    contractsDrawMapTabs(&mapTabs);
  } else if (def) {
    // missions show only the loaded map without a selectable tab
    menuDrawShadowedBox(&mapTabs, 0, 0, mapTabs.Width - RAIDS_MENU_SHADOW_OFFSET,
      mapTabs.Height - RAIDS_MENU_SHADOW_OFFSET, RAIDS_MENU_OPTION_COLOR);
    menuDrawFittedText(&mapTabs, 8, 4, mapTabs.Width - 16, 0.8, RAIDS_MENU_TEXT_COLOR, def->Name, TEXT_ALIGN_TOPLEFT);
    menuDrawFittedText(&mapTabs, 8, 18, mapTabs.Width - 16, 0.5, RAIDS_MENU_SECONDARY_COLOR,
      levelselectGetMissionTypeName(contractsState.MissionType), TEXT_ALIGN_TOPLEFT);
  }

  // draw a loading state or one card for each board slot
  windowCreateFrom(&body, &window, 8, bodyY, window.Width - 16, bodyHeight, TEXT_ALIGN_TOPLEFT);
  char* bodyStatus = noMaps ? "No maps with contracts"
    : !bankGetHasAccount() || !bankGetHasContracts() ? "Loading contracts..." : NULL;
  if (bodyStatus) {
    menuDrawShadowedBox(&body, 0, body.Height/2 - 14, body.Width - RAIDS_MENU_SHADOW_OFFSET, 28, RAIDS_MENU_OPTION_COLOR);
    menuDrawFittedText(&body, body.Width/2, body.Height/2, body.Width - 16, 0.75,
      RAIDS_MENU_SECONDARY_COLOR, bodyStatus, TEXT_ALIGN_MIDDLECENTER);
  } else {
    float cardWidth = (body.Width - (BANK_MAX_CONTRACTS - 1)*spacing - RAIDS_MENU_SHADOW_OFFSET) / BANK_MAX_CONTRACTS;
    int i;
    for (i = 0; i < BANK_MAX_CONTRACTS; ++i) {
      windowCreateFrom(&card, &body, i*(cardWidth + spacing), 0,
        cardWidth, body.Height - RAIDS_MENU_SHADOW_OFFSET, TEXT_ALIGN_TOPLEFT);
      contractsDrawCard(&card, &page->Contracts[i]);
#if DEBUG
      if (contractsGetRerollContract() == &page->Contracts[i])
        windowBorder(&card, RAIDS_MENU_TEXT_COLOR, 1, 1, 1, 1);
#endif
    }
  }

  // show only the controls available on the current map and build
  Window_t footer;
  windowCreateFrom(&footer, &window, 0, 0, window.Width, RAIDS_MENU_FOOTER_HEIGHT, TEXT_ALIGN_BOTTOMCENTER);
  char text[96];
  char* rerollHint = "";
#if DEBUG
  if (contractsGetRerollContract())
    rerollHint = "\x1D \x1C CONTRACT   \x13 REROLL   ";
#endif
  snprintf(text, sizeof(text), "%s%s%s\x12 CLOSE", onHub && contractsState.MapCount > 1 ? "\x1A \x1B MAP   " : "",
    showDifficulty ? "\x14 \x15 DIFFICULTY   " : "", rerollHint);
  menuDrawFooter(&footer, text);
  menuDrawFrameBorder(&window);
}

//--------------------------------------------------------------------------
void contractsHandleInput(void)
{
  if (padGetButtonDown(0, PAD_TRIANGLE) > 0) {
    uiPlaySound(UI_SOUND_ID_SCREEN_TRANSITION, 0);
    contractsClose();
    return;
  }

  // mission boards are read-only
  if (!isOnHubWorld())
    return;

#if DEBUG
  // select and reroll individual contracts in debug builds
  RaidsContract_t* rerollContract = contractsGetRerollContract();
  if (rerollContract) {
    int contractDirection = padGetButtonDown(0, PAD_UP) > 0 ? -1 : padGetButtonDown(0, PAD_DOWN) > 0 ? 1 : 0;
    if (contractDirection) {
      int count = bankGetLocalBank()->ContractPage.Count;
      contractsState.SelectedContract = (contractsState.SelectedContract + count + contractDirection) % count;
      uiPlaySound(UI_SOUND_ID_NAVIGATE, 0);
      return;
    }

    if (padGetButtonDown(0, PAD_SQUARE) > 0) {
      bankRerollContract(rerollContract);
      return;
    }
  }
#endif

  // browse maps without changing the saved difficulty
  int direction = padGetButtonDown(0, PAD_LEFT) > 0 ? -1
    : padGetButtonDown(0, PAD_RIGHT) > 0 ? 1 : 0;
  if (direction && contractsState.MapCount > 1) {
    int previousMap = contractsState.SelectedMap;
    contractsSelectMap(direction);
    if (previousMap != contractsState.SelectedMap)
      uiPlaySound(UI_SOUND_ID_NAVIGATE, 0);
    return;
  }

  // difficulty changes request a new reward preview for the same map
  if (contractsState.SelectedMap >= 0 && contractsState.MissionType == RAIDS_MISSION_RAID
      && (padGetButtonDown(0, PAD_L1) > 0 || padGetButtonDown(0, PAD_R1) > 0)) {
    contractsState.Difficulty = (contractsState.Difficulty + (padGetButtonDown(0, PAD_L1) > 0 ? 4 : 1)) % 5;
    uiPlaySound(UI_SOUND_ID_CHANGE_OPTION, 0);
    CustomMapDef_t* def = PATCH_INTEROP->GetCustomMapDef(contractsState.SelectedMap);
    if (def) {
      bankSelectContractMap(def->Filename, contractsState.Difficulty, 0);
    }
  }
}

//--------------------------------------------------------------------------
void contractsDialogCondition(struct ControllerConditionCallbackArgs* args)
{
  // 0: waiting, 1: claim, 2: refresh, 3: nothing to do
  int status = 0;
  if (bankGetHasContractStatus() && !bankContractActionPending()) {
    status = bankGetContractClaimableCount() > 0 ? 1 : bankGetContractExpiredCount() > 0 ? 2 : 3;
  }

  args->Result = isOnHubWorld() && status == args->Userdata;
}

//--------------------------------------------------------------------------
void contractsDialogSubmit(struct ControllerTargetCallbackArgs* args)
{
  args->Changed = 0;
  if (args->IsAuthoritative && isOnHubWorld() && bankGetHasContractStatus() && !bankContractActionPending())
    bankProcessContracts();
}

//--------------------------------------------------------------------------
void contractsTick(void)
{
  if (!MapConfig.State)
    return;

  if (shouldCloseMenu()) {
    contractsClose();
    return;
  }

  if (MapConfig.State->MenuOpen == RAIDS_CUSTOM_MENU_CONTRACTS) {
    contractsHandleInput();
    return;
  }

  if (MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE)
    return;

  Player* player = playerGetFromSlot(0);
  if (!player)
    return;

  // open the contract overview
  if (canOpenMenu() && padGetButtonDown(0, PAD_RIGHT) > 0) {
    contractsOpen();
    return;
  }
}

//--------------------------------------------------------------------------
void contractsInit(void)
{
  memset(&contractsState, 0, sizeof(contractsState));
  contractsState.SelectedMap = -1;

  // remember visits even when the contract menu is never opened
  if (MapConfig.State && !isOnHubWorld() && mapContractRulesCount > 0) {
    contractsState.Difficulty = MapConfig.State->DifficultyStars;
    contractsSaveVisitedMap(MapConfig.State->CurrentMapDef);
  }
}

//--------------------------------------------------------------------------
void contractsCleanup(void)
{
  if (contractsState.Maps) {
    free(contractsState.Maps);
    contractsState.Maps = NULL;
  }
}
