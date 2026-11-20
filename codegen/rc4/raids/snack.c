#include <libdl/hud.h>
#include <libdl/player.h>
#include <libdl/string.h>
#include <libdl/ui.h>
#include "common.h"
#include "game.h"
#include "snack.h"
#include "utils.h"

#define SNACK_ITEM_MAX_COUNT (16)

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
void snackDrawDzo(int localPlayerIdx)
{
  // dzo's custom hud commands draw on the primary local player's screen
  if (localPlayerIdx != 0)
    return;

  Player* player = playerGetFromSlot(localPlayerIdx);
  u32 backgroundColor = player ? hudGetTeamColor(player->Team, 0) : 0x80FFFFFF;
  backgroundColor = (backgroundColor & 0x00FFFFFF) | 0x40000000;

  float maxWidth = 360;
  float paddingX = 8;
  float paddingY = 5;
  float border = 2;
  float scale = 0.9f;
  char* text = snackItems[0].Str;

  gfxHelperSetDrawTarget(COMMON_DRAW_TARGET_DZO);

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
  gfxHelperDrawBox(anchorX, 0, x, y, width, border, 0x80A1A1A1, TEXT_ALIGN_TOPLEFT, 0);
  gfxHelperDrawBox(anchorX, 0, x, y + boxHeight - border, width, border, 0x80A1A1A1, TEXT_ALIGN_TOPLEFT, 0);
  gfxHelperDrawBox(anchorX, 0, x, y + border, border, boxHeight - border * 2, 0x80A1A1A1, TEXT_ALIGN_TOPLEFT, 0);
  gfxHelperDrawBox(anchorX, 0, x + width - border, y + border, border, boxHeight - border * 2, 0x80A1A1A1, TEXT_ALIGN_TOPLEFT, 0);

  // this command carries the full message instead of the native popup's 64 bytes
  gfxHelperDrawTextWindow(anchorX, 0, 0, y + boxHeight * 0.5f, width - paddingX * 2,
    height, 0, 0, scale, 0x80FFFFFF, text, -1, TEXT_ALIGN_MIDDLECENTER, FONT_WINDOW_FLAGS_NO_SCISSOR);
  gfxHelperResetDrawTarget();
}

//--------------------------------------------------------------------------
void snackDrawForPlayer(int localPlayerIdx)
{
  if (PATCH_INTEROP->Client == CLIENT_TYPE_DZO)
  {
    snackDrawDzo(localPlayerIdx);
    return;
  }

  // keep the widget text valid when the queue advances after drawing
  safe_strcpy(snackText[localPlayerIdx], snackItems[0].Str, sizeof(snackText[localPlayerIdx]));

  // activate the native popup without formatting the snack into its small buffer
  uiMsgString(0x2400)[0] = 0;
  uiShowLowerPopup(localPlayerIdx, 0x2400);

  u32 canvas = hudGetCurrentCanvas();
  hudSetCurrentCanvas(localPlayerIdx);

  float width = 0;
  float height = 0;
  float maxWidth = 0;
  float unused = 0;

  // use the native font, wrapping, background, and border for the full message
  hudElementSetText(0xE0004, snackText[localPlayerIdx]);
  hudElementGetTextSize(0xE0004, &width, &height);
  hudElementGetScale(0xE0004, &maxWidth, &unused);
  hudElementSetScale(0xE0004, maxWidth, height);
  hudElementSetScale(0xE0005, width + 0.045f, height + 0.03f);
  hudElementSetScale(0xE0006, width + 0.045f, height + 0.03f);

  hudSetCurrentCanvas(canvas);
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

  // retire the current snack on the next tick so it remains valid while drawing
  if (snackItems[0].TicksAlive <= 0)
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
