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

#include "bank.h"
#include "contracts.h"
#include "game.h"
#include "levelselect.h"
#include "menu.h"
#include "utils.h"
#include "window.h"
#include "common.h"

struct ContractsState
{
  Moby* VendorMoby;
  char VendorText[64];
  int SelectedIndex;
  int FocusMaps;
  int SelectedMap;
  int* Maps;
  int MapCount;
  int MapListOffset;
  int Difficulty;
  int MissionType;
  int PendingOffset;
  u32 RewardPopupVersion;
  long RewardPopupStarted;
  int RewardPopupPending;
} contractsState;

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
int contractsGetMapMissionType(CustomMapDef_t* def)
{
  if (!def || !PATCH_INTEROP || !PATCH_INTEROP->ReadCustomMapExtraData
      || def->ForcedCustomModeId != CUSTOM_MODE_RAIDS || !(def->CustomModeExtraDataMask & (1 << CUSTOM_MODE_RAIDS))) return -1;

  struct {
    int Version;
    int MissionType;
  } header;
  if (PATCH_INTEROP->ReadCustomMapExtraData(def->Filename, &header, sizeof(header), CUSTOM_MODE_RAIDS) != sizeof(header)
      || header.Version != RAIDS_VERSION) return -1;

  return header.MissionType;
}

//--------------------------------------------------------------------------
int contractsMapIsCompatible(int index)
{
  if (!PATCH_INTEROP || !PATCH_INTEROP->GetCustomMapDef) return 0;

  int missionType = contractsGetMapMissionType(PATCH_INTEROP->GetCustomMapDef(index));
  return missionType == RAIDS_MISSION_RAID || missionType == RAIDS_MISSION_OPEN_WORLD;
}

//--------------------------------------------------------------------------
void contractsRefreshMaps(void)
{
  contractsCleanup();
  contractsState.MapCount = 0;
  if (!PATCH_INTEROP || !PATCH_INTEROP->GetCustomMapDefCount || !PATCH_INTEROP->GetCustomMapDef) return;

  int count = PATCH_INTEROP->GetCustomMapDefCount();
  if (count <= 0) return;

  contractsState.Maps = malloc(count * sizeof(*contractsState.Maps));
  if (!contractsState.Maps) return;

  int i;
  for (i = 0; i < count; ++i) {
    if (contractsMapIsCompatible(i)) contractsState.Maps[contractsState.MapCount++] = i;
  }
}

//--------------------------------------------------------------------------
void contractsSaveBoard(CustomMapDef_t* def)
{
  if (!MapConfig.State || !def) return;

  struct RaidsContractsMenuState* saved = &MapConfig.State->ContractsMenu;
  safe_strcpy(saved->MapFilename, def->Filename, sizeof(saved->MapFilename));
  saved->Difficulty = contractsState.Difficulty;
}

//--------------------------------------------------------------------------
void contractsSelectMap(int direction)
{
  if (!isOnHubWorld() || !PATCH_INTEROP || !PATCH_INTEROP->GetCustomMapDef) return;

  CustomMapDef_t* def = NULL;
  int selected = -1;
  int i;
  for (i = 0; i < contractsState.MapCount; ++i) {
    if (contractsState.Maps[i] == contractsState.SelectedMap) selected = i;
  }

  if (contractsState.MapCount) {
    if (selected < 0) selected = direction < 0 ? contractsState.MapCount - 1 : 0;
    else if (direction) {
      selected = (selected + (direction < 0 ? contractsState.MapCount - 1 : 1)) % contractsState.MapCount;
    }
    contractsState.SelectedMap = contractsState.Maps[selected];
    def = PATCH_INTEROP->GetCustomMapDef(contractsState.SelectedMap);
  }

  if (!def) contractsState.SelectedMap = -1;
  contractsState.MissionType = contractsGetMapMissionType(def);
  contractsState.SelectedIndex = 0;
  contractsSaveBoard(def);
  bankSelectContractMap(def ? def->Filename : NULL, contractsState.Difficulty, 0);
}

//--------------------------------------------------------------------------
void contractsOpen(void)
{
  if (!MapConfig.State || shouldCloseMenu() || MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE) return;

  MapConfig.State->MenuOpen = RAIDS_CUSTOM_MENU_CONTRACTS;
  contractsState.FocusMaps = isOnHubWorld();
  contractsState.SelectedIndex = 0;

  if (isOnHubWorld()) {
    contractsRefreshMaps();

    // restore the selected map and difficulty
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

    contractsSelectMap(0);
  } else {
    // follow the loaded map during missions
    contractsState.SelectedMap = -1;
    contractsState.Difficulty = MapConfig.State->DifficultyStars;
    contractsState.MissionType = MapConfig.State->MissionType;
    CustomMapDef_t* def = MapConfig.State->CurrentMapDef;
    contractsSaveBoard(def);
    RaidsContractPage_t* page = &bankGetLocalBank()->ContractPage;
    if (def && (!bankGetHasContracts() || strncmp(page->MapFilename, def->Filename, 64) != 0
        || page->Difficulty != contractsState.Difficulty)) {
      bankSelectContractMap(def->Filename, contractsState.Difficulty, 0);
    }
  }

  padDisableInput();
}

//--------------------------------------------------------------------------
void contractsClose(void)
{
  if (!MapConfig.State || MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_CONTRACTS) return;

  MapConfig.State->MenuOpen = RAIDS_CUSTOM_MENU_NONE;
  contractsCleanup();
  padEnableInput();
}

//--------------------------------------------------------------------------
void contractsDrawMapList(Window_t* window)
{
  menuDrawShadowedBox(window, 4, 4, window->Width - 8 - RAIDS_MENU_SHADOW_OFFSET, 20, RAIDS_MENU_OPTION_COLOR);
  menuDrawFittedText(window, 8, 8, 50, 0.65, RAIDS_MENU_TEXT_COLOR, "Maps", TEXT_ALIGN_TOPLEFT);

  int selected = -1;
  int i;
  for (i = 0; i < contractsState.MapCount; ++i) {
    if (contractsState.Maps[i] == contractsState.SelectedMap) selected = i;
  }

  // keep the selected map visible
  const int listY = 32;
  int visibleRows;
  float rowStride = menuGetListRowStride(window->Height - listY, 26, &visibleRows);
  float lineHeight = rowStride - RAIDS_MENU_LIST_SPACING;
  if (selected < contractsState.MapListOffset) contractsState.MapListOffset = selected;
  if (selected >= contractsState.MapListOffset + visibleRows) contractsState.MapListOffset = selected - visibleRows + 1;
  int maxOffset = contractsState.MapCount - visibleRows;
  if (contractsState.MapListOffset > maxOffset) contractsState.MapListOffset = maxOffset;
  if (contractsState.MapListOffset < 0) contractsState.MapListOffset = 0;

  char text[32];
  snprintf(text, sizeof(text), "%d/%d", selected + 1, contractsState.MapCount);
  menuDrawFittedText(window, window->Width - 8, 8, window->Width - 60, 0.55, RAIDS_MENU_SECONDARY_COLOR, text, TEXT_ALIGN_TOPRIGHT);
  menuDrawListRows(window, 4, listY, window->Width - 8 - RAIDS_MENU_SHADOW_OFFSET,
    lineHeight - RAIDS_MENU_SHADOW_OFFSET, rowStride, visibleRows);

  for (i = contractsState.MapListOffset; i < contractsState.MapCount && i < contractsState.MapListOffset + visibleRows; ++i) {
    CustomMapDef_t* def = PATCH_INTEROP->GetCustomMapDef(contractsState.Maps[i]);
    if (!def) continue;

    Window_t row;
    windowCreateFrom(&row, window, 4, listY + (i - contractsState.MapListOffset)*rowStride, window->Width - 8, lineHeight, TEXT_ALIGN_TOPLEFT);
    float rowWidth = row.Width - RAIDS_MENU_SHADOW_OFFSET;
    float rowHeight = row.Height - RAIDS_MENU_SHADOW_OFFSET;
    if (i == selected) {
      if (contractsState.FocusMaps)
        menuDrawSelection(&row, 0, 0, rowWidth, rowHeight, 1);
      else
        windowDrawBox(&row, TEXT_ALIGN_TOPLEFT, 0, 0, rowWidth, rowHeight, RAIDS_MENU_INACTIVE_SELECTION_COLOR, TEXT_ALIGN_TOPLEFT);
    }
    menuDrawFittedText(&row, 4, 2, row.Width - 8, 0.7, RAIDS_MENU_TEXT_COLOR, def->Name, TEXT_ALIGN_TOPLEFT);
    menuDrawFittedText(&row, 4, 15, row.Width - 8, 0.55, RAIDS_MENU_SECONDARY_COLOR,
      def->Subsort / 10000 == RAIDS_MISSION_RAID ? "Raid" : "Planet", TEXT_ALIGN_TOPLEFT);
  }
}

//--------------------------------------------------------------------------
void contractsDrawText(Window_t* window, float x, float y, float width, float scale, u32 color, char* text, enum TextAlign alignment)
{
  float textWidth = gfxGetFontWidth(text, -1, scale);
  if (textWidth > width) scale *= (width - 1) / textWidth;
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
  if (includeBonus) amount = bonus > (u32)-1 - amount ? (u32)-1 : amount + bonus;
  contractsDrawText(window, x + width/2, rewardY - 14, width - 8, 0.6, 0x80989898, label, TEXT_ALIGN_TOPCENTER);
  snprintf(text, sizeof(text), "%'u", amount);
  contractsDrawText(window, x + width/2, rewardY, width - 8, 0.9, RAIDS_MENU_TEXT_COLOR, text, TEXT_ALIGN_TOPCENTER);
}

//--------------------------------------------------------------------------
void contractsDrawRewardDifficulty(Window_t* window, int difficulty, int completed)
{
  const float starSize = 11;
  const float badgeHeight = 14;
  const float textScale = 0.5;
  char* label = completed ? "Completed at" : "Rewards shown for";
  float textWidth = gfxGetFontWidth(label, -1, textScale);
  float starsWidth = RAIDS_DIFFICULTY_COUNT * (starSize + 2) - 2;
  float badgeWidth = textWidth + starsWidth + 24;
  float badgeX = (window->Width - badgeWidth)/2;
  float badgeY = window->Height/2 - 30;

  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, badgeX, badgeY, badgeWidth, badgeHeight,
    RAIDS_MENU_TRACK_COLOR, TEXT_ALIGN_TOPLEFT);
  contractsDrawText(window, badgeX + 8, badgeY + badgeHeight/2, textWidth, textScale,
    RAIDS_MENU_TEXT_COLOR, label, TEXT_ALIGN_MIDDLELEFT);
  contractsDrawStars(window, badgeX + textWidth + 16, badgeY + (badgeHeight - starSize)/2, starSize, difficulty);
}

//--------------------------------------------------------------------------
void contractsDrawCard(Window_t* window, RaidsContract_t* contract, int index)
{
  char text[96];
  float width = window->Width - 16;
  float progressY = window->Height - 22;
  menuDrawShadowedBox(window, 0, 0, window->Width, window->Height, RAIDS_MENU_OPTION_COLOR);
  if (index == contractsState.SelectedIndex && !contractsState.FocusMaps)
    menuDrawSelection(window, 0, 0, window->Width, window->Height, 1);
  else {
    if (index == contractsState.SelectedIndex)
      windowFill(window, RAIDS_MENU_INACTIVE_SELECTION_COLOR);
    windowBorder(window, contractsIsContractExpired(contract) ? RAIDS_MENU_WARNING_COLOR : RAIDS_MENU_TRACK_COLOR, 1, 1, 1, 1);
  }

  if (!contract->Uid) {
    menuDrawFittedText(window, window->Width/2, window->Height/2, width, 0.65, RAIDS_MENU_SECONDARY_COLOR, "No contract", TEXT_ALIGN_MIDDLECENTER);
    return;
  }

  int completed = contractsIsContractCompleted(contract);
  int isClear = contract->Type == RAIDS_CONTRACT_CLEAR;
  int awaitingConfirmation = contract->Type == RAIDS_CONTRACT_KILL && contract->Kill.RequiredKills
    && contract->Kill.Kills >= contract->Kill.RequiredKills && !completed && !contractsIsContractExpired(contract);
  char* status = (contract->Flags & RAIDS_CONTRACT_CLAIMED) ? "Claimed"
    : (contract->Flags & RAIDS_CONTRACT_CLAIMABLE) ? "Ready to claim"
    : completed ? "Completed before joining" : contractsIsContractExpired(contract) ? "Expired"
    : awaitingConfirmation ? "Awaiting confirmation" : "ACTIVE";
  int active = !completed && !contractsIsContractExpired(contract) && !awaitingConfirmation
    && !(contract->Flags & (RAIDS_CONTRACT_CLAIMED | RAIDS_CONTRACT_CLAIMABLE));
  int readyToClaim = (contract->Flags & RAIDS_CONTRACT_CLAIMABLE) && !(contract->Flags & RAIDS_CONTRACT_CLAIMED);
  float statusWidth = gfxGetFontWidth(status, -1, 0.75) + 12;
  if (statusWidth > window->Width * 0.45) statusWidth = window->Width * 0.45;

  char statusTime[32];
  char* timeLabel = NULL;
  float timeWidth = 0;
  if (completed && isClear && contract->Completion.CompletedTimeMs) {
    timeLabel = "Clear time";
    formatDuration(statusTime, sizeof(statusTime), contract->Completion.CompletedTimeMs / 1000);
  } else if (!completed && !awaitingConfirmation && !contractsIsContractExpired(contract)) {
    timeLabel = "Expires in";
    formatDuration(statusTime, sizeof(statusTime), contract->RemainingSeconds);
  }

  if (timeLabel) {
    timeWidth = gfxGetFontWidth(timeLabel, -1, 0.5);
    float durationWidth = gfxGetFontWidth(statusTime, -1, 0.5);
    if (durationWidth > timeWidth) timeWidth = durationWidth;
    timeWidth += 8;
  }

  // keep the objective and status together in the header
  int showAnyDifficulty = isClear && !bankContractsIsPendingPage();
  if (isClear)
    snprintf(text, sizeof(text), "%s", showAnyDifficulty ? "Complete Raid (Any " : contract->Name);
  else
    snprintf(text, sizeof(text), "Kill %u %s", contract->Kill.RequiredKills, contract->Name);

  float titleWidth = gfxGetFontWidth(text, -1, 0.65);
  if (showAnyDifficulty) titleWidth += 10 + gfxGetFontWidth(")", -1, 0.65);
  float typeWidth = titleWidth + 8;
  float maxTypeWidth = window->Width - statusWidth - timeWidth - 20;
  if (typeWidth > maxTypeWidth) typeWidth = maxTypeWidth;
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, 1, 1, window->Width - 2, 23, 0x78202020, TEXT_ALIGN_TOPLEFT);

  if (showAnyDifficulty) {
    // fit the title and inline star together
    float scale = titleWidth > typeWidth - 8 ? (typeWidth - 9) / titleWidth : 1;
    float textWidth = gfxGetFontWidth(text, -1, 0.65 * scale);
    float starSize = 8 * scale;
    windowDrawText(window, TEXT_ALIGN_TOPLEFT, 8, 6, 0.65 * scale, RAIDS_MENU_TEXT_COLOR, text, -1, TEXT_ALIGN_TOPLEFT);
    gfxSetupGifPaging(0);
    windowDrawSprite(window, TEXT_ALIGN_TOPLEFT, 8 + textWidth, 6 + (9 - starSize)/2, starSize, starSize,
      LEVELSELECT_STAR_SPRITE_ID, 0x8000C0C0, TEXT_ALIGN_TOPLEFT);
    gfxDoGifPaging();
    windowDrawText(window, TEXT_ALIGN_TOPLEFT, 8 + textWidth + 10 * scale, 6, 0.65 * scale,
      RAIDS_MENU_TEXT_COLOR, ")", -1, TEXT_ALIGN_TOPLEFT);
  } else {
    contractsDrawText(window, 8, 6, typeWidth - 8, 0.65, RAIDS_MENU_TEXT_COLOR, text, TEXT_ALIGN_TOPLEFT);
  }

  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, window->Width - statusWidth - 4, 3, statusWidth, 19,
    readyToClaim ? 0x60203810 : active ? 0x60382010 : RAIDS_MENU_TRACK_COLOR, TEXT_ALIGN_TOPLEFT);
  contractsDrawText(window, window->Width - 10, 5, statusWidth - 12, 0.75,
    readyToClaim ? 0x8060E080 : active ? 0x80FFB060 : RAIDS_MENU_SECONDARY_COLOR, status, TEXT_ALIGN_TOPRIGHT);

  if (timeWidth > 0) {
    float timeX = window->Width - statusWidth - 12;
    contractsDrawText(window, timeX, 4, timeWidth - 8, 0.5, RAIDS_MENU_SECONDARY_COLOR, timeLabel, TEXT_ALIGN_TOPRIGHT);
    contractsDrawText(window, timeX, 14, timeWidth - 8, 0.5, RAIDS_MENU_SECONDARY_COLOR, statusTime, TEXT_ALIGN_TOPRIGHT);
  }

  float progress = completed ? 1 : 0;
  int includeBonus = 0;
  float completionPercent = 100;
  int speedEarned = 0;
  RaidsContractReward_t bonus = {};

  if (isClear) {
    bonus = contract->Completion.SpeedBonus;
    int hasSpeedRequirement = contract->Completion.SpeedTargetMs && contract->Completion.BonusRewardFactor > 0;
    if (hasSpeedRequirement) {
      completionPercent = (1 - contract->Completion.BonusRewardFactor) * 100;
      char targetTime[32];
      formatDuration(targetTime, sizeof(targetTime), contract->Completion.SpeedTargetMs / 1000);
      snprintf(text, sizeof(text), "%.0f%% on completion / 100%% in %s or less", completionPercent, targetTime);
      speedEarned = completed && ((contract->Flags & RAIDS_CONTRACT_SPEED_BONUS)
        || (contract->Completion.CompletedTimeMs && contract->Completion.CompletedTimeMs <= contract->Completion.SpeedTargetMs));
    } else
      snprintf(text, sizeof(text), "100%% on completion / No time limit");

    // active previews show full rewards; completed snapshots already contain the payout
    includeBonus = !completed || !hasSpeedRequirement || speedEarned;
  } else {
    if (contract->Kill.RequiredKills) progress = contract->Kill.Kills/(float)contract->Kill.RequiredKills;
  }

  // show the full offer while active and the actual payout after completion
  float rewardX = 8;
  float rewardY = window->Height/2 + (isClear ? 6 : 0);
  float rewardWidth = (window->Width - rewardX - 8) / 4;
  int rewardDifficulty = completed ? contract->CompletedDifficulty : bankGetLocalBank()->ContractPage.Difficulty;
  if (isClear && rewardDifficulty >= 0 && rewardDifficulty < RAIDS_DIFFICULTY_COUNT)
    contractsDrawRewardDifficulty(window, rewardDifficulty, completed);
  else if (completed)
    contractsDrawText(window, window->Width/2, window->Height/2 - 24, width, 0.5,
      RAIDS_MENU_SECONDARY_COLOR, "Earned", TEXT_ALIGN_TOPCENTER);

  contractsDrawReward(window, rewardX, rewardY, rewardWidth, "Bolts", contract->Reward.Bolts, bonus.Bolts, includeBonus);
  contractsDrawReward(window, rewardX + rewardWidth, rewardY, rewardWidth, "Hero XP", contract->Reward.PlayerXp, bonus.PlayerXp, includeBonus);
  contractsDrawReward(window, rewardX + 2*rewardWidth, rewardY, rewardWidth, "Weapon XP", contract->Reward.WeaponXp, bonus.WeaponXp, includeBonus);
  contractsDrawReward(window, rewardX + 3*rewardWidth, rewardY, rewardWidth, "Dread Points", contract->Reward.ClassXp, bonus.ClassXp, includeBonus);

  if (isClear) {
    if (completed) {
      if (completionPercent >= 100)
        snprintf(text, sizeof(text), "100%% reward earned (no time requirement)");
      else if (speedEarned)
        snprintf(text, sizeof(text), "Target time met, 100%% reward earned");
      else
        snprintf(text, sizeof(text), "Target time not met, %.0f%% reward earned", completionPercent);
    }

    contractsDrawText(window, window->Width/2, progressY - 11, width, 0.6, completed && speedEarned ? RAIDS_MENU_HIGHLIGHT_COLOR : RAIDS_MENU_SECONDARY_COLOR,
      text, TEXT_ALIGN_TOPCENTER);
  }

  if (contractsIsContractExpired(contract) || readyToClaim)
    contractsDrawText(window, window->Width - 8, 23, width, 0.45, RAIDS_MENU_SECONDARY_COLOR,
      readyToClaim ? "Talk to Clank to collect" : "Talk to Clank to refresh", TEXT_ALIGN_TOPRIGHT);

  // leave enough room for centered progress text
  float progressHeight = 18;
  int expired = contractsIsContractExpired(contract);
  u32 progressColor = readyToClaim ? 0x8060C080 : expired ? RAIDS_MENU_WARNING_COLOR : RAIDS_MENU_PROGRESS_COLOR;
  menuDrawProgressBarEx(window, 8, progressY, width, progressHeight, progress,
    expired ? progressColor : RAIDS_MENU_TRACK_COLOR, progressColor);

  if (isClear)
    snprintf(text, sizeof(text), "%s", completed ? "Completed" : "Awaiting completion");
  else
    snprintf(text, sizeof(text), "%u/%u", contract->Kill.Kills, contract->Kill.RequiredKills);
  contractsDrawText(window, window->Width/2, progressY + progressHeight/2, width - 8, 0.65, RAIDS_MENU_TEXT_COLOR, text, TEXT_ALIGN_MIDDLECENTER);
}

//--------------------------------------------------------------------------
void contractsDrawHud(float x, float y)
{
  struct RaidsState* state = MapConfig.State;
  if (!state || !isInGame() || gameHasEnded()) return;
  if (state->MissionType != RAIDS_MISSION_RAID && state->MissionType != RAIDS_MISSION_OPEN_WORLD) return;
  if (state->Settings && !(state->Settings->Flags & RAIDS_USER_SETTINGS_CONTRACT_PROGRESS_BARS)) return;

  RaidsPlayerBank_t* bank = bankGetLocalBank();
  if (!bank || !bankGetHasAccount() || !bankGetHasContracts() || !state->CurrentMapDef) return;

  RaidsContractPage_t* page = &bank->ContractPage;
  if (strncmp(page->MapFilename, state->CurrentMapDef->Filename, sizeof(page->MapFilename)) != 0) return;
  if (state->MissionType == RAIDS_MISSION_RAID && page->Difficulty != state->DifficultyStars) return;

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
    if (!contract->Uid || (contract->Flags & RAIDS_CONTRACT_CLAIMED)) continue;
    if (contract->Type != RAIDS_CONTRACT_KILL && contract->Type != RAIDS_CONTRACT_CLEAR) continue;
    int readyToClaim = contract->Flags & RAIDS_CONTRACT_CLAIMABLE;
    if (contractsIsContractCompleted(contract) && !readyToClaim) continue;
    int expired = (contract->Flags & RAIDS_CONTRACT_EXPIRED) || contractsIsContractExpired(contract);

    char text[64];
    float progress = 0;
    u32 color = 0x80B0B050; // preserve the gameplay tracker color
    if (readyToClaim) {
      snprintf(text, sizeof(text), "Ready to claim");
      progress = 1;
      color = 0x8060C080;
    } else if (expired) {
      snprintf(text, sizeof(text), "Expired");
      progress = 1;
      color = RAIDS_MENU_WARNING_COLOR;
    } else if (contract->Type == RAIDS_CONTRACT_KILL) {
      snprintf(text, sizeof(text), "%.31s", contract->Name);
      if (contract->Kill.RequiredKills) progress = contract->Kill.Kills / (float)contract->Kill.RequiredKills;
    } else {
      if (contract->Completion.SpeedTargetMs) {
        char duration[32];
        formatDuration(duration, sizeof(duration), contract->Completion.SpeedTargetMs / 1000);
        snprintf(text, sizeof(text), "Target: %s", duration);
      } else
        snprintf(text, sizeof(text), "No time limit");
    }

    float y = row++ * rowHeight;
    if (progress > 1) progress = 1;
    windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 0, y, window.Width, barHeight, RAIDS_MENU_TRACK_COLOR, TEXT_ALIGN_TOPLEFT);
    if (progress > 0)
      windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 0, y, window.Width * progress, barHeight, color, TEXT_ALIGN_TOPLEFT);
    menuDrawFittedText(&window, window.Width/2, y + barHeight/2, window.Width - 2*padding, 0.5,
      RAIDS_MENU_TEXT_COLOR, text, TEXT_ALIGN_MIDDLECENTER);
  }
}

//--------------------------------------------------------------------------
void contractsFrameTick(void)
{
  if (!MapConfig.State || MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_CONTRACTS) return;

  RaidsContractPage_t* page = &bankGetLocalBank()->ContractPage;
  Window_t window, body, card, mapList;
  windowCreate(&window, SCREEN_WIDTH/2, SCREEN_HEIGHT/2, 0, 0, 480, SCREEN_HEIGHT - 8, TEXT_ALIGN_MIDDLECENTER);

  // draw the title and unclaimed reward count
  int pending = bankContractsIsPendingPage();
  char text[128];
  snprintf(text, sizeof(text), "DreadZone Contracts");
  if (pending && bankGetHasContracts()) {
    int pages = (page->PendingCount + 2)/3;
    if (pages > 1)
      snprintf(text, sizeof(text), "Unclaimed Rewards (%u) - Page %d/%d",
        page->PendingCount, contractsState.PendingOffset/3 + 1, pages);
    else
      snprintf(text, sizeof(text), "Unclaimed Rewards (%u)", page->PendingCount);
  } else if (pending)
    snprintf(text, sizeof(text), "Unclaimed Rewards");

  menuDrawFrame(&window, text, RAIDS_MENU_TITLE_HEIGHT);

  int showMapList = isOnHubWorld() && !pending;
  int noMaps = showMapList && contractsState.SelectedMap < 0;
  CustomMapDef_t* def = showMapList
    ? (contractsState.SelectedMap >= 0 && PATCH_INTEROP && PATCH_INTEROP->GetCustomMapDef
      ? PATCH_INTEROP->GetCustomMapDef(contractsState.SelectedMap) : NULL)
    : pending ? NULL : MapConfig.State->CurrentMapDef;
  int showDifficulty = def && contractsState.MissionType == RAIDS_MISSION_RAID;
  float bodyX = 8;
  float bodyY = RAIDS_MENU_TITLE_HEIGHT + 4;
  float bodyHeight = window.Height - RAIDS_MENU_FOOTER_HEIGHT - 8 - bodyY;

  // draw the map list beside the selected board
  if (showMapList) {
    windowCreateFrom(&mapList, &window, 8, bodyY, 120, bodyHeight, TEXT_ALIGN_TOPLEFT);
    contractsDrawMapList(&mapList);
    bodyX = 136;
  }

  windowCreateFrom(&body, &window, bodyX, bodyY, 472 - bodyX, bodyHeight, TEXT_ALIGN_TOPLEFT);
  char* bodyStatus = noMaps ? "No compatible maps"
    : !bankGetHasAccount() || !bankGetHasContracts() ? "Loading contracts..."
    : pending && !page->Count ? "No unclaimed rewards on this page" : NULL;
  if (bodyStatus) {
    menuDrawShadowedBox(&body, 0, body.Height/2 - 14, body.Width, 28, RAIDS_MENU_OPTION_COLOR);
    menuDrawFittedText(&body, body.Width/2, body.Height/2, body.Width - 16, 0.75,
      RAIDS_MENU_SECONDARY_COLOR, bodyStatus, TEXT_ALIGN_MIDDLECENTER);
  } else {
    const float rowSpacing = RAIDS_MENU_SHADOW_OFFSET + RAIDS_MENU_LIST_SPACING;
    float rowHeight = (body.Height - (BANK_MAX_CONTRACTS - 1)*rowSpacing) / BANK_MAX_CONTRACTS;
    int i;
    for (i = 0; i < BANK_MAX_CONTRACTS; ++i) {
      windowCreateFrom(&card, &body, 0, i*(rowHeight + rowSpacing), body.Width, rowHeight, TEXT_ALIGN_TOPLEFT);
      contractsDrawCard(&card, &page->Contracts[i], i);
    }
  }

  if (showMapList)
    menuDrawPanelDivider(&window, bodyX - RAIDS_MENU_PADDING, bodyY, bodyHeight - 4);

  // draw available actions
  Window_t footer;
  windowCreateFrom(&footer, &window, 0, 0, 480, RAIDS_MENU_FOOTER_HEIGHT, TEXT_ALIGN_BOTTOMCENTER);
  snprintf(text, sizeof(text), "%s", pending ? "\x1D \x1C CONTRACT   \x14 \x15 PAGE   " : noMaps ? "" : showMapList
    ? (contractsState.FocusMaps ? "\x1D \x1C MAP   \x1A \x1B SWITCH PANEL   "
      : "\x1D \x1C CONTRACT   \x1A \x1B SWITCH PANEL   ")
    : "\x1D \x1C CONTRACT   ");

  if (isOnHubWorld() && !pending) strcat(text, "\x11 REWARDS   ");
  strcat(text, pending ? "\x12 MAPS" : "\x12 CLOSE");

  // reserve space for raid difficulty controls
  char* difficultyButtons = "\x14 \x15 DIFFICULTY";
  float buttonsWidth = showDifficulty && showMapList
    ? gfxGetFontWidth(difficultyButtons, -1, RAIDS_MENU_FOOTER_TEXT_SCALE) : 0;
  float difficultyWidth = buttonsWidth > 0 ? buttonsWidth + 16 : 0;
  Window_t footerControls;
  windowCreateFrom(&footerControls, &footer, 0, 0, footer.Width - difficultyWidth, footer.Height, TEXT_ALIGN_TOPLEFT);
  menuDrawFooter(&footerControls, text);

  if (buttonsWidth > 0) {
    menuDrawShadowedBox(&footer, footer.Width - difficultyWidth + 4, 1, difficultyWidth - 8, footer.Height - 3, RAIDS_MENU_FOOTER_COLOR);
    contractsDrawText(&footer, footer.Width - 8, footer.Height/2, buttonsWidth,
      RAIDS_MENU_FOOTER_TEXT_SCALE, RAIDS_MENU_TEXT_COLOR, difficultyButtons, TEXT_ALIGN_MIDDLERIGHT);
  }
  menuDrawFrameBorder(&window);
}

//--------------------------------------------------------------------------
void contractsHandleInput(void)
{
  RaidsContractPage_t* page = &bankGetLocalBank()->ContractPage;
  int onHub = isOnHubWorld();
  int pending = bankContractsIsPendingPage();

  // switch between maps and saved rewards
  if (onHub && (padGetButtonDown(0, PAD_CIRCLE) > 0
      || (pending && padGetButtonDown(0, PAD_TRIANGLE) > 0))) {
    contractsState.SelectedIndex = 0;
    contractsState.PendingOffset = 0;
    contractsState.FocusMaps = pending;
    if (pending) contractsSelectMap(0);
    else bankSelectPendingContracts(0);
    return;
  }

  if (padGetButtonDown(0, PAD_TRIANGLE) > 0) {
    contractsClose();
    return;
  }

  if (onHub && !pending && padGetButtonDown(0, PAD_LEFT) > 0) {
    contractsState.FocusMaps = 1;
    return;
  }

  if (onHub && !pending && padGetButtonDown(0, PAD_RIGHT) > 0) {
    contractsState.FocusMaps = 0;
    return;
  }

  int direction = padGetButtonDown(0, PAD_UP) > 0 ? -1 : padGetButtonDown(0, PAD_DOWN) > 0 ? 1 : 0;
  if (direction) {
    if (onHub && contractsState.FocusMaps) contractsSelectMap(direction);
    else contractsState.SelectedIndex = (contractsState.SelectedIndex + (direction < 0 ? 2 : 1)) % 3;
    return;
  }

  if (!onHub) return;

  // keep the reward page in range after party collection
  if (pending && bankGetHasContracts() && contractsState.PendingOffset > 0
      && contractsState.PendingOffset >= page->PendingCount) {
    contractsState.PendingOffset = page->PendingCount ? ((page->PendingCount - 1) / 3) * 3 : 0;
    contractsState.SelectedIndex = 0;
    bankSelectPendingContracts(contractsState.PendingOffset);
    return;
  }

  if (pending && bankGetHasContracts() && (padGetButtonDown(0, PAD_L1) > 0 || padGetButtonDown(0, PAD_R1) > 0)) {
    int offset = contractsState.PendingOffset + (padGetButtonDown(0, PAD_L1) > 0 ? -3 : 3);
    if (offset >= 0 && (offset < page->PendingCount || offset == 0)) {
      contractsState.PendingOffset = offset;
      contractsState.SelectedIndex = 0;
      bankSelectPendingContracts(offset);
    }
    return;
  }

  if (!pending && contractsState.SelectedMap >= 0 && contractsState.MissionType == RAIDS_MISSION_RAID
      && (padGetButtonDown(0, PAD_L1) > 0 || padGetButtonDown(0, PAD_R1) > 0)) {
    contractsState.Difficulty = (contractsState.Difficulty + (padGetButtonDown(0, PAD_L1) > 0 ? 4 : 1)) % 5;
    CustomMapDef_t* def = PATCH_INTEROP->GetCustomMapDef(contractsState.SelectedMap);
    if (def) {
      contractsSaveBoard(def);
      bankSelectContractMap(def->Filename, contractsState.Difficulty, 0);
    }
  }
}

//--------------------------------------------------------------------------
int contractsPlayerIsLookingAtVendor(Player* player, float radius, float radians)
{
  if (!contractsState.VendorMoby) return 0;

  float distance = vector_distance(player->PlayerPosition, contractsState.VendorMoby->Position);
  if (distance > radius) return 0;

  VECTOR playerToVendor;
  vector_subtract(playerToVendor, contractsState.VendorMoby->Position, player->PlayerPosition);
  float playerToVendorLen = vector_length(playerToVendor);
  float playerToVendorYaw = atan2f(playerToVendor[1] / playerToVendorLen, playerToVendor[0] / playerToVendorLen);
  float yaw = fabsf(clampAngle(playerToVendorYaw - player->PlayerYaw));
  if (yaw > radians) return 0;

  return 1;
}

//--------------------------------------------------------------------------
void contractsTick(void)
{
  if (!MapConfig.State) return;

  if (shouldCloseMenu()) {
    contractsClose();
    return;
  }

  if (MapConfig.State->MenuOpen == RAIDS_CUSTOM_MENU_CONTRACTS) {
    contractsHandleInput();
    return;
  }

  if (MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE) return;

  Player* player = playerGetFromSlot(0);
  if (!player) return;

  // open the contract overview
  if (padGetButtonDown(0, PAD_RIGHT) > 0) {
    contractsOpen();
    return;
  }

#if CONTRACTS_VENDOR_MOBY_OCLASS
  // collect all rewards and refresh expired offers at clank
  if (isOnHubWorld() && contractsPlayerIsLookingAtVendor(player, 5, 60 * MATH_DEG2RAD)) {
    if (!bankGetHasContractStatus() || bankContractActionPending()) return;

    int claimable = bankGetContractClaimableCount() > 0;
    int expired = bankGetContractExpiredCount() > 0;
    snprintf(contractsState.VendorText, sizeof(contractsState.VendorText), "%s",
      claimable ? "\x12 Claim completed contracts" : expired ? "\x12 Refresh expired contracts"
        : "Complete some contracts and come back");
    uiShowPopup(0, contractsState.VendorText);
    if ((claimable || expired) && padGetButtonDown(0, PAD_TRIANGLE) > 0 && bankProcessContracts()) {
      hudHidePopup();
    }
  }
#endif
}

//--------------------------------------------------------------------------
u32 contractsFadeColor(u32 color, float opacity)
{
  return (color & 0x00FFFFFF) | ((u32)((color >> 24) * opacity) << 24);
}

//--------------------------------------------------------------------------
void contractsDrawRewardPopup(void)
{
  if (!MapConfig.State || !isInGame() || gameHasEnded()) return;

  char* summary = bankGetContractSummary();
  const int duration = 5000;
  const int fade = 300;
  long now = timerGetSystemTime();
  u32 version = bankGetContractSummaryVersion();
  if (version != contractsState.RewardPopupVersion) {
    contractsState.RewardPopupVersion = version;
    contractsState.RewardPopupPending = 1;
  }
  if (!version) return;

  int elapsed = (now - contractsState.RewardPopupStarted) / SYSTEM_TIME_TICKS_PER_MS;
  // defer new or interrupted notifications until all menus close
  if (MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE || shouldCloseMenu()) {
    if (elapsed >= 0 && elapsed < duration) contractsState.RewardPopupPending = 1;
    return;
  }
  if (contractsState.RewardPopupPending) {
    contractsState.RewardPopupPending = 0;
    contractsState.RewardPopupStarted = now;
    elapsed = 0;
  }
  if (elapsed < 0 || elapsed >= duration) return;
  float opacity = elapsed < fade ? elapsed / (float)fade
    : elapsed > duration - fade ? (duration - elapsed) / (float)fade : 1;

  // measure separate label and amount columns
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
  while (line && rows < 4) {
    int length = 0;
    while (line[length] && line[length] != '\x01') ++length;
    int labelLength = 0;
    while (labelLength < length && line[labelLength] != ':') ++labelLength;
    int amountOffset = labelLength < length ? labelLength + 1 : length;
    while (amountOffset < length && line[amountOffset] == ' ') ++amountOffset;
    snprintf(labels[rows], sizeof(labels[rows]), "%.*s", labelLength, line);
    snprintf(amounts[rows], sizeof(amounts[rows]), "%.*s", length - amountOffset, line + amountOffset);
    float textWidth = gfxGetFontWidth(labels[rows], -1, textScale);
    if (textWidth > labelWidth) labelWidth = textWidth;
    textWidth = gfxGetFontWidth(amounts[rows], -1, textScale);
    if (textWidth > amountWidth) amountWidth = textWidth;
    ++rows;
    line = line[length] ? line + length + 1 : NULL;
  }
  float width = labelWidth + amountWidth + columnGap + 2*(padding + rowPadding) + RAIDS_MENU_SHADOW_OFFSET;
  float titleWidth = gfxGetFontWidth(title, -1, 0.65) + 2*padding;
  if (titleWidth > width) width = titleWidth;
  float height = bodyY + rows*rowStride - RAIDS_MENU_LIST_SPACING + padding;

  // this notification owns no input or menu state
  Window_t window, row;
  windowCreate(&window, SCREEN_WIDTH - 12, 12, 0, 0, width, height, TEXT_ALIGN_TOPRIGHT);
  windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 2, 2, window.Width, window.Height,
    contractsFadeColor(RAIDS_MENU_SHADOW_COLOR, opacity), TEXT_ALIGN_TOPLEFT);
  windowFill(&window, contractsFadeColor(RAIDS_MENU_BACKGROUND_COLOR, opacity));
  windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 0, 0, window.Width, 16,
    contractsFadeColor(RAIDS_MENU_TITLE_COLOR, opacity), TEXT_ALIGN_TOPLEFT);
  menuDrawFittedText(&window, padding, 3, window.Width - 2*padding, 0.65,
    contractsFadeColor(RAIDS_MENU_TEXT_COLOR, opacity), title, TEXT_ALIGN_TOPLEFT);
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
void contractsInit(void)
{
  memset(&contractsState, 0, sizeof(contractsState));
  contractsState.SelectedMap = -1;

#if CONTRACTS_VENDOR_MOBY_OCLASS
  contractsState.VendorMoby = mobyFindNextByOClass(mobyListGetStart(), CONTRACTS_VENDOR_MOBY_OCLASS);
#endif
}

//--------------------------------------------------------------------------
void contractsCleanup(void)
{
  if (contractsState.Maps) {
    free(contractsState.Maps);
    contractsState.Maps = NULL;
  }
}
