#include <libdl/hud.h>
#include <libdl/player.h>
#include <libdl/string.h>
#include <libdl/ui.h>
#include "common.h"
#include "game.h"
#include "snack.h"
#include "utils.h"

#define SNACK_ITEM_MAX_COUNT (16)
#define SNACK_FADE_TICKS (25)

struct RaidsSnackItem
{
  int TicksAlive;
  char DisplayForLocalPlayerIdx;
  char Str[384];
};

struct RaidsSnackItem snackItems[SNACK_ITEM_MAX_COUNT];
char snackText[2][sizeof(snackItems[0].Str)];
int snackItemsCount;

//--------------------------------------------------------------------------
void snackPop(void)
{
  memmove(&snackItems[0], &snackItems[1], sizeof(struct RaidsSnackItem) * (SNACK_ITEM_MAX_COUNT - 1));
  memset(&snackItems[SNACK_ITEM_MAX_COUNT - 1], 0, sizeof(struct RaidsSnackItem));

  if (snackItemsCount)
    --snackItemsCount;
}

//--------------------------------------------------------------------------
void snackPush(char* str, int ticksAlive, int localPlayerIdx)
{
  if (!str) return;

  // discard the oldest notification when the queue is full
  if (snackItemsCount >= SNACK_ITEM_MAX_COUNT)
    snackPop();

  safe_strcpy(snackItems[snackItemsCount].Str, str, sizeof(snackItems[snackItemsCount].Str));
  snackItems[snackItemsCount].TicksAlive = ticksAlive;
  snackItems[snackItemsCount].DisplayForLocalPlayerIdx = localPlayerIdx;
  ++snackItemsCount;
}

//--------------------------------------------------------------------------
void snackDrawForPlayer(int localPlayerIdx)
{
  // dzo's custom hud commands draw on the primary local player's screen
  // and raids only supports a single client
  if (localPlayerIdx != 0)
    return;

  Player* player = playerGetFromSlot(localPlayerIdx);
  // native lower popups lose 0.04 opacity per tick after their last refresh
  float opacity = clamp(1.0f + (float)snackItems[0].TicksAlive / SNACK_FADE_TICKS, 0, 1);
  u32 alpha = (u32)(0x80 * opacity);
  u32 textColor = (alpha << 24) | 0x00FFFFFF;
  u32 borderColor = (alpha << 24) | 0x00A1A1A1;
  u32 backgroundColor = player ? hudGetTeamColor(player->Team, 0) : 0x80FFFFFF;
  backgroundColor = (backgroundColor & 0x00FFFFFF) | ((u32)(0x40 * opacity) << 24);

  float maxWidth = 360;
  float paddingX = 8;
  float paddingY = 5;
  float border = 2;
  float scale = 0.9f;
  char* text = snackItems[0].Str;

  gfxHelperSetDrawTarget(COMMON_DRAW_TARGET_BOTH);

  // fit the frame to the wrapped text instead of reserving the maximum width
  struct FontWindow fontWindow = {
    .windowLeft = 0,
    .windowRight = maxWidth - paddingX * 2,
    .windowTop = 0,
    .windowBottom = SCREEN_HEIGHT,
    .maxWidth = maxWidth - paddingX * 2,
    .maxHeight = SCREEN_HEIGHT,
    .lineSpacing = 16 * scale,
    .flags = FONT_WINDOW_FLAGS_NO_DRAW | FONT_WINDOW_FLAGS_NO_SCISSOR,
    .shadowOffsetX = 1,
    .shadowOffsetY = 1
  };
  gfxScreenSpaceTextWindow(&fontWindow, scale, scale, 0x80FFFFFF, text, -1, 0x80000000);

  float width = fontWindow.maxWidth + paddingX * 2;
  float height = fontWindow.maxHeight;
  float anchorX = SCREEN_WIDTH * 0.5f;
  float x = -width * 0.5f;
  float y = SCREEN_HEIGHT - 58 - height - paddingY * 2;
  float boxHeight = height + paddingY * 2;

  // match the lower popup's translucent team background and gray frame
  gfxHelperDrawBox(anchorX, 0, x, y, width, boxHeight, backgroundColor, TEXT_ALIGN_TOPLEFT, 0);
  gfxHelperDrawBox(anchorX, 0, x, y, width, border, borderColor, TEXT_ALIGN_TOPLEFT, 0);
  gfxHelperDrawBox(anchorX, 0, x, y + boxHeight - border, width, border, borderColor, TEXT_ALIGN_TOPLEFT, 0);
  gfxHelperDrawBox(anchorX, 0, x, y + border, border, boxHeight - border * 2, borderColor, TEXT_ALIGN_TOPLEFT, 0);
  gfxHelperDrawBox(anchorX, 0, x + width - border, y + border, border, boxHeight - border * 2, borderColor, TEXT_ALIGN_TOPLEFT, 0);

  // keep the measured wrap width; shrinking it to the rounded text width can reflow lines
  // centered text still fits the frame sized from the measured bounds
  gfxHelperDrawTextWindow(anchorX, 0, 0, y + boxHeight * 0.5f, maxWidth - paddingX * 2,
    height, 0, 0, scale, textColor, text, -1, TEXT_ALIGN_MIDDLECENTER, FONT_WINDOW_FLAGS_NO_SCISSOR);
  gfxHelperResetDrawTarget();
}

//--------------------------------------------------------------------------
void snackDraw(void)
{
  if (!MapConfig.State || MapConfig.State->GameOver || snackItemsCount <= 0)
    return;

  if (snackItems[0].DisplayForLocalPlayerIdx <= 0)
    snackDrawForPlayer(0);
  if (snackItems[0].DisplayForLocalPlayerIdx < 0 || snackItems[0].DisplayForLocalPlayerIdx == 1)
    snackDrawForPlayer(1);
}

//--------------------------------------------------------------------------
void snackTick(void)
{
  if (!MapConfig.State || MapConfig.State->GameOver || snackItemsCount <= 0)
    return;

  // keep the current snack through its fade before advancing the queue
  if (snackItems[0].TicksAlive <= -SNACK_FADE_TICKS)
    snackPop();
  if (snackItemsCount > 0)
    --snackItems[0].TicksAlive;
}

//--------------------------------------------------------------------------
void snackInit(void)
{
  memset(snackItems, 0, sizeof(snackItems));
  memset(snackText, 0, sizeof(snackText));
  snackItemsCount = 0;
}
