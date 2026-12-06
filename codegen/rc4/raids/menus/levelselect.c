#include <libdl/string.h>
#include <libdl/stdio.h>
#include <libdl/game.h>
#include <libdl/collision.h>
#include <libdl/stdlib.h>
#include <libdl/color.h>
#include <libdl/moby.h>
#include <libdl/sound.h>
#include <libdl/pad.h>
#include <libdl/random.h>
#include <libdl/utils.h>
#include <libdl/net.h>
#include <libdl/ui.h>
#include <libdl/graphics.h>
#include "menus/levelselect.h"
#include "stats.h"
#include "game.h"
#include "utils.h"
#include "window.h"
#include "menus/menu.h"
#include "common.h"

#ifndef RAIDS_VERSION
#define RAIDS_VERSION (0)
#endif

extern struct RaidsState State;

u8* levelselectCompatibleMaps = NULL;
int levelselectMapCount = 0;

LevelselectDrawState_t levelselectDrawState = {
  .SelectedIdx = 0,
  .SelectedDifficulty = 0,
  .NumPlanets = 0,
  .InputCooldownTicks = 10
};

char* levelselectMissionTypes[] = {
  [RAIDS_MISSION_HUB] "Hub",
  [RAIDS_MISSION_OPEN_WORLD] "Planet",
  [RAIDS_MISSION_RAID] "Raid",
  [RAIDS_MISSION_MINIGAME] "Minigame",
};

//--------------------------------------------------------------------------
void levelselectRefreshMaps(void)
{
  if (levelselectCompatibleMaps) free(levelselectCompatibleMaps);
  levelselectCompatibleMaps = NULL;
  levelselectMapCount = 0;
  levelselectDrawState.SelectedMapDef = NULL;
  levelselectDrawState.SelectedMapFilename[0] = 0;
  levelselectDrawState.NumPlanets = 0;
  levelselectDrawState.MapStats.Invalid = 1;
  levelselectDrawState.SelectedMapExtraData.StatsCount = 0;
  levelselectDrawState.ShowStatsDialog = 0;
  statsCancelMapValues();

  if (!PATCH_INTEROP || !PATCH_INTEROP->GetCustomMapDefCount || !PATCH_INTEROP->GetCustomMapDef || !PATCH_INTEROP->ReadCustomMapExtraData) return;

  int count = PATCH_INTEROP->GetCustomMapDefCount();
  if (count <= 0) return;
  levelselectCompatibleMaps = malloc(count);
  if (!levelselectCompatibleMaps) return;
  levelselectMapCount = count;

  int i;
  for (i = 0; i < count; ++i) {
    CustomMapDef_t* def = PATCH_INTEROP->GetCustomMapDef(i);
    int version = 0;
    levelselectCompatibleMaps[i] = def && def->ForcedCustomModeId == CUSTOM_MODE_RAIDS
      && (def->CustomModeExtraDataMask & (1 << CUSTOM_MODE_RAIDS))
      && PATCH_INTEROP->ReadCustomMapExtraData(def->Filename, &version, sizeof(version), CUSTOM_MODE_RAIDS) == sizeof(version)
      && version == RAIDS_VERSION;
    levelselectDrawState.NumPlanets += levelselectCompatibleMaps[i];
  }
  if (levelselectDrawState.SelectedIdx >= levelselectDrawState.NumPlanets) levelselectDrawState.SelectedIdx = 0;
}

//--------------------------------------------------------------------------
void levelselectOpen(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;
  if (shouldCloseMenu()) return;
  if (!PATCH_INTEROP) return;
  if (state->MenuOpen != RAIDS_CUSTOM_MENU_NONE) return;

  state->MenuOpen = RAIDS_CUSTOM_MENU_LEVELSELECT;
  levelselectRefreshMaps();
  padDisableInput();
  uiPlaySound(UI_SOUND_ID_OPEN_MENU, 0);
}

//--------------------------------------------------------------------------
void levelselectClose(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;
  if (state->MenuOpen != RAIDS_CUSTOM_MENU_LEVELSELECT) return;

  state->MenuOpen = RAIDS_CUSTOM_MENU_NONE;
  levelselectDrawState.ShowStatsDialog = 0;
  statsCancelMapValues();
  if (levelselectCompatibleMaps) free(levelselectCompatibleMaps);
  levelselectCompatibleMaps = NULL;
  levelselectMapCount = 0;
  restoreInputAfterMenu();
}

//--------------------------------------------------------------------------
char* levelselectGetVisitRestriction(LevelselectDrawState_t* drawState, char* buf, int bufSize)
{
  // add normal visit requirements here so the action and button stay in sync
  if (!drawState || !drawState->SelectedMapDef || !drawState->SelectedMapFilename[0]
      || drawState->SelectedMapExtraData.RaidsVersion != RAIDS_VERSION)
    return "Inaccessible";

  RaidsPlayerBank_t* bank = bankGetLocalBank();
  if (!bank || !bankGetHasAccount()) return "Loading account...";

  struct RaidsCustomMapExtraData* extra = &drawState->SelectedMapExtraData;
  int difficulty = extra->MissionType == RAIDS_MISSION_RAID ? drawState->SelectedDifficulty : 0;
  if (difficulty < 0 || difficulty >= RAIDS_DIFFICULTY_COUNT || extra->Cost[difficulty] < 0) return "Inaccessible";
  if (bankGetLevel() + 1 < extra->MinPlayerLevel) {
    snprintf(buf, bufSize, "Requires Hero Level %d", extra->MinPlayerLevel);
    return buf;
  }
  if ((u32)extra->Cost[difficulty] > bank->Account.Bolts) return "Not enough bolts";
  if (!gameAmIHost()) return "Only the host can travel";
  if (hasPendingWorldHop()) return "Travel in progress...";
  if (!MapConfig.Functions.ModeBeginWorldHopFunc) return "Travel unavailable";
  return NULL;
}

//--------------------------------------------------------------------------
void levelselectGo(LevelselectDrawState_t* drawState)
{
  if (hasPendingWorldHop() || !gameAmIHost() || !drawState || !drawState->SelectedMapDef
      || !drawState->SelectedMapFilename[0] || drawState->SelectedMapExtraData.RaidsVersion != RAIDS_VERSION) {
    uiPlaySound(UI_SOUND_ID_REJECT, 0);
    return;
  }

  // force to 1 star difficulty for non-raids
  int missionType = drawState->SelectedMapExtraData.MissionType;
  int isBossRaid = missionType == RAIDS_MISSION_RAID;
  if (!isBossRaid) {
    drawState->SelectedDifficulty = 0;
  }

#if DEBUG
  int cost = 0;
#else
  // keep normal travel requirements shared with the button state
  char restrictionBuf[64];
  if (levelselectGetVisitRestriction(drawState, restrictionBuf, sizeof(restrictionBuf))) {
    uiPlaySound(UI_SOUND_ID_REJECT, 0);
    return;
  }
  int cost = drawState->SelectedMapExtraData.Cost[drawState->SelectedDifficulty];
#endif

  if (isOnHubWorld() && missionType != RAIDS_MISSION_HUB)
    bankSelectContractMap(drawState->SelectedMapFilename, drawState->SelectedDifficulty, 0);

  // hop
  int isHub = strncmp(drawState->SelectedMapFilename, RAIDS_HUB_MAPFILENAME, sizeof(drawState->SelectedMapFilename)) == 0;
  if (MapConfig.Functions.ModeBeginWorldHopFunc) {
    MapConfig.Functions.ModeBeginWorldHopFunc(drawState->SelectedMapFilename, isHub ? 0 : drawState->SelectedDifficulty, isHub ? 0 : cost, 5 * TIME_SECOND);
  }

  uiPlaySound(UI_SOUND_ID_CONFIRM, 0);
  levelselectClose();
}

//--------------------------------------------------------------------------
void levelselectDrawSpinner(LevelselectDrawState_t* drawState, float x, float y)
{
  gfxSetupGifPaging(0);

  x -= 16; // middle align (16*(3-1))/2
  float t = (int)(4*fastmodf(gameGetTime() / 1000.0, 1.0));
  int i = 0;
  while (i < t) {
    gfxHelperDrawSprite(LEVELSELECT_DRAW_CENTER_X, LEVELSELECT_DRAW_CENTER_Y, x, y, 16, 16, 64, 64, 80, 0x80FFFFFF, TEXT_ALIGN_MIDDLECENTER, 0);
    ++i;
    x += 16;
  }
  
  gfxDoGifPaging();
}

//--------------------------------------------------------------------------
void levelselectDrawChallengesDialog(Window_t* drawWindow, int selectedIdx)
{
  static int drawItemsFrom = 0;
  const u32 textColor = RAIDS_MENU_TEXT_COLOR;
  const u32 completedColor = 0x8000C000;
  const float padding = RAIDS_MENU_POPUP_PADDING;
  const float bodyY = RAIDS_MENU_POPUP_TITLE_HEIGHT + padding;
  const float gutter = 12;
  float bodyHeight = drawWindow->Height - bodyY - RAIDS_MENU_POPUP_FOOTER_HEIGHT - padding;
  float columnWidth = (drawWindow->Width - 2*padding - gutter) * 0.5;
  int visibleRows;
  float rowStride = menuGetListRowStride(bodyHeight, 16, &visibleRows);
  float lineHeight = rowStride - RAIDS_MENU_LIST_SPACING;
  char* desc = NULL;
  char strBuf[64];
  Window_t listWindow;
  Window_t windowDesc;

  if (!levelselectDrawState.SelectedMapDef) return;

  snprintf(strBuf, sizeof(strBuf), "%s Challenges", levelselectDrawState.SelectedMapDef->Name);
  menuDrawPopupFrame(drawWindow, strBuf, textColor, "\x1D \x1C SELECT        \x12 CLOSE");
  windowCreateFrom(&listWindow, drawWindow, padding, bodyY, columnWidth, bodyHeight, TEXT_ALIGN_TOPLEFT);
  windowCreateFrom(&windowDesc, drawWindow, padding + columnWidth + gutter, bodyY,
    columnWidth - RAIDS_MENU_SHADOW_OFFSET, bodyHeight - RAIDS_MENU_SHADOW_OFFSET, TEXT_ALIGN_TOPLEFT);

  if (selectedIdx < drawItemsFrom) drawItemsFrom = selectedIdx;
  if (selectedIdx >= drawItemsFrom + visibleRows) drawItemsFrom = selectedIdx - visibleRows + 1;
  int itemIdx = drawItemsFrom;
  int lastItemIdx = drawItemsFrom + visibleRows;
  menuDrawListRows(&listWindow, 0, 0, columnWidth - RAIDS_MENU_SHADOW_OFFSET,
    lineHeight - RAIDS_MENU_SHADOW_OFFSET, rowStride, visibleRows);
  gfxSetupGifPaging(0);
  while (itemIdx < levelselectDrawState.MapStats.ChallengesCount && itemIdx < lastItemIdx) {
    int cNameOff = (int)levelselectDrawState.SelectedMapExtraData.Challenges[(itemIdx*2) + 0];
    int cDescOff = (int)levelselectDrawState.SelectedMapExtraData.Challenges[(itemIdx*2) + 1];
    if (!cNameOff || !cDescOff) break;

    char* cName = &levelselectDrawState.SelectedMapExtraDataBuf[cNameOff];
    char* cDesc = &levelselectDrawState.SelectedMapExtraDataBuf[cDescOff];
    int isCompleted = (levelselectDrawState.MapStats.ChallengesMask & (1 << itemIdx)) != 0;

    // create line window
    Window_t windowLine;
    windowCreateFrom(&windowLine, &listWindow, 0, 0, columnWidth, lineHeight, TEXT_ALIGN_TOPLEFT);
    float rowWidth = windowLine.Width - RAIDS_MENU_SHADOW_OFFSET;
    float rowHeight = windowLine.Height - RAIDS_MENU_SHADOW_OFFSET;

    // selection highlight
    if (itemIdx == selectedIdx) {
      menuDrawSelection(&windowLine, 0, 0, rowWidth, rowHeight, 1);
      desc = cDesc;
    }

    if (isCompleted)
      windowDrawSprite(&windowLine, TEXT_ALIGN_MIDDLELEFT, 5, 0, 12, 12, 35, completedColor, TEXT_ALIGN_MIDDLELEFT);

    // draw name
    menuDrawFittedTextEx(&windowLine, 5 + (isCompleted ? 16 : 0), lineHeight * 0.5, columnWidth - 10 - (isCompleted ? 16 : 0), 0.7, textColor, cName, TEXT_ALIGN_MIDDLELEFT, itemIdx == selectedIdx);
    windowMove(&listWindow, 0, rowStride);
    ++itemIdx;
  }
  gfxDoGifPaging();

  // Description stays inside the shared popup's body, above its footer.
  menuDrawShadowedBox(&windowDesc, 0, 0, windowDesc.Width, windowDesc.Height, RAIDS_MENU_OPTION_COLOR);
  if (desc)
    windowDrawTextWindow(&windowDesc, TEXT_ALIGN_TOPLEFT, 5, 5, 0.8, textColor, desc, -1, TEXT_ALIGN_TOPLEFT);
  menuDrawPanelDivider(drawWindow, padding + columnWidth + gutter * 0.5, bodyY, bodyHeight - 4);
  menuDrawFrameBorder(drawWindow);
}

//--------------------------------------------------------------------------
void levelselectDrawStatsDialog(Window_t* drawWindow, int selectedIdx)
{
  LevelselectDrawState_t* drawState = &levelselectDrawState;
  struct RaidsCustomMapExtraData* extra = &drawState->SelectedMapExtraData;
  struct RaidsStatDisplayDef* defs = (struct RaidsStatDisplayDef*)&drawState->SelectedMapExtraDataBuf[extra->StatsOffset];
  const float padding = RAIDS_MENU_POPUP_PADDING;
  const float keyHeight = RAIDS_MENU_POPUP_FOOTER_HEIGHT;
  float bodyY = RAIDS_MENU_POPUP_TITLE_HEIGHT + padding;
  float bodyHeight = drawWindow->Height - bodyY - RAIDS_MENU_POPUP_FOOTER_HEIGHT - keyHeight - padding;
  float width = drawWindow->Width - 2 * padding - RAIDS_MENU_SHADOW_OFFSET;
  int visibleRows;
  float rowStride = menuGetListRowStride(bodyHeight, 18, &visibleRows);
  float rowHeight = rowStride - RAIDS_MENU_LIST_SPACING - RAIDS_MENU_SHADOW_OFFSET;
  int first = selectedIdx >= visibleRows ? selectedIdx - visibleRows + 1 : 0;
  char text[128];

  snprintf(text, sizeof(text), "%s Stats", drawState->SelectedMapDef->Name);
  menuDrawPopupFrame(drawWindow, text, RAIDS_MENU_TEXT_COLOR, "\x1D \x1C SELECT        \x12 CLOSE");
  menuDrawListRows(drawWindow, padding, bodyY, width, rowHeight, rowStride, visibleRows);

  int i;
  for (i = first; i < extra->StatsCount && i < first + visibleRows; ++i) {
    float y = bodyY + (i - first) * rowStride;
    char* name = &drawState->SelectedMapExtraDataBuf[defs[i].NameOffset];
    s32 value;
    int ready = statsGetMapValue(i, &value);

    if (i == selectedIdx) menuDrawSelection(drawWindow, padding, y, width, rowHeight, 1);

    // reserve the right column while the selected name scrolls
    menuDrawFittedTextEx(drawWindow, padding + 5, y + rowHeight * 0.5, width - 110, 0.7,
      RAIDS_MENU_TEXT_COLOR, name, TEXT_ALIGN_MIDDLELEFT, i == selectedIdx);

    if (ready) {
      snprintf(text, sizeof(text), "%'d", value);
    } else {
      snprintf(text, sizeof(text), "Loading...");
    }

    menuDrawFittedText(drawWindow, padding + width - 5, y + rowHeight * 0.5, 95, 0.7,
      RAIDS_MENU_TEXT_COLOR, text, TEXT_ALIGN_MIDDLERIGHT);
  }

  // keep the selected key above the navigation controls
  if (selectedIdx >= 0 && selectedIdx < extra->StatsCount && defs[selectedIdx].TrackInDzo) {
    char* key = &drawState->SelectedMapExtraDataBuf[defs[selectedIdx].StorageKeyOffset];
    snprintf(text, sizeof(text), "Key: custom.Raids.%s.%s", drawState->SelectedMapFilename, key);
    menuDrawFittedText(drawWindow, drawWindow->Width * 0.5,
      drawWindow->Height - RAIDS_MENU_POPUP_FOOTER_HEIGHT - keyHeight * 0.5, width, 0.6,
      RAIDS_MENU_SECONDARY_COLOR, text, TEXT_ALIGN_MIDDLECENTER);
  }

  menuDrawFrameBorder(drawWindow);
}

//--------------------------------------------------------------------------
char* levelselectGetMissionTypeName(int missionType)
{
  if (missionType < RAIDS_MISSION_HUB || missionType > RAIDS_MISSION_MINIGAME) return "Unknown";
  return levelselectMissionTypes[missionType];
}

//--------------------------------------------------------------------------
CustomMapDef_t* levelselectGetCompatibleMapDef(int index)
{
  if (!levelselectCompatibleMaps || !levelselectCompatibleMaps[index]) return NULL;
  if (!PATCH_INTEROP || !PATCH_INTEROP->GetCustomMapDef) return NULL;
  CustomMapDef_t* def = PATCH_INTEROP->GetCustomMapDef(index);
  if (!def || def->ForcedCustomModeId != CUSTOM_MODE_RAIDS || !(def->CustomModeExtraDataMask & (1 << CUSTOM_MODE_RAIDS))) return NULL;
  return def;
}

//--------------------------------------------------------------------------
int levelselectDrawMapList(Window_t* drawWindow, int selectedIdx, CustomMapDef_t** selectedMapDef)
{
  static int init = 0;
  static int drawItemsFrom = 0;
  const float padding = RAIDS_MENU_PADDING;
  const int listY = 32;
  int visibleRows;
  float rowStride = menuGetListRowStride(drawWindow->Height - listY - 4, 26, &visibleRows);
  float lineHeight = rowStride - RAIDS_MENU_LIST_SPACING;
  int numMaps = 0;
  int i;
  char strBuf[128];

  *selectedMapDef = NULL;
  if (!init && MapConfig.State)
    levelselectDrawState.SelectedDifficulty = MapConfig.State->DifficultyStars;

  // Count all destinations and resolve the selection independently of the viewport.
  for (i = 0; i < levelselectMapCount; ++i) {
    CustomMapDef_t* def = levelselectGetCompatibleMapDef(i);
    if (!def) continue;
    if (!init && MapConfig.State && def == MapConfig.State->CurrentMapDef)
      selectedIdx = levelselectDrawState.SelectedIdx = numMaps;
    ++numMaps;
  }
  init = 1;

  if (selectedIdx < drawItemsFrom) drawItemsFrom = selectedIdx;
  if (selectedIdx >= drawItemsFrom + visibleRows) drawItemsFrom = selectedIdx - visibleRows + 1;
  if (drawItemsFrom < 0) drawItemsFrom = 0;
  int lastVisible = drawItemsFrom + visibleRows;
  if (lastVisible > numMaps) lastVisible = numMaps;

  menuDrawShadowedBox(drawWindow, 4, 4, drawWindow->Width - 8 - RAIDS_MENU_SHADOW_OFFSET, 20, RAIDS_MENU_OPTION_COLOR);
  menuDrawFittedText(drawWindow, padding, 8, 80, 0.55, RAIDS_MENU_SECONDARY_COLOR, "Destinations", TEXT_ALIGN_TOPLEFT);
  snprintf(strBuf, sizeof(strBuf), "%d-%d / %d", numMaps ? drawItemsFrom + 1 : 0, lastVisible, numMaps);
  menuDrawFittedText(drawWindow, drawWindow->Width - padding, 8, drawWindow->Width - 2*padding - 88, 0.5, RAIDS_MENU_SECONDARY_COLOR, strBuf, TEXT_ALIGN_TOPRIGHT);
  menuDrawListRows(drawWindow, 4, listY, drawWindow->Width - 8 - RAIDS_MENU_SHADOW_OFFSET,
    lineHeight - RAIDS_MENU_SHADOW_OFFSET, rowStride, visibleRows);
  if (!numMaps) return 0;

  int mapIdx = 0;
  for (i = 0; i < levelselectMapCount; ++i) {
    CustomMapDef_t* def = levelselectGetCompatibleMapDef(i);
    if (!def) continue;
    if (mapIdx == selectedIdx) *selectedMapDef = def;

    if (mapIdx >= drawItemsFrom && mapIdx < lastVisible) {
      Window_t rowWindow;
      windowCreateFrom(&rowWindow, drawWindow, 4, listY + (mapIdx - drawItemsFrom)*rowStride, drawWindow->Width - 8, lineHeight, TEXT_ALIGN_TOPLEFT);
      float rowWidth = rowWindow.Width - RAIDS_MENU_SHADOW_OFFSET;
      float rowHeight = rowWindow.Height - RAIDS_MENU_SHADOW_OFFSET;
      if (mapIdx == selectedIdx)
        menuDrawSelection(&rowWindow, 0, 0, rowWidth, rowHeight, 1);
      int isCurrent = MapConfig.State && def == MapConfig.State->CurrentMapDef;
      snprintf(strBuf, sizeof(strBuf), "%s%s", isCurrent ? "* " : "", def->Name);
      menuDrawFittedTextEx(&rowWindow, 4, 2, rowWindow.Width - 8, 0.7, RAIDS_MENU_TEXT_COLOR, strBuf, TEXT_ALIGN_TOPLEFT, mapIdx == selectedIdx);
      menuDrawFittedTextEx(&rowWindow, 4, 15, rowWindow.Width - 8, 0.55, RAIDS_MENU_SECONDARY_COLOR, levelselectGetMissionTypeName(def->Subsort / 10000), TEXT_ALIGN_TOPLEFT, mapIdx == selectedIdx);
    }
    ++mapIdx;
  }
  return numMaps;
}

//--------------------------------------------------------------------------
void levelselectDrawMapInfo(Window_t* drawWindow)
{
  const float padding = RAIDS_MENU_PADDING;
  const float progressHeight = 10;
  const float contentWidth = drawWindow->Width - 2*padding;
  const float travelHeight = 40;
  const float travelY = drawWindow->Height - travelHeight;
  const float starsHeight = 32;
  const float starsY = travelY - starsHeight;
  const float bestTimeY = starsY - 20;
  const u32 textColor = RAIDS_MENU_TEXT_COLOR;
  const u32 secondaryColor = RAIDS_MENU_SECONDARY_COLOR;
  char strBuf[128];
  struct RaidsCustomMapExtraData* extra = &levelselectDrawState.SelectedMapExtraData;
  struct RaidsBankMapStats* stats = &levelselectDrawState.MapStats;
  RaidsPlayerBank_t* bank = bankGetLocalBank();
  int hasAccount = bank && bankGetHasAccount();
  int hasStats = !stats->Invalid && strncmp(stats->MapFilename, levelselectDrawState.SelectedMapFilename, sizeof(stats->MapFilename)) == 0;
  int isRaid = extra->MissionType == RAIDS_MISSION_RAID;
  int difficulty = isRaid ? levelselectDrawState.SelectedDifficulty : 0;
  float countsY = isRaid ? bestTimeY - 22 : travelY - 30;
  float progressY = countsY - 32;

  if (!levelselectDrawState.SelectedMapDef || !levelselectDrawState.SelectedMapFilename[0]) {
    menuDrawShadowedBox(drawWindow, 4, drawWindow->Height * 0.5 - 12, drawWindow->Width - 8, 24, RAIDS_MENU_OPTION_COLOR);
    windowDrawText(drawWindow, TEXT_ALIGN_MIDDLECENTER, 0, 0, 0.7, secondaryColor, "No destination selected", -1, TEXT_ALIGN_MIDDLECENTER);
    return;
  }

  // separate information and stats cards leave the frame visible between them
  menuDrawShadowedBox(drawWindow, 4, 4, drawWindow->Width - 8, progressY - 12, RAIDS_MENU_OPTION_COLOR);
  menuDrawShadowedBox(drawWindow, 4, progressY - 4, drawWindow->Width - 8,
    (isRaid ? starsY : travelY) - progressY, RAIDS_MENU_OPTION_COLOR);
  menuDrawFittedText(drawWindow, padding, 8, contentWidth, 0.95, textColor, levelselectDrawState.SelectedMapDef->Name, TEXT_ALIGN_TOPLEFT);
  snprintf(strBuf, sizeof(strBuf), "%s | Author: %.32s", levelselectGetMissionTypeName(extra->MissionType), extra->Author);
  menuDrawFittedText(drawWindow, padding, 28, contentWidth, 0.6, secondaryColor, strBuf, TEXT_ALIGN_TOPLEFT);

  Window_t descriptionWindow;
  windowCreateFrom(&descriptionWindow, drawWindow, padding, 48, contentWidth, progressY - 56, TEXT_ALIGN_TOPLEFT);
  windowDrawTextWindow(&descriptionWindow, TEXT_ALIGN_TOPLEFT, 0, 0, 0.7, textColor, extra->Description, -1, TEXT_ALIGN_TOPLEFT);

  windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, padding, progressY, 0.55, secondaryColor, "Completion", -1, TEXT_ALIGN_TOPLEFT);
  float progress = hasStats ? clamp(stats->PercentageComplete, 0, 1) : 0;
  if (hasStats) snprintf(strBuf, sizeof(strBuf), "%.0f%%", progress * 100);
  else snprintf(strBuf, sizeof(strBuf), "Loading...");
  menuDrawFittedText(drawWindow, drawWindow->Width - padding, progressY, contentWidth * 0.5, 0.7, textColor, strBuf, TEXT_ALIGN_TOPRIGHT);
  menuDrawProgressBarEx(drawWindow, padding, progressY + 14, contentWidth, progressHeight, progress,
    RAIDS_MENU_TRACK_COLOR, RAIDS_MENU_PROGRESS_COLOR);

  gfxSetupGifPaging(0);
  windowDrawSprite(drawWindow, TEXT_ALIGN_TOPLEFT, padding, countsY, 12, 12, 4, textColor, TEXT_ALIGN_TOPLEFT);
  gfxDoGifPaging();
  if (hasStats) snprintf(strBuf, sizeof(strBuf), "%d / %d", countBits(stats->CollectiblesMask), stats->CollectiblesCount);
  else snprintf(strBuf, sizeof(strBuf), "-- / %d", extra->CollectiblesCount);
  menuDrawFittedText(drawWindow, padding + 18, countsY, contentWidth * 0.5 - 26, 0.7, textColor, strBuf, TEXT_ALIGN_TOPLEFT);
  if (hasStats) snprintf(strBuf, sizeof(strBuf), "%d / %d", countBits(stats->ChallengesMask), stats->ChallengesCount);
  else snprintf(strBuf, sizeof(strBuf), "-- / %d", extra->ChallengesCount);
  float challengesWidth = menuDrawFittedText(drawWindow, drawWindow->Width - padding, countsY, contentWidth * 0.5 - 18, 0.7, textColor, strBuf, TEXT_ALIGN_TOPRIGHT);
  gfxSetupGifPaging(0);
  windowDrawSprite(drawWindow, TEXT_ALIGN_TOPLEFT, drawWindow->Width - padding - challengesWidth - 18, countsY, 12, 12, 31, textColor, TEXT_ALIGN_TOPLEFT);
  gfxDoGifPaging();

  int cost = extra->Cost[difficulty];
  if (isRaid) {
    windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, padding, bestTimeY, 0.7, secondaryColor, "Best time", -1, TEXT_ALIGN_TOPLEFT);
    int bestTimeMs = stats->BestTimeMsPerDifficulty[difficulty];
    if (!hasStats || cost < 0) snprintf(strBuf, sizeof(strBuf), "--");
    else if (bestTimeMs > 0) snprintf(strBuf, sizeof(strBuf), "%d:%02d.%03d", bestTimeMs / 60000, (bestTimeMs / 1000) % 60, bestTimeMs % 1000);
    else snprintf(strBuf, sizeof(strBuf), "Incomplete");
    menuDrawFittedText(drawWindow, drawWindow->Width - padding, bestTimeY, contentWidth - 80, 0.7, textColor, strBuf, TEXT_ALIGN_TOPRIGHT);

    Window_t starsWindow;
    windowCreateFrom(&starsWindow, drawWindow, 4, starsY, drawWindow->Width - 8, starsHeight, TEXT_ALIGN_TOPLEFT);
    menuDrawShadowedBox(&starsWindow, 0, 0, starsWindow.Width, starsHeight - RAIDS_MENU_SHADOW_OFFSET, RAIDS_MENU_OPTION_COLOR);
    const float starSize = 24;
    const float starSpacing = 5;
    float starsWidth = RAIDS_DIFFICULTY_COUNT*starSize + (RAIDS_DIFFICULTY_COUNT - 1)*starSpacing;
    float starX = (starsWindow.Width - starsWidth) * 0.5;
    int i;
    gfxSetupGifPaging(0);
    for (i = 0; i < RAIDS_DIFFICULTY_COUNT; ++i) {
      windowDrawSprite(&starsWindow, TEXT_ALIGN_TOPLEFT, starX + i*(starSize + starSpacing), (starsHeight - starSize) * 0.5, starSize, starSize, LEVELSELECT_STAR_SPRITE_ID, i <= difficulty ? 0x8000C0C0 : 0x80808080, TEXT_ALIGN_TOPLEFT);
    }
    gfxDoGifPaging();
  }

  Window_t travelWindow;
  windowCreateFrom(&travelWindow, drawWindow, 4, travelY, drawWindow->Width - 8, travelHeight, TEXT_ALIGN_TOPLEFT);
  char* restriction = levelselectGetVisitRestriction(&levelselectDrawState, strBuf, sizeof(strBuf));
  int canVisit = !restriction;
  char* status = canVisit ? "\x10 VISIT" : restriction;
  u32 statusColor = canVisit ? textColor : hasAccount && gameAmIHost() ? RAIDS_MENU_WARNING_COLOR : secondaryColor;
  menuDrawShadowedBox(&travelWindow, 0, 2, travelWindow.Width, travelHeight - 4,
    canVisit ? RAIDS_MENU_FOOTER_COLOR : RAIDS_MENU_OPTION_COLOR);
  if (canVisit)
    menuDrawSelection(&travelWindow, 1, 3, travelWindow.Width - 2, travelHeight - 6, 0);
  menuDrawFittedText(&travelWindow, travelWindow.Width * 0.5, 20, travelWindow.Width - 8, 0.9, statusColor, status, TEXT_ALIGN_TOPCENTER);

  char costBuf[32];
  if (cost < 0) snprintf(costBuf, sizeof(costBuf), "Cost: --");
  else if (cost == 0) snprintf(costBuf, sizeof(costBuf), "Cost: FREE");
  else snprintf(costBuf, sizeof(costBuf), "Cost: %'d", cost);
  if (hasAccount) snprintf(strBuf, sizeof(strBuf), "%s    Bolts: %'u", costBuf, bank->Account.Bolts);
  else snprintf(strBuf, sizeof(strBuf), "%s    Bolts: --", costBuf);
  menuDrawFittedText(&travelWindow, travelWindow.Width * 0.5, 4, travelWindow.Width - 8, 0.6,
    canVisit ? textColor : secondaryColor, strBuf, TEXT_ALIGN_TOPCENTER);
}

//--------------------------------------------------------------------------
void levelselectDrawFooter(Window_t* drawWindow)
{
  char strBuf[128];
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  snprintf(strBuf, sizeof(strBuf), "\x1D \x1C MAP    ");
  if (!levelselectDrawState.MapStats.Invalid && levelselectDrawState.MapStats.ChallengesCount > 0)
    strcat(strBuf, "\x11 CHALLENGES    ");
  if (levelselectDrawState.SelectedMapDef && levelselectDrawState.SelectedMapExtraData.StatsCount > 0)
    strcat(strBuf, "\x15 STATS    ");
  if (levelselectDrawState.SelectedMapDef && levelselectDrawState.SelectedMapExtraData.MissionType == RAIDS_MISSION_RAID)
    strcat(strBuf, "\x1A \x1B STARS    ");
  strcat(strBuf, "\x13 REFRESH    \x12 CLOSE");
  menuDrawFooter(drawWindow, strBuf);
}

//--------------------------------------------------------------------------
void levelselectDraw(void)
{
  const float windowWidth = 480;
  const float windowHeight = 320;
  const float titleHeight = RAIDS_MENU_TITLE_HEIGHT;
  const float footerHeight = RAIDS_MENU_FOOTER_HEIGHT;
  const float mapListWidth = 184;
  const float bodyHeight = windowHeight - titleHeight - footerHeight;
  Window_t drawWindow;
  levelselectDrawState.NumPlanets = 0;

  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  // setup draw state
  windowCreate(&drawWindow, SCREEN_WIDTH * 0.5, SCREEN_HEIGHT * 0.5, 0, 0, windowWidth, windowHeight, TEXT_ALIGN_MIDDLECENTER);

  // draw frame and title
  menuDrawFrame(&drawWindow, "Planet Select", titleHeight);

  // draw map list
  Window_t drawWindowMapList;
  windowCreateFrom(&drawWindowMapList, &drawWindow, RAIDS_MENU_PADDING, titleHeight,
    mapListWidth - RAIDS_MENU_PADDING, bodyHeight, TEXT_ALIGN_TOPLEFT);
  levelselectDrawState.NumPlanets = levelselectDrawMapList(&drawWindowMapList, levelselectDrawState.SelectedIdx, &levelselectDrawState.SelectedMapDef);

  // check for selected map changed
  if (levelselectDrawState.SelectedMapDef) {
    CustomMapDef_t* def = levelselectDrawState.SelectedMapDef;
    if (strncmp(def->Filename, levelselectDrawState.SelectedMapFilename, sizeof(levelselectDrawState.SelectedMapFilename)) != 0) {
      safe_strcpy(levelselectDrawState.SelectedMapFilename, def->Filename, sizeof(levelselectDrawState.SelectedMapFilename));
      memset(levelselectDrawState.SelectedMapExtraDataBuf, 0, sizeof(levelselectDrawState.SelectedMapExtraDataBuf));
      int length = PATCH_INTEROP->ReadCustomMapExtraData(def->Filename, levelselectDrawState.SelectedMapExtraDataBuf, sizeof(levelselectDrawState.SelectedMapExtraDataBuf), CUSTOM_MODE_RAIDS);
      struct RaidsCustomMapExtraData* extra = &levelselectDrawState.SelectedMapExtraData;

      // validate the stat table and its strings before opening the popup
      int statsEnd = extra->StatsOffset + extra->StatsCount * sizeof(struct RaidsStatDisplayDef);
      if (extra->StatsCount > RAIDS_MAX_STATS || extra->StatsOffset < sizeof(*extra)
          || (extra->StatsOffset & 1) || statsEnd > length) extra->StatsCount = 0;

      int i;
      for (i = 0; i < extra->StatsCount; ++i) {
        struct RaidsStatDisplayDef* stat = (struct RaidsStatDisplayDef*)&levelselectDrawState.SelectedMapExtraDataBuf[extra->StatsOffset + i * sizeof(*stat)];
        if (stat->NameOffset < statsEnd || stat->NameOffset >= length
            || stat->StorageKeyOffset < statsEnd || stat->StorageKeyOffset >= length) {
          extra->StatsCount = 0;
          break;
        }
      }
      levelselectDrawState.SelectedMapExtraDataBuf[sizeof(levelselectDrawState.SelectedMapExtraDataBuf) - 1] = 0;
      statsCancelMapValues();

      levelselectDrawState.MapStats.Invalid = 1;
      levelselectDrawState.MapStats.ChallengesCount = levelselectDrawState.SelectedMapExtraData.ChallengesCount;
      levelselectDrawState.MapStats.CollectiblesCount = levelselectDrawState.SelectedMapExtraData.CollectiblesCount;
      int missionType = levelselectDrawState.SelectedMapExtraData.MissionType;
      bankRequestMapStats(def->Filename, def->Name, &levelselectDrawState.MapStats, missionType);
    }
  }

  // draw item details
  Window_t drawWindowMapDetails;
  windowCreateFrom(&drawWindowMapDetails, &drawWindow, mapListWidth, titleHeight, windowWidth - mapListWidth, bodyHeight, TEXT_ALIGN_TOPLEFT);
  levelselectDrawMapInfo(&drawWindowMapDetails);
  menuDrawPanelDivider(&drawWindow, mapListWidth, titleHeight + 4, bodyHeight - 8);

  // draw footer
  Window_t windowFooter;
  windowCreateFrom(&windowFooter, &drawWindow, 0, 0, drawWindow.Width, footerHeight, TEXT_ALIGN_BOTTOMCENTER);
  levelselectDrawFooter(&windowFooter);

  // draw border
  menuDrawFrameBorder(&drawWindow);
  
  // map details dialog
  if (levelselectDrawState.ShowChallengesDialog || levelselectDrawState.ShowStatsDialog) {

    // fade
    menuDrawBackdrop(&drawWindow);

    Window_t windowDialog;
    windowCreateFrom(&windowDialog, &drawWindow, 0, 0, 400, 200, TEXT_ALIGN_MIDDLECENTER);
    if (levelselectDrawState.ShowStatsDialog)
      levelselectDrawStatsDialog(&windowDialog, levelselectDrawState.StatsDialogSelectedIdx);
    else
      levelselectDrawChallengesDialog(&windowDialog, levelselectDrawState.ChallengesDialogSelectedIdx);
  }
}

//--------------------------------------------------------------------------
void levelselectHandleInput(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;
  if (levelselectDrawState.InputCooldownTicks > 0) return;

  RaidsPlayerBank_t* bank = bankGetLocalBank();
  if (!bank) return;

  if (levelselectDrawState.ShowChallengesDialog || levelselectDrawState.ShowStatsDialog) {
      
    // handle close input
    if (padGetButtonDown(0, PAD_TRIANGLE) > 0) {
      levelselectDrawState.ShowChallengesDialog = 0;
      levelselectDrawState.ShowStatsDialog = 0;
      statsCancelMapValues();
      levelselectDrawState.InputCooldownTicks = LEVELSELECT_INPUT_COOLDOWN;
      uiPlaySound(UI_SOUND_ID_CANCEL, 0);
      return;
    }

    // handle navigation
    int* selectedIdx = levelselectDrawState.ShowStatsDialog ? &levelselectDrawState.StatsDialogSelectedIdx : &levelselectDrawState.ChallengesDialogSelectedIdx;
    int count = levelselectDrawState.ShowStatsDialog ? levelselectDrawState.SelectedMapExtraData.StatsCount : levelselectDrawState.MapStats.ChallengesCount;
    int previousSelection = *selectedIdx;
    if (count > 0 && padGetButtonDown(0, PAD_DOWN) > 0) {
      *selectedIdx = (*selectedIdx + 1) % count;
    } else if (count > 0 && padGetButtonDown(0, PAD_UP) > 0) {
      *selectedIdx = (*selectedIdx + count - 1) % count;
    }

    if (previousSelection != *selectedIdx)
      uiPlaySound(UI_SOUND_ID_NAVIGATE, 0);
    return;
  }

  // handle close input
  if (padGetButtonDown(0, PAD_TRIANGLE) > 0) {
    uiPlaySound(UI_SOUND_ID_SCREEN_TRANSITION, 0);
    levelselectClose();
    return;
  }

  // handle input
  int previousSelection = levelselectDrawState.SelectedIdx;
  int previousDifficulty = levelselectDrawState.SelectedDifficulty;
  int canSelectDifficulty = levelselectDrawState.SelectedMapDef
    && levelselectDrawState.SelectedMapExtraData.MissionType == RAIDS_MISSION_RAID;
  if (canSelectDifficulty && padGetButtonDown(0, PAD_LEFT) > 0) {                                                      // NAV LEFT
    levelselectDrawState.SelectedDifficulty = (levelselectDrawState.SelectedDifficulty-1) % RAIDS_DIFFICULTY_COUNT;
    if (levelselectDrawState.SelectedDifficulty < 0) levelselectDrawState.SelectedDifficulty = RAIDS_DIFFICULTY_COUNT - 1;
  } else if (canSelectDifficulty && padGetButtonDown(0, PAD_RIGHT) > 0) {                                              // NAV RIGHT
    levelselectDrawState.SelectedDifficulty = (levelselectDrawState.SelectedDifficulty+1) % RAIDS_DIFFICULTY_COUNT;
  } else if (levelselectDrawState.NumPlanets > 0 && padGetButtonDown(0, PAD_DOWN) > 0) {                       // NAV DOWN
    levelselectDrawState.SelectedIdx = (levelselectDrawState.SelectedIdx+1) % levelselectDrawState.NumPlanets;
  } else if (levelselectDrawState.NumPlanets > 0 && padGetButtonDown(0, PAD_UP) > 0) {                         // NAV UP
    levelselectDrawState.SelectedIdx = (levelselectDrawState.SelectedIdx-1) % levelselectDrawState.NumPlanets;
    if (levelselectDrawState.SelectedIdx < 0) levelselectDrawState.SelectedIdx = levelselectDrawState.NumPlanets - 1;
  } else if (PATCH_INTEROP && PATCH_INTEROP->RefreshCustomMapDefs && padGetButtonDown(0, PAD_SQUARE) > 0) {   // REFRESH
    PATCH_INTEROP->RefreshCustomMapDefs();
    levelselectRefreshMaps();
    levelselectDrawState.InputCooldownTicks = LEVELSELECT_INPUT_COOLDOWN;
    uiPlaySound(UI_SOUND_ID_CHANGE_OPTION, 0);
    return;
  } else if (!levelselectDrawState.MapStats.Invalid && levelselectDrawState.MapStats.ChallengesCount > 0 && padGetButtonDown(0, PAD_CIRCLE) > 0) {   // CHALLENGES
    levelselectDrawState.ChallengesDialogSelectedIdx = 0;
    levelselectDrawState.ShowChallengesDialog = 1;
    uiPlaySound(UI_SOUND_ID_OPEN_DIALOG, 0);
  } else if (levelselectDrawState.SelectedMapDef && levelselectDrawState.SelectedMapExtraData.StatsCount > 0 && padGetButtonDown(0, PAD_R1) > 0) {
    struct RaidsCustomMapExtraData* extra = &levelselectDrawState.SelectedMapExtraData;
    struct RaidsStatDisplayDef* defs = (struct RaidsStatDisplayDef*)&levelselectDrawState.SelectedMapExtraDataBuf[extra->StatsOffset];
    const char* storageKeys[RAIDS_MAX_STATS];
    int i;
    for (i = 0; i < extra->StatsCount; ++i) {
      storageKeys[i] = &levelselectDrawState.SelectedMapExtraDataBuf[defs[i].StorageKeyOffset];
    }

    if (!statsRequestMapValues(levelselectDrawState.SelectedMapFilename, storageKeys, extra->StatsCount)) return;

    levelselectDrawState.StatsDialogSelectedIdx = 0;
    levelselectDrawState.ShowStatsDialog = 1;
    uiPlaySound(UI_SOUND_ID_OPEN_DIALOG, 0);
  } else if (padGetButtonDown(0, PAD_CROSS) > 0) {                                             // TRAVEL
    levelselectGo(&levelselectDrawState);
    return;
  }

  // clamp selected index
  if (levelselectDrawState.SelectedIdx >= levelselectDrawState.NumPlanets) levelselectDrawState.SelectedIdx = levelselectDrawState.NumPlanets - 1;
  if (levelselectDrawState.SelectedIdx < 0) levelselectDrawState.SelectedIdx = 0;
  if (previousSelection != levelselectDrawState.SelectedIdx)
    uiPlaySound(UI_SOUND_ID_NAVIGATE, 0);
  else if (previousDifficulty != levelselectDrawState.SelectedDifficulty)
    uiPlaySound(UI_SOUND_ID_CHANGE_OPTION, 0);
}

//--------------------------------------------------------------------------
void levelselectFrameTick(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  // draw
  if (state->MenuOpen == RAIDS_CUSTOM_MENU_LEVELSELECT) {
    levelselectDraw();
  }
}

//--------------------------------------------------------------------------
void levelselectStart(void)
{
  static int missionFailed = 0; // resets when mission is reloaded
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  decTimerU32(&levelselectDrawState.InputCooldownTicks);

  if (shouldCloseMenu()) {
    levelselectClose();
    return;
  }

  int forceOpen = !missionFailed && missionIsFailed() && gameAmIHost();
  if (MapConfig.State->MenuOpen == RAIDS_CUSTOM_MENU_LEVELSELECT) {
    if (forceOpen) missionFailed = 1;
    levelselectHandleInput();
    return;
  }

  int canOpen = canOpenMenu() && padGetButtonDown(0, PAD_UP) > 0;
  if (canOpen || forceOpen) {
    levelselectOpen();
    if (forceOpen && state->MenuOpen == RAIDS_CUSTOM_MENU_LEVELSELECT) missionFailed = 1;
  }
}

//--------------------------------------------------------------------------
void levelselectInit(void)
{
  memset(&levelselectDrawState, 0, sizeof(levelselectDrawState));
  levelselectDrawState.InputCooldownTicks = 10;
  levelselectDrawState.SelectedIdx = 0;
  levelselectDrawState.SelectedDifficulty = MapConfig.State ? MapConfig.State->DifficultyStars : 0;
}
