#include <libdl/game.h>
#include <libdl/graphics.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/time.h>

#include "menus/menu.h"

//--------------------------------------------------------------------------
float menuDrawFittedText(Window_t* window, float x, float y, float width, float scale, u32 color, char* text, enum TextAlign alignment)
{
  return menuDrawFittedTextEx(window, x, y, width, scale, color, text, alignment, 1);
}

//--------------------------------------------------------------------------
float menuDrawFittedTextEx(Window_t* window, float x, float y, float width, float scale, u32 color, char* text, enum TextAlign alignment, int scroll)
{
  if (width <= 0) return 0;

  if (gfxGetFontWidth(text, -1, scale) <= width) {
    windowDrawText(window, TEXT_ALIGN_TOPLEFT, x, y, scale, color, text, -1, alignment);
    return gfxGetFontWidth(text, -1, scale);
  }

  char buf[128];
  int textLength = strlen(text);
  int endOffset = textLength;
  int offset = 0;
  if (scroll) {
    // stop at the first suffix that fits
    while (endOffset > 0 && textLength - endOffset < (int)sizeof(buf) - 1
      && gfxGetFontWidth(text + endOffset - 1, -1, scale) <= width) --endOffset;

    // all labels use the game clock without storing per-label state
    // endpoint pauses replace the normal character step delay
    int travelMs = ((endOffset - 1) * TIME_SECOND + RAIDS_MENU_TEXT_SCROLL_CHARS_PER_SECOND - 1) / RAIDS_MENU_TEXT_SCROLL_CHARS_PER_SECOND;
    int phase = (u32)gameGetTime() % (2 * RAIDS_MENU_TEXT_SCROLL_DELAY_MS + travelMs);
    if (phase < RAIDS_MENU_TEXT_SCROLL_DELAY_MS) {
      offset = 0;
    } else if (phase < RAIDS_MENU_TEXT_SCROLL_DELAY_MS + travelMs) {
      offset = 1 + (phase - RAIDS_MENU_TEXT_SCROLL_DELAY_MS) * RAIDS_MENU_TEXT_SCROLL_CHARS_PER_SECOND / TIME_SECOND;
    } else {
      offset = endOffset;
    }
  }

  float dotsWidth = scroll ? 0 : gfxGetFontWidth("...", -1, scale);
  int showDots = !scroll && dotsWidth <= width;
  int length = textLength - offset;
  int maxLength = sizeof(buf) - 1 - (showDots ? 3 : 0);
  if (length > maxLength) length = maxLength;
  while (length > 0 && gfxGetFontWidth(text + offset, length, scale) + (showDots ? dotsWidth : 0) > width) --length;
  snprintf(buf, sizeof(buf), "%.*s%s", length, text + offset, showDots ? "..." : "");
  windowDrawText(window, TEXT_ALIGN_TOPLEFT, x, y, scale, color, buf, -1, alignment);
  return gfxGetFontWidth(buf, -1, scale);
}

//--------------------------------------------------------------------------
void menuDrawShadowedBoxEx(Window_t* window, float x, float y, float width, float height, u32 color, float shadowOffset, float shadowGap)
{
  const float thickness = shadowOffset - shadowGap;

  // separate shadow strips avoid darkening the face
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, x, y, width, height, color, TEXT_ALIGN_TOPLEFT);
  if (thickness <= 0) return;
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, x + width + shadowGap, y + shadowOffset,
    thickness, height - thickness, RAIDS_MENU_SHADOW_COLOR, TEXT_ALIGN_TOPLEFT);
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, x + shadowOffset, y + height + shadowGap,
    width, thickness, RAIDS_MENU_SHADOW_COLOR, TEXT_ALIGN_TOPLEFT);
}

//--------------------------------------------------------------------------
void menuDrawShadowedBox(Window_t* window, float x, float y, float width, float height, u32 color)
{
  menuDrawShadowedBoxEx(window, x, y, width, height, color, RAIDS_MENU_SHADOW_OFFSET, RAIDS_MENU_SHADOW_GAP);
}

//--------------------------------------------------------------------------
float menuGetListRowStride(float height, float minimumRowHeight, int* count)
{
  // fit whole rows including their shadows and the gaps between them
  *count = (height + RAIDS_MENU_LIST_SPACING) / (minimumRowHeight + RAIDS_MENU_LIST_SPACING);
  if (*count < 1) *count = 1;
  return (height + RAIDS_MENU_LIST_SPACING) / *count;
}

//--------------------------------------------------------------------------
void menuDrawListRows(Window_t* window, float x, float y, float width, float rowHeight, float rowStride, int count)
{
  // backgrounds do not add selectable items
  int i;
  for (i = 0; i < count; ++i)
    menuDrawShadowedBox(window, x, y + i*rowStride, width, rowHeight, RAIDS_MENU_OPTION_COLOR);
}

//--------------------------------------------------------------------------
void menuDrawPanelDivider(Window_t* window, float x, float y, float height)
{
  menuDrawShadowedBox(window, x, y, 1, height, RAIDS_MENU_BORDER_COLOR);
}

//--------------------------------------------------------------------------
void menuDrawOutline(Window_t* window, float x, float y, float width, float height, u32 color)
{
  if (width <= 0 || height <= 0) return;

  int i;
  for (i = 0; i < 2; ++i) {
    windowDrawBox(window, TEXT_ALIGN_TOPLEFT, i ? x + width : x - 1, y, 1, height, color, TEXT_ALIGN_TOPLEFT);
    windowDrawBox(window, TEXT_ALIGN_TOPLEFT, x - 1, i ? y + height : y - 1, width + 2, 1, color, TEXT_ALIGN_TOPLEFT);
  }
}

//--------------------------------------------------------------------------
void menuDrawFrameBorder(Window_t* window)
{
  // leave the corners open and center rail faces on the frame edges
  const float halfRailWidth = RAIDS_MENU_RAIL_WIDTH * 0.5f;
  int i;
  for (i = 0; i < 2; ++i) {
    menuDrawShadowedBoxEx(window, i*window->Width - halfRailWidth, RAIDS_MENU_PADDING,
      RAIDS_MENU_RAIL_WIDTH, window->Height - 2*RAIDS_MENU_PADDING, RAIDS_MENU_BORDER_COLOR, 1, 0);
    menuDrawShadowedBoxEx(window, RAIDS_MENU_PADDING, i*window->Height - halfRailWidth,
      window->Width - 2*RAIDS_MENU_PADDING, RAIDS_MENU_RAIL_WIDTH, RAIDS_MENU_BORDER_COLOR, 1, 0);
  }
}

//--------------------------------------------------------------------------
void menuDrawSelection(Window_t* window, float x, float y, float width, float height, int filled)
{
  if (filled)
    windowDrawBox(window, TEXT_ALIGN_TOPLEFT, x, y, width, height, RAIDS_MENU_SELECTION_COLOR, TEXT_ALIGN_TOPLEFT);
  menuDrawOutline(window, x, y, width, height, RAIDS_MENU_SELECTION_BORDER_COLOR);
}

//--------------------------------------------------------------------------
void menuDrawTitleBar(Window_t* window, float titleHeight)
{
  menuDrawShadowedBox(window, 4, 3, window->Width - 8, titleHeight - 6, RAIDS_MENU_TITLE_COLOR);
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, RAIDS_MENU_PADDING, titleHeight - 1, window->Width - 2*RAIDS_MENU_PADDING, 1, RAIDS_MENU_BORDER_COLOR, TEXT_ALIGN_TOPLEFT);
}

//--------------------------------------------------------------------------
void menuDrawFrame(Window_t* window, char* title, float titleHeight)
{
  windowFill(window, RAIDS_MENU_BACKGROUND_COLOR);
  menuDrawTitleBar(window, titleHeight);
  menuDrawFittedText(window, window->Width * 0.5, titleHeight * 0.5, window->Width - 2*RAIDS_MENU_PADDING, 1.1, RAIDS_MENU_TEXT_COLOR, title, TEXT_ALIGN_MIDDLECENTER);
}

//--------------------------------------------------------------------------
void menuDrawFooter(Window_t* window, char* buttons)
{
  menuDrawShadowedBox(window, 4, 1, window->Width - 8, window->Height - 3, RAIDS_MENU_FOOTER_COLOR);
  menuDrawFittedText(window, RAIDS_MENU_PADDING, window->Height * 0.5, window->Width - 2*RAIDS_MENU_PADDING,
    RAIDS_MENU_FOOTER_TEXT_SCALE, RAIDS_MENU_TEXT_COLOR, buttons, TEXT_ALIGN_MIDDLELEFT);
}

//--------------------------------------------------------------------------
void menuDrawPopupFooter(Window_t* window, char* buttons)
{
  menuDrawShadowedBox(window, 4, 1, window->Width - 8, window->Height - 3, RAIDS_MENU_FOOTER_COLOR);
  menuDrawFittedText(window, window->Width * 0.5, window->Height * 0.5, window->Width - 2*RAIDS_MENU_PADDING,
    RAIDS_MENU_FOOTER_TEXT_SCALE, RAIDS_MENU_TEXT_COLOR, buttons, TEXT_ALIGN_MIDDLECENTER);
}

//--------------------------------------------------------------------------
void menuDrawPopupFrame(Window_t* window, char* title, u32 titleColor, char* buttons)
{
  const float padding = RAIDS_MENU_POPUP_PADDING;
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, 3, 3, window->Width, window->Height, RAIDS_MENU_BACKDROP_COLOR, TEXT_ALIGN_TOPLEFT);
  windowFill(window, RAIDS_MENU_POPUP_COLOR);
  menuDrawTitleBar(window, RAIDS_MENU_POPUP_TITLE_HEIGHT);
  menuDrawFittedText(window, window->Width * 0.5, 8, window->Width - 2*padding, 0.95, titleColor, title, TEXT_ALIGN_TOPCENTER);

  Window_t footerWindow;
  windowCreateFrom(&footerWindow, window, 0, 0, window->Width, RAIDS_MENU_POPUP_FOOTER_HEIGHT, TEXT_ALIGN_BOTTOMCENTER);
  menuDrawPopupFooter(&footerWindow, buttons);
}

//--------------------------------------------------------------------------
void menuDrawBackdrop(Window_t* window)
{
  windowFill(window, RAIDS_MENU_BACKDROP_COLOR);
}

//--------------------------------------------------------------------------
void menuDrawPopup(Window_t* parent, char* title, char* body, char* buttons, float width, float height)
{
  const float padding = RAIDS_MENU_POPUP_PADDING;
  const float bodyY = RAIDS_MENU_POPUP_TITLE_HEIGHT + padding;
  Window_t window;
  Window_t bodyWindow;
  menuDrawBackdrop(parent);
  windowCreateFrom(&window, parent, 0, 0, width, height, TEXT_ALIGN_MIDDLECENTER);
  menuDrawPopupFrame(&window, title, RAIDS_MENU_TEXT_COLOR, buttons);
  windowCreateFrom(&bodyWindow, &window, padding, bodyY, width - 2*padding, height - bodyY - RAIDS_MENU_POPUP_FOOTER_HEIGHT - padding, TEXT_ALIGN_TOPLEFT);
  if (body) {
    menuDrawShadowedBox(&bodyWindow, -4, -4, bodyWindow.Width + 8, bodyWindow.Height + 8, RAIDS_MENU_OPTION_COLOR);
    windowDrawTextWindow(&bodyWindow, TEXT_ALIGN_TOPLEFT, 0, 0, 0.7, RAIDS_MENU_TEXT_COLOR, body, -1, TEXT_ALIGN_TOPLEFT);
  }
  menuDrawFrameBorder(&window);
}

//--------------------------------------------------------------------------
void menuDrawProgressBarEx(Window_t* window, float x, float y, float width, float height, double progress, u32 trackColor, u32 progressColor)
{
  if (width <= 2 || height <= 2) return;
  if (progress < 0) progress = 0;
  if (progress > 1) progress = 1;

  // keep the one-pixel frame inside the supplied bounds
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, x, y, width, height, RAIDS_MENU_BORDER_COLOR, TEXT_ALIGN_TOPLEFT);
  windowDrawBox(window, TEXT_ALIGN_TOPLEFT, x + 1, y + 1, width - 2, height - 2, trackColor, TEXT_ALIGN_TOPLEFT);
  if (progress > 0)
    windowDrawBox(window, TEXT_ALIGN_TOPLEFT, x + 1, y + 1, (width - 2) * progress, height - 2, progressColor, TEXT_ALIGN_TOPLEFT);
}

//--------------------------------------------------------------------------
void menuDrawProgressBar(Window_t* window, float x, float y, float width, double progress)
{
  menuDrawProgressBarEx(window, x, y, width, RAIDS_MENU_PROGRESS_HEIGHT, progress, RAIDS_MENU_TRACK_COLOR, RAIDS_MENU_PROGRESS_COLOR);
}
