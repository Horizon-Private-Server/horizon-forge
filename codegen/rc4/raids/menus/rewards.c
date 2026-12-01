/***************************************************
 * FILENAME :    rewards.c
 *
 * DESCRIPTION :
 *      Shared fading payout notification for local rewards.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <libdl/game.h>
#include <libdl/graphics.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/time.h>

#include "game.h"
#include "menus/menu.h"
#include "menus/rewards.h"
#include "utils.h"
#include "window.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define REWARDS_POPUP_DURATION_MS (5000)
#define REWARDS_POPUP_FADE_MS (300)
#define REWARDS_POPUP_TITLE_LENGTH (32)
#define REWARDS_POPUP_DEFAULT_TITLE "Your DreadZone Payout"

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct RewardsState
{
  long Started;
  int Pending;
  int Active;
  char Summary[384];
  char Title[REWARDS_POPUP_TITLE_LENGTH];
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct RewardsState rewardsState;

//--------------------------------------------------------------------------
void rewardsInit(void)
{
  memset(&rewardsState, 0, sizeof(rewardsState));
}

//--------------------------------------------------------------------------
void rewardsShowPopup(u32 bolts, u64 heroXp, double weaponXp, u64 dreadpoints, const char* title)
{
  snprintf(rewardsState.Title, sizeof(rewardsState.Title), "%.*s", (int)sizeof(rewardsState.Title) - 1,
    title && title[0] ? title : REWARDS_POPUP_DEFAULT_TITLE);

  snprintf(rewardsState.Summary, sizeof(rewardsState.Summary),
    "Bolts: +%'u\x01"
    "Dread Points: +%'llu\x01"
    "Hero XP: +%'llu\x01"
    "Weapon XP: +%.0f",
    bolts, (unsigned long long)dreadpoints, (unsigned long long)heroXp, weaponXp);

  rewardsState.Pending = 1;
  rewardsState.Active = 1;
}

//--------------------------------------------------------------------------
u32 rewardsFadeColor(u32 color, float opacity)
{
  return (color & 0x00FFFFFF) | ((u32)((color >> 24) * opacity) << 24);
}

//--------------------------------------------------------------------------
void rewardsDrawPopup(void)
{
  if (!MapConfig.State || !isInGame() || gameHasEnded()) return;
  if (!rewardsState.Active) return;

  char* summary = rewardsState.Summary;
  long now = timerGetSystemTime();

  // defer new or interrupted notifications until all menus close
  int elapsed = (now - rewardsState.Started) / SYSTEM_TIME_TICKS_PER_MS;
  if (MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE || shouldCloseMenu()) {
    if (elapsed >= 0 && elapsed < REWARDS_POPUP_DURATION_MS) rewardsState.Pending = 1;

    return;
  }

  // start the pending notification
  if (rewardsState.Pending) {
    rewardsState.Pending = 0;
    rewardsState.Started = now;
    elapsed = 0;
  }

  if (elapsed < 0 || elapsed >= REWARDS_POPUP_DURATION_MS) return;

  // fade in and out
  float opacity = elapsed < REWARDS_POPUP_FADE_MS
    ? elapsed / (float)REWARDS_POPUP_FADE_MS
    : elapsed > REWARDS_POPUP_DURATION_MS - REWARDS_POPUP_FADE_MS
      ? (REWARDS_POPUP_DURATION_MS - elapsed) / (float)REWARDS_POPUP_FADE_MS
      : 1;

  char* title = rewardsState.Title;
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
    if (textWidth > labelWidth) labelWidth = textWidth;

    textWidth = gfxGetFontWidth(amounts[rows], -1, textScale);
    if (textWidth > amountWidth) amountWidth = textWidth;

    ++rows;
    line = line[length] ? line + length + 1 : NULL;
  }

  // size the popup to fit the title and reward rows
  float width = labelWidth + amountWidth + columnGap + 2 * (padding + rowPadding) + RAIDS_MENU_SHADOW_OFFSET;
  float titleWidth = gfxGetFontWidth(title, -1, 0.65) + 2 * padding;
  if (titleWidth > width) width = titleWidth;

  float height = bodyY + rows * rowStride - RAIDS_MENU_LIST_SPACING + padding;

  // draw the frame and title
  // this notification owns no input or menu state
  Window_t window, row;
  windowCreate(&window, SCREEN_WIDTH * 0.5, SCREEN_HEIGHT * 0.2, 0, 0, width, height, TEXT_ALIGN_TOPCENTER);
  windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 2, 2, window.Width, window.Height,
    rewardsFadeColor(RAIDS_MENU_SHADOW_COLOR, opacity), TEXT_ALIGN_TOPLEFT);
  windowFill(&window, rewardsFadeColor(RAIDS_MENU_BACKGROUND_COLOR, opacity));
  windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 0, 0, window.Width, 16,
    rewardsFadeColor(RAIDS_MENU_TITLE_COLOR, opacity), TEXT_ALIGN_TOPLEFT);
  menuDrawFittedText(&window, padding, 3, window.Width - 2 * padding, 0.65,
    rewardsFadeColor(RAIDS_MENU_TEXT_COLOR, opacity), title, TEXT_ALIGN_TOPLEFT);

  // draw each reward in a shadowed row
  int i;
  for (i = 0; i < rows; ++i) {
    windowCreateFrom(&row, &window, padding, bodyY + i * rowStride,
      window.Width - 2 * padding - RAIDS_MENU_SHADOW_OFFSET, rowHeight, TEXT_ALIGN_TOPLEFT);
    windowDrawBox(&row, TEXT_ALIGN_TOPLEFT, RAIDS_MENU_SHADOW_OFFSET, RAIDS_MENU_SHADOW_OFFSET,
      row.Width, row.Height, rewardsFadeColor(RAIDS_MENU_SHADOW_COLOR, opacity), TEXT_ALIGN_TOPLEFT);
    windowFill(&row, rewardsFadeColor(RAIDS_MENU_OPTION_COLOR, opacity));

    menuDrawFittedText(&row, rowPadding, row.Height / 2, row.Width - 2 * rowPadding - amountWidth - columnGap,
      textScale, rewardsFadeColor(RAIDS_MENU_SECONDARY_COLOR, opacity), labels[i], TEXT_ALIGN_MIDDLELEFT);
    menuDrawFittedText(&row, row.Width - rowPadding, row.Height / 2, amountWidth,
      textScale, rewardsFadeColor(RAIDS_MENU_TEXT_COLOR, opacity), amounts[i], TEXT_ALIGN_MIDDLERIGHT);
  }

  windowBorder(&window, rewardsFadeColor(RAIDS_MENU_BORDER_COLOR, opacity), 1, 1, 1, 1);
}
