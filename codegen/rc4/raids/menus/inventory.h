// keep inventory and weapon upgrader menu appearance and behavior in sync
// paired sources (relative to horizon-forge):
//   codegen/rc4/raids/menus/inventory.c and inventory.h
//   Assets/Maps/raids_hub/Source/rc4/upgrade.c and upgrade.h
// apply shared layout, rendering and input changes to both menus where appropriate
// preserve feature-specific differences such as upgrade details, popups and titles

#ifndef RAIDS_INVENTORY_H
#define RAIDS_INVENTORY_H

#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/math.h>
#include <libdl/time.h>
#include <libdl/player.h>
#include <libdl/math3d.h>
#include "bank/bank.h"
#include "window.h"

#define INVENTORY_TAB_COUNT                         (WEAPON_SLOT_COUNT)
#define INVENTORY_TAB_MISC                          (0)
#define INVENTORY_MISC_SPRITE_ID                    (114)
#define INVENTORY_TAB_SPRITE_PADDING                (8)

#define INVENTORY_NOTIFY_SPRITE_ID                  (88) // star
#define INVENTORY_NOTIFY_NEW_COLOR                  (0x80FF4000)
#define INVENTORY_NOTIFY_FAV_COLOR                  (0x8000FFFF)
#define INVENTORY_EQUIPPED_COLOR                    (0x4000C0C0) // yellow
#define INVENTORY_CONSUMABLE_ACTIVE_COLOR           (INVENTORY_EQUIPPED_COLOR)
#define INVENTORY_CONSUMABLE_DIALOG_WIDTH           (320)
#define INVENTORY_CONSUMABLE_DIALOG_HEIGHT          (144)

#define INVENTORY_DRAW_CENTER_X                     (SCREEN_WIDTH / 2.0)
#define INVENTORY_DRAW_CENTER_Y                     (SCREEN_HEIGHT / 2.0)
#define INVENTORY_DRAW_FULL_W                       (SCREEN_WIDTH - 100)
#define INVENTORY_DRAW_FULL_H                       (SCREEN_HEIGHT - 170)
#define INVENTORY_DRAW_FRAME_BORDER_W               (2)

#define INVENTORY_DRAW_WEAPONS_DIM                  (8)
#define INVENTORY_DRAW_WEAPONS_M                    (4)
#define INVENTORY_DRAW_WEAPONS_W                    (INVENTORY_DRAW_FULL_W / 2.0)
#define INVENTORY_DRAW_WEAPONS_H                    (INVENTORY_DRAW_WEAPONS_W)

#define INVENTORY_DRAW_INFO_W                       (INVENTORY_DRAW_FULL_W - (INVENTORY_DRAW_WEAPONS_W))
#define INVENTORY_DRAW_INFO_H                       (INVENTORY_DRAW_INFO_W)

enum InventorySort
{
  INVENTORY_SORT_RARITY = 0,
  INVENTORY_SORT_PROFICIENCY,
  INVENTORY_SORT_FAVORITES,
  INVENTORY_SORT_COUNT,
};

typedef struct InventoryDrawState
{
  int SelectedIdx;
  int FilterIdx;
  int PageIdx;
  int SortIdx;
  char ShowSellDialog;
  char ShowConsumeDialog;
} InventoryDrawState_t;

void inventoryOpen(void);
void inventoryClose(void);
void inventorySetFilter(int filter);
void inventoryFrameTick(void);
void inventoryTick(void);
void inventoryInit(void);
void inventoryDrawConsumeDialog(Window_t* window, RaidsInventoryItem_t* item);
u32 inventoryGetWeaponModCompareColor(RaidsInventoryItem_t* selectedItem, RaidsInventoryItem_t* baseItem);
void inventoryFormatWeaponMod(char* buf, int bufSize, RaidsInventoryItem_t* item, float width);
void inventoryDrawItemMarkers(Window_t* window, RaidsInventoryItem_t* item, u32 borderColor);

#endif // RAIDS_INVENTORY_H
