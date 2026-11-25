#ifndef RAIDS_MENU_H
#define RAIDS_MENU_H

#include "window.h"

#define RAIDS_MENU_BACKGROUND_COLOR     (0x80707070)
#define RAIDS_MENU_PANEL_COLOR          (RAIDS_MENU_OPTION_COLOR)
#define RAIDS_MENU_OPTION_COLOR         (0x803B3B3B)
#define RAIDS_MENU_POPUP_COLOR          (RAIDS_MENU_BACKGROUND_COLOR)
#define RAIDS_MENU_BORDER_COLOR         (0x80808080)
#define RAIDS_MENU_TITLE_COLOR          (RAIDS_MENU_FOOTER_COLOR)
#define RAIDS_MENU_FOOTER_COLOR         (0x8015136D)
#define RAIDS_MENU_SELECTION_COLOR      (0x6015136D)
#define RAIDS_MENU_SELECTION_BORDER_COLOR (0x80D0D0D0)
#define RAIDS_MENU_INACTIVE_SELECTION_COLOR (0x30383838)
#define RAIDS_MENU_TEXT_COLOR           (0x80FFFFFF)
#define RAIDS_MENU_SECONDARY_COLOR      (0x80B0B0B0)
#define RAIDS_MENU_WARNING_COLOR        (0x804040D0)
#define RAIDS_MENU_TRACK_COLOR          (0x80303030)
#define RAIDS_MENU_PROGRESS_COLOR       (0x801F1CA3)
#define RAIDS_MENU_HIGHLIGHT_COLOR      (0x808495CB)
#define RAIDS_MENU_BACKDROP_COLOR       (0x60000000)
#define RAIDS_MENU_SHADOW_COLOR         (0x40000000)

#define RAIDS_MENU_PADDING              (8)
#define RAIDS_MENU_SHADOW_OFFSET        (2)
#define RAIDS_MENU_SHADOW_GAP           (1)
#define RAIDS_MENU_LIST_SPACING         (1)
#define RAIDS_MENU_RAIL_WIDTH           (2)
#define RAIDS_MENU_TITLE_HEIGHT         (24)
#define RAIDS_MENU_FOOTER_HEIGHT        (16)
#define RAIDS_MENU_FOOTER_TEXT_SCALE    (0.7)
#define RAIDS_MENU_POPUP_PADDING        (12)
#define RAIDS_MENU_POPUP_TITLE_HEIGHT   (28)
#define RAIDS_MENU_POPUP_FOOTER_HEIGHT  (RAIDS_MENU_FOOTER_HEIGHT)
#define RAIDS_MENU_PROGRESS_HEIGHT      (6)
#define RAIDS_MENU_TEXT_SCROLL_CHARS_PER_SECOND (4)
#define RAIDS_MENU_TEXT_SCROLL_DELAY_MS  (1000)

// Drawing helpers do not change the supplied window or handle input/state.
// width and height describe the face
// reserve RAIDS_MENU_SHADOW_OFFSET beyond the right and bottom edges
void menuDrawShadowedBox(Window_t* window, float x, float y, float width, float height, u32 color);
// shadowOffset is the right/bottom reach; shadowGap is the space from the face
void menuDrawShadowedBoxEx(Window_t* window, float x, float y, float width, float height, u32 color, float shadowOffset, float shadowGap);
// minimumRowHeight includes the shadow; returned stride also includes the gap
float menuGetListRowStride(float height, float minimumRowHeight, int* count);
void menuDrawListRows(Window_t* window, float x, float y, float width, float rowHeight, float rowStride, int count);
void menuDrawPanelDivider(Window_t* window, float x, float y, float height);
void menuDrawFrame(Window_t* window, char* title, float titleHeight);
// Finish frames and popups after drawing their content.
// rail faces are centered on the frame edges
void menuDrawFrameBorder(Window_t* window);
// selection borders extend one pixel outside the supplied area
void menuDrawSelection(Window_t* window, float x, float y, float width, float height, int filled);
// Menu and submenu controls are left aligned; dialog controls are centered.
void menuDrawFooter(Window_t* window, char* buttons);
void menuDrawPopupFooter(Window_t* window, char* buttons);
void menuDrawPopupFrame(Window_t* window, char* title, u32 titleColor, char* buttons);
void menuDrawPopup(Window_t* parent, char* title, char* body, char* buttons, float width, float height);
void menuDrawBackdrop(Window_t* window);
// overflowing text scrolls forward without an ellipsis, then resets after endpoint pauses
// returns the current drawn width
float menuDrawFittedText(Window_t* window, float x, float y, float width, float scale, u32 color, char* text, enum TextAlign alignment);
// pass zero to keep overflowing text at the beginning with an ellipsis
float menuDrawFittedTextEx(Window_t* window, float x, float y, float width, float scale, u32 color, char* text, enum TextAlign alignment, int scroll);
void menuDrawProgressBar(Window_t* window, float x, float y, float width, double progress);
void menuDrawProgressBarEx(Window_t* window, float x, float y, float width, float height, double progress, u32 trackColor, u32 progressColor);

#endif // RAIDS_MENU_H
