// keep inventory and weapon upgrader menu appearance and behavior in sync
// paired sources (relative to horizon-forge):
//   codegen/rc4/raids/menus/inventory.c and inventory.h
//   Assets/Maps/raids_hub/Source/rc4/upgrade.c and upgrade.h
// apply shared layout, rendering and input changes to both menus where appropriate
// preserve feature-specific differences such as upgrade details, popups and titles

#include <libdl/stdio.h>
#include <libdl/game.h>
#include <libdl/collision.h>
#include <libdl/stdlib.h>
#include <libdl/color.h>
#include <libdl/moby.h>
#include <libdl/sound.h>
#include <libdl/random.h>
#include <libdl/utils.h>
#include <libdl/net.h>
#include <libdl/ui.h>
#include <libdl/string.h>
#include <libdl/hud.h>
#include <libdl/graphics.h>
#include <libdl/pad.h>
#include "utils.h"
#include "game.h"
#include "window.h"
#include "menus/menu.h"
#include "bank/bank.h"
#include "bank/bankconsumables.h"
#include "menus/inventory.h"
#include "menus/settings.h"
#include "common.h"
#include "mobys/holoshield.h"
#include "classes/skills.h"
#include "interop.h"

#define INVENTORY_COMPARISON_VALUE_WIDTH (79)

enum InventoryItemAction
{
  INVENTORY_ITEM_ACTION_NONE = 0,
  INVENTORY_ITEM_ACTION_SELL,
  INVENTORY_ITEM_ACTION_FAV,
  INVENTORY_ITEM_ACTION_SELECT,
};

extern struct RaidsState State;
extern u32 bankRarityColors[];
extern u32 bankPaintColors[];
extern char bankRarityCode[];
RaidsPlayerInventoryPage_t inventoryPage = {};
RaidsInventoryItem_t inventoryConsumeItem;
long inventoryConsumableRefreshTime;
char inventorySellDialogFooter[] = "\x10 SELL        \x12 CANCEL";

InventoryDrawState_t inventoryDrawState = {
  .SelectedIdx = 0,
  .FilterIdx = 1,
  .SortIdx = INVENTORY_SORT_FAVORITES,
  .ShowSellDialog = 0,
};

char* inventoryRarityNames[] = {
  [RAIDS_ITEM_RARITY_COMMON] "Common",
  [RAIDS_ITEM_RARITY_UNCOMMON] "Uncommon",
  [RAIDS_ITEM_RARITY_RARE] "Rare",
  [RAIDS_ITEM_RARITY_LEGENDARY] "Legendary",
  [RAIDS_ITEM_RARITY_MYTHIC] "Mythic"
};

char* inventoryWeaponModLevels[] = {
  [RAIDS_ITEM_RARITY_COMMON] "I",
  [RAIDS_ITEM_RARITY_UNCOMMON] "II",
  [RAIDS_ITEM_RARITY_RARE] "III",
  [RAIDS_ITEM_RARITY_LEGENDARY] "IV",
  [RAIDS_ITEM_RARITY_MYTHIC] "V"
};

char* inventoryPaintNames[] = {
  "None",
  "Blue",
  "Red",
  "Green",
  "Orange",
  "Yellow",
  "Purple",
  "Aqua",
  "Pink",
  "Olive",
  "Maroon",
};

char* inventoryPaintSpecialNames[] = {
  "None",
  "Glow",
  "Ghost",
  "Glow Ghost"
};

char* inventoryModNames[] = {
  [RAIDS_WEAPON_MOD_NONE] "None",
  [RAIDS_WEAPON_MOD_NAPALM] "Napalm",
  [RAIDS_WEAPON_MOD_TIME_BOMB] "Time Bomb",
  [RAIDS_WEAPON_MOD_FREEZE] "Freeze",
  [RAIDS_WEAPON_MOD_MINI_BOMB] "Mini Bomb",
  [RAIDS_WEAPON_MOD_MORPH] "Morph",
  [RAIDS_WEAPON_MOD_BRAINWASH] "Brainwash",
  [RAIDS_WEAPON_MOD_ACID] "Acid",
  [RAIDS_WEAPON_MOD_SHOCK] "Shock",
  [RAIDS_WEAPON_MOD_WILL_O_WISP] "Will-O-Wisp",
  [RAIDS_WEAPON_MOD_LIGHTFOOT] "Lightfoot",
  [RAIDS_WEAPON_MOD_SLAG] = "Slag",
};

char inventoryAlphaModSpriteIds[] = {
  [ALPHA_MOD_SPEED] 52,
  [ALPHA_MOD_AMMO] 38,
  [ALPHA_MOD_AIMING] 37,
  [ALPHA_MOD_IMPACT] 44,
  [ALPHA_MOD_AREA] 39,
  [ALPHA_MOD_XP] 41,
  [ALPHA_MOD_JACKPOT] 46,
  [ALPHA_MOD_NANOLEECH] 48,
};

char inventoryWeaponSpriteIds[] = {
  [WEAPON_SLOT_WRENCH] 111,
  [WEAPON_SLOT_VIPERS] 24,
  [WEAPON_SLOT_MAGMA_CANNON] 28,
  [WEAPON_SLOT_ARBITER] 27,
  [WEAPON_SLOT_FUSION_RIFLE] 29,
  [WEAPON_SLOT_MINE_LAUNCHER] 25,
  [WEAPON_SLOT_B6] 21,
  [WEAPON_SLOT_OMNI_SHIELD] 22,
  [WEAPON_SLOT_FLAIL] 23,
};

//--------------------------------------------------------------------------
int inventoryGetHasInventoryPage(void)
{
  return inventoryPage.HasFlag && inventoryPage.Filter == inventoryDrawState.FilterIdx && inventoryPage.Page == inventoryDrawState.PageIdx
    && inventoryPage.Sort == INVENTORY_SORT_FAVORITES;
}

//--------------------------------------------------------------------------
int inventoryHasPendingInventoryPageRequest(void)
{
  long dtMs = (timerGetSystemTime() - inventoryPage.LastRequestTime) / SYSTEM_TIME_TICKS_PER_MS;
  return inventoryPage.LastRequestTime && dtMs < (2*TIME_SECOND);
}

//--------------------------------------------------------------------------
int inventoryGetPageCount(void)
{
  int filter = inventoryDrawState.FilterIdx;
  if (filter < 0 || filter >= COUNT_OF(inventoryPage.TotalByFilter)) return 1;

  int count = (inventoryPage.TotalByFilter[filter] + BANK_MAX_ITEMS - 1) / BANK_MAX_ITEMS;
  return count > 0 ? count : 1;
}

//--------------------------------------------------------------------------
RaidsInventoryItem_t* inventoryGetLocalItem(int index)
{
  if (!inventoryGetHasInventoryPage()) return NULL;
  if (index < 0) return NULL;
  if (index >= BANK_MAX_ITEMS) return NULL;

  RaidsInventoryItem_t* item = &inventoryPage.Items[index];
  if (!item->Type) return NULL;
  if (bankItemIsConsumable(item) && bankGetHasConsumables() && !bankGetConsumableCount(item->MiscData.Type)
      && !bankGetConsumableRemainingMs(item->MiscData.Type)) return NULL;

  return item;
}

//--------------------------------------------------------------------------
void inventorySaveState(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  struct RaidsInventoryMenuState* saved = &state->InventoryMenu;
  saved->SelectedIdx = inventoryDrawState.SelectedIdx;
  saved->FilterIdx = inventoryDrawState.FilterIdx;
  saved->PageIdx = inventoryDrawState.PageIdx;
  saved->SortIdx = INVENTORY_SORT_FAVORITES;
  saved->HasState = 1;
}

//--------------------------------------------------------------------------
void inventoryRestoreState(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  struct RaidsInventoryMenuState* saved = &state->InventoryMenu;
  inventoryDrawState.SelectedIdx = 0;
  inventoryDrawState.FilterIdx = 1;
  inventoryDrawState.PageIdx = 0;
  inventoryDrawState.SortIdx = INVENTORY_SORT_FAVORITES;
  if (!saved->HasState) return;

  if (saved->SelectedIdx >= 0 && saved->SelectedIdx < BANK_MAX_ITEMS)
    inventoryDrawState.SelectedIdx = saved->SelectedIdx;
  if (saved->FilterIdx >= 0 && saved->FilterIdx < INVENTORY_TAB_COUNT)
    inventoryDrawState.FilterIdx = saved->FilterIdx;
  if (saved->PageIdx >= 0)
    inventoryDrawState.PageIdx = saved->PageIdx;
}

//--------------------------------------------------------------------------
void inventoryRequestPage(void)
{
  inventorySaveState();
  bankRequestInventoryFromServer(&inventoryPage, inventoryDrawState.FilterIdx, inventoryDrawState.PageIdx,
    INVENTORY_SORT_FAVORITES);
}

//--------------------------------------------------------------------------
void inventoryOpen(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  if (shouldCloseMenu()) return;
  if (state->MenuOpen != RAIDS_CUSTOM_MENU_NONE) return;

  inventoryRestoreState();
  state->MenuOpen = RAIDS_CUSTOM_MENU_INVENTORY;
  inventoryDrawState.ShowSellDialog = 0;
  inventoryDrawState.ShowConsumeDialog = 0;
  memset(&inventoryConsumeItem, 0, sizeof(inventoryConsumeItem));
  inventoryConsumableRefreshTime = timerGetSystemTime();
  bankRequestConsumables();
  inventoryRequestPage();
  padDisableInput();
  uiPlaySound(UI_SOUND_ID_OPEN_MENU, 0);
}

//--------------------------------------------------------------------------
void inventoryClose(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  if (state->MenuOpen != RAIDS_CUSTOM_MENU_INVENTORY) return;
  
  inventorySaveState();
  state->MenuOpen = RAIDS_CUSTOM_MENU_NONE;
  restoreInputAfterMenu();
  //bankSendInventoryToServer();
}

//--------------------------------------------------------------------------
u32 inventoryDrawGetCompareColor(int compare)
{
  if (compare < 0) return 0x800000FF; // red
  if (compare == 0) return RAIDS_MENU_TEXT_COLOR; // white
  return 0x8000FFFF; // yellow
}

//--------------------------------------------------------------------------
u32 inventoryGetWeaponModCompareColor(RaidsInventoryItem_t* selectedItem, RaidsInventoryItem_t* baseItem)
{
  if (!selectedItem || !baseItem) return RAIDS_MENU_TEXT_COLOR;

  int selectedRarity = selectedItem->WeaponData.ModType != RAIDS_WEAPON_MOD_NONE ? (int)bankGetRarityFromQuality(selectedItem->WeaponData.ModQuality) : -1;
  int baseRarity = baseItem->WeaponData.ModType != RAIDS_WEAPON_MOD_NONE ? (int)bankGetRarityFromQuality(baseItem->WeaponData.ModQuality) : -1;
  return inventoryDrawGetCompareColor(selectedRarity - baseRarity);
}

//--------------------------------------------------------------------------
void inventoryDrawComparisonRow(Window_t* window, char* label, char* equipped, char* selected, u32 selectedColor, int hasComparison)
{
  const u32 textColor = RAIDS_MENU_TEXT_COLOR;
  const float padding = 8;
  const float valueWidth = INVENTORY_COMPARISON_VALUE_WIDTH;
  const float gutter = 8;
  float labelWidth = window->Width - 2*padding - 2*valueWidth - 2*gutter;
  float selectedRight = window->Width - padding;
  float equippedRight = selectedRight - valueWidth - gutter;

  menuDrawFittedText(window, padding, 2, labelWidth, 0.7, textColor, label, TEXT_ALIGN_TOPLEFT);
  if (hasComparison)
    menuDrawFittedText(window, equippedRight, 2, valueWidth, 0.7, textColor, equipped, TEXT_ALIGN_TOPRIGHT);
  menuDrawFittedText(window, selectedRight, 2, valueWidth, 0.7, selectedColor, selected, TEXT_ALIGN_TOPRIGHT);
  windowMove(window, 0, 14);
}

//--------------------------------------------------------------------------
void inventoryFormatWeaponMod(char* buf, int bufSize, RaidsInventoryItem_t* item, float width)
{
  char* name = inventoryModNames[item->WeaponData.ModType];
  if (item->WeaponData.ModType == RAIDS_WEAPON_MOD_NONE) {
    snprintf(buf, bufSize, "%s", name);
    return;
  }

  int rarity = bankGetRarityFromQuality(item->WeaponData.ModQuality);
  char* level = inventoryWeaponModLevels[rarity];
  int nameLength = strlen(name);
  snprintf(buf, bufSize, "%s %s", name, level);
  // shorten only the name so the mod level stays visible
  while (nameLength > 0 && gfxGetFontWidth(buf, -1, 0.7) > width)
    snprintf(buf, bufSize, "%.*s... %s", --nameLength, name, level);
}

//--------------------------------------------------------------------------
void inventoryDrawItemMarkers(Window_t* window, RaidsInventoryItem_t* item, u32 borderColor)
{
  // status and focus borders share the inside cell edges
  if (borderColor) {
    u32 color = (borderColor & 0x00FFFFFF) | 0x80000000;
    int i;
    for (i = 0; i < 2; ++i) {
      windowDrawBox(window, TEXT_ALIGN_TOPLEFT, i ? window->Width - 1 : 0, 0,
        1, window->Height, color, TEXT_ALIGN_TOPLEFT);
      windowDrawBox(window, TEXT_ALIGN_TOPLEFT, 1, i ? window->Height - 1 : 0,
        window->Width - 2, 1, color, TEXT_ALIGN_TOPLEFT);
    }
  }

  // the other corners show notify, paint and mod
  int equipRestricted = bankItemIsWeapon(item) && (
    (bankGetHasAccount() && item->WeaponData.Proficiency > bankGetWeaponProficiency()) ||
    (bankGetHasEquippedClassProgress() && !bankCanUseItem(item)));
  if (equipRestricted) {
    windowDrawBox(window, TEXT_ALIGN_TOPLEFT, 2, 2, 10, 10, 0x80000000, TEXT_ALIGN_TOPLEFT);
    windowDrawText(window, TEXT_ALIGN_TOPLEFT, 7, 2, 0.6, RAIDS_MENU_WARNING_COLOR, "!", -1, TEXT_ALIGN_TOPCENTER);
  }
}

//--------------------------------------------------------------------------
void inventoryDrawSpinner(Window_t* drawWindow)
{
  gfxSetupGifPaging(0);

  float x = -16; // middle align (16*(3-1))/2
  float t = (int)(4*fastmodf(gameGetTime() / 1000.0, 1.0));
  int i = 0;
  while (i < t) {
    windowDrawSprite(drawWindow, TEXT_ALIGN_MIDDLECENTER, x, 0, 16, 16, 80, RAIDS_MENU_TEXT_COLOR, TEXT_ALIGN_MIDDLECENTER);
    //gfxHelperDrawSprite(UPGRADE_DRAW_CENTER_X, UPGRADE_DRAW_CENTER_Y, x, y, 16, 16, 64, 64, 80, RAIDS_MENU_TEXT_COLOR, TEXT_ALIGN_MIDDLECENTER, 0);
    ++i;
    x += 16;
  }
  
  gfxDoGifPaging();
}

//--------------------------------------------------------------------------
void inventoryGetSelectedItemInteraction(int* canSell, int* alreadyEquipped, int* canEquip, int* tooStrong)
{
  RaidsInventoryItem_t* selectedItem = inventoryGetLocalItem(inventoryDrawState.SelectedIdx);
  if (bankItemIsWeapon(selectedItem)) {
    int accountProf = bankGetWeaponProficiency();
    RaidsInventoryItem_t* equippedWeapon = bankGetLocalEquippedWeapon(selectedItem->WeaponData.GadgetId);
    *tooStrong = selectedItem->WeaponData.GadgetId && selectedItem->WeaponData.Proficiency > accountProf;
#if DEBUG
    *tooStrong = 0;
#endif
    *alreadyEquipped = equippedWeapon && equippedWeapon->Uid == selectedItem->Uid;
    *canEquip = bankGetHasEquippedInventory() && !bankHasPendingEquippedInventoryRequest()
      && !*tooStrong && selectedItem->WeaponData.GadgetId && !*alreadyEquipped;
    *canSell = bankGetHasEquippedInventory() && !bankHasPendingEquippedInventoryRequest()
      && selectedItem->WeaponData.GadgetId && !*alreadyEquipped && selectedItem->Notify != RAIDS_ITEM_NOTIFY_FAV; // can't sell equipped
  } else {
    *tooStrong = 0;
    *canEquip = 0;
    *alreadyEquipped = 0;
    *canSell = bankItemIsMisc(selectedItem) && !bankItemIsConsumable(selectedItem) && bankGetHasEquippedInventory() && !bankHasPendingEquippedInventoryRequest()
      && selectedItem->Notify != RAIDS_ITEM_NOTIFY_FAV;
  }
}

//--------------------------------------------------------------------------
void inventoryDrawConsumableInfo(Window_t* window, RaidsInventoryItem_t* item)
{
  int type = item->MiscData.Type;
  int hasStatus = bankGetHasConsumables();
  u32 remaining = bankGetConsumableRemainingMs(type);
  u32 count = hasStatus ? bankGetConsumableCount(type) : item->MiscData.Count;
  float width = window->Width - 16;
  char buf[96];
  Window_t description;
  windowCreateFrom(&description, window, 8, 0, width, 48, TEXT_ALIGN_TOPLEFT);
  windowDrawTextWindow(&description, TEXT_ALIGN_TOPLEFT, 0, 0, 0.65, RAIDS_MENU_SECONDARY_COLOR,
    bankGetConsumableDescription(type), -1, TEXT_ALIGN_TOPLEFT);

  menuDrawFittedText(window, 8, 56, 112, 0.65, RAIDS_MENU_SECONDARY_COLOR, "Unused items", TEXT_ALIGN_TOPLEFT);
  snprintf(buf, sizeof(buf), "%u", count);
  menuDrawFittedText(window, window->Width - 8, 56, width - 120, 0.7, RAIDS_MENU_TEXT_COLOR, buf, TEXT_ALIGN_TOPRIGHT);
  menuDrawFittedText(window, 8, 76, 112, 0.65, RAIDS_MENU_SECONDARY_COLOR, "Time remaining", TEXT_ALIGN_TOPLEFT);
  if (!hasStatus) snprintf(buf, sizeof(buf), "Loading...");
  else if (remaining) snprintf(buf, sizeof(buf), "%u:%02u", (remaining + 999) / 60000, ((remaining + 999) / 1000) % 60);
  else snprintf(buf, sizeof(buf), "Inactive");
  menuDrawFittedText(window, window->Width - 8, 76, width - 120, 0.7,
    remaining ? RAIDS_MENU_HIGHLIGHT_COLOR : RAIDS_MENU_SECONDARY_COLOR, buf, TEXT_ALIGN_TOPRIGHT);
  menuDrawFittedText(window, 8, 96, 112, 0.65, RAIDS_MENU_SECONDARY_COLOR, "Duration cap", TEXT_ALIGN_TOPLEFT);
  snprintf(buf, sizeof(buf), "%d hours", RAIDS_CONSUMABLE_MAX_DURATION_MS / (60 * TIME_MINUTE));
  menuDrawFittedText(window, window->Width - 8, 96, width - 120, 0.7, RAIDS_MENU_TEXT_COLOR, buf, TEXT_ALIGN_TOPRIGHT);

  char* action = type == RAIDS_MISC_ITEM_DOUBLE_XP ? "Activation unavailable"
    : !hasStatus ? "Loading owned items..." : !isOnHubWorld() ? "Activate in the hub"
    : !count ? "No unused items" : bankHasPendingAccountAction() ? "Waiting for server..."
    : bankCanConsume(type) ? "\x10 ACTIVATE" : "Duration cap reached";
  menuDrawFittedText(window, 8, 124, width, 0.7,
    bankCanConsume(type) ? RAIDS_MENU_TEXT_COLOR : RAIDS_MENU_SECONDARY_COLOR, action, TEXT_ALIGN_TOPLEFT);
  menuDrawFittedText(window, 8, 146, width, 0.55, RAIDS_MENU_SECONDARY_COLOR,
    "Time continues in the hub and offline.", TEXT_ALIGN_TOPLEFT);
}

//--------------------------------------------------------------------------
void inventoryDrawMiscInfo(Window_t* drawWindow)
{
  RaidsInventoryItem_t* item = inventoryGetLocalItem(inventoryDrawState.SelectedIdx);
  if (!bankItemIsMisc(item)) return;
  if (bankItemIsConsumable(item)) {
    inventoryDrawConsumableInfo(drawWindow, item);
    return;
  }

  char strBuf[64];
  const float rowHeight = 18;
  windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, 8, 0, 0.65, RAIDS_MENU_SECONDARY_COLOR, "Quantity", -1, TEXT_ALIGN_TOPLEFT);
  snprintf(strBuf, sizeof(strBuf), "%u", item->MiscData.Count);
  menuDrawFittedText(drawWindow, drawWindow->Width - 8, 0, drawWindow->Width / 2, 0.7,
    RAIDS_MENU_TEXT_COLOR, strBuf, TEXT_ALIGN_TOPRIGHT);
  windowMove(drawWindow, 0, rowHeight);

  windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, 8, 0, 0.65, RAIDS_MENU_SECONDARY_COLOR, "Rarity", -1, TEXT_ALIGN_TOPLEFT);
  menuDrawFittedText(drawWindow, drawWindow->Width - 8, 0, drawWindow->Width / 2, 0.7,
    RAIDS_MENU_TEXT_COLOR, inventoryRarityNames[bankGetRarityFromQuality(item->Quality)], TEXT_ALIGN_TOPRIGHT);
  windowMove(drawWindow, 0, rowHeight);

  windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, 8, 0, 0.65, RAIDS_MENU_SECONDARY_COLOR, "Stack value", -1, TEXT_ALIGN_TOPLEFT);
  snprintf(strBuf, sizeof(strBuf), "%u bolts", item->Price);
  menuDrawFittedText(drawWindow, drawWindow->Width - 8, 0, drawWindow->Width / 2, 0.7,
    RAIDS_MENU_TEXT_COLOR, strBuf, TEXT_ALIGN_TOPRIGHT);
}

//--------------------------------------------------------------------------
void inventoryDrawWeaponInfo(Window_t* drawWindow)
{
  const u32 textColor = RAIDS_MENU_TEXT_COLOR;
  const u32 secondaryColor = RAIDS_MENU_SECONDARY_COLOR;
  const u32 spriteColor = 0x80808080;
  const float alphaModsHeight = 44;
  char equippedBuf[64];
  char selectedBuf[64];

  RaidsInventoryItem_t* selectedItem = inventoryGetLocalItem(inventoryDrawState.SelectedIdx);
  if (!selectedItem) return;

  RaidsInventoryItem_t* equippedItem = bankGetLocalEquippedWeapon(selectedItem->WeaponData.GadgetId);
  int hasComparison = equippedItem && equippedItem->Uid != selectedItem->Uid;
  int isEquipped = equippedItem && equippedItem->Uid == selectedItem->Uid;
  RaidsInventoryItem_t* baseItem = hasComparison ? equippedItem : selectedItem;
  float selectedRight = drawWindow->Width - 8;
  float equippedRight = selectedRight - INVENTORY_COMPARISON_VALUE_WIDTH - 8;

  // fixed comparison column headings
  windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, 8, 0, 0.55, secondaryColor, "Stat", -1, TEXT_ALIGN_TOPLEFT);
  if (hasComparison)
    windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, equippedRight, 0, 0.55, secondaryColor, "Equipped", -1, TEXT_ALIGN_TOPRIGHT);
  windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, selectedRight, 0, 0.55, secondaryColor, isEquipped ? "Equipped" : "Selected", -1, TEXT_ALIGN_TOPRIGHT);
  windowMove(drawWindow, 0, 12);

  float baseDamage = bankGetWeaponDamage(baseItem);
  float selectedDamage = bankGetWeaponDamage(selectedItem);
  snprintf(equippedBuf, sizeof(equippedBuf), "%d", (int)baseDamage);
  snprintf(selectedBuf, sizeof(selectedBuf), "%d", (int)selectedDamage);
  inventoryDrawComparisonRow(drawWindow, "Damage", equippedBuf, selectedBuf, inventoryDrawGetCompareColor(selectedDamage - baseDamage), hasComparison);

  if (selectedItem->WeaponData.GadgetId == WEAPON_ID_OMNI_SHIELD) {
    int impactBonus = skillsGetAlphaModBonus(playerGetFromSlot(0), ALPHA_MOD_IMPACT);
    float baseCapacity = holoshieldGetCapacity(baseItem, impactBonus);
    float selectedCapacity = holoshieldGetCapacity(selectedItem, impactBonus);
    snprintf(equippedBuf, sizeof(equippedBuf), "%.f", baseCapacity);
    snprintf(selectedBuf, sizeof(selectedBuf), "%.f", selectedCapacity);
    inventoryDrawComparisonRow(drawWindow, "Absorption", equippedBuf, selectedBuf, inventoryDrawGetCompareColor(selectedCapacity - baseCapacity), hasComparison);
  }

  snprintf(equippedBuf, sizeof(equippedBuf), "%.f%%", (baseItem->WeaponData.CritChance / 255.0) * 100);
  snprintf(selectedBuf, sizeof(selectedBuf), "%.f%%", (selectedItem->WeaponData.CritChance / 255.0) * 100);
  inventoryDrawComparisonRow(drawWindow, "Critical Hit", equippedBuf, selectedBuf, inventoryDrawGetCompareColor(selectedItem->WeaponData.CritChance - baseItem->WeaponData.CritChance), hasComparison);

  int baseRarity = bankGetRarityFromQuality(baseItem->Quality);
  int selectedRarity = bankGetRarityFromQuality(selectedItem->Quality);
  inventoryDrawComparisonRow(drawWindow, "Rarity", inventoryRarityNames[baseRarity], inventoryRarityNames[selectedRarity], inventoryDrawGetCompareColor(selectedRarity - baseRarity), hasComparison);
  inventoryDrawComparisonRow(drawWindow, "Paint", inventoryPaintNames[baseItem->WeaponData.Paint], inventoryPaintNames[selectedItem->WeaponData.Paint], textColor, hasComparison);
  inventoryDrawComparisonRow(drawWindow, "Special", inventoryPaintSpecialNames[baseItem->WeaponData.PaintSpecialMask], inventoryPaintSpecialNames[selectedItem->WeaponData.PaintSpecialMask], textColor, hasComparison);

  inventoryFormatWeaponMod(equippedBuf, sizeof(equippedBuf), baseItem, INVENTORY_COMPARISON_VALUE_WIDTH);
  inventoryFormatWeaponMod(selectedBuf, sizeof(selectedBuf), selectedItem, INVENTORY_COMPARISON_VALUE_WIDTH);
  inventoryDrawComparisonRow(drawWindow, "Mod", equippedBuf, selectedBuf, inventoryGetWeaponModCompareColor(selectedItem, baseItem), hasComparison);

  snprintf(equippedBuf, sizeof(equippedBuf), "+%d", baseItem->WeaponData.Upgrades);
  snprintf(selectedBuf, sizeof(selectedBuf), "+%d", selectedItem->WeaponData.Upgrades);
  inventoryDrawComparisonRow(drawWindow, "Upgrades", equippedBuf, selectedBuf, textColor, hasComparison);

  // anchor alpha mods to the panel bottom, independent of stat rows
  windowReset(drawWindow);
  windowMove(drawWindow, 0, drawWindow->Height - RAIDS_MENU_PADDING - alphaModsHeight);
  windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, 8, 0, 0.55, secondaryColor, "Alpha Mods", -1, TEXT_ALIGN_TOPLEFT);
  windowMove(drawWindow, 0, 12);
  gfxSetupGifPaging(0);
  int i;
  float alphamodWidth = (drawWindow->Width - 16) / (ALPHA_MOD_COUNT - 1);
  for (i = 1; i < ALPHA_MOD_COUNT; ++i) {
    Window_t windowAlphaMod;
    windowCreateFrom(&windowAlphaMod, drawWindow, 8 + ((i-1) * alphamodWidth), 0, alphamodWidth, 32, TEXT_ALIGN_TOPLEFT);
    windowDrawSprite(&windowAlphaMod, TEXT_ALIGN_TOPCENTER, 0, 0, 16, 16, inventoryAlphaModSpriteIds[i], spriteColor, TEXT_ALIGN_TOPCENTER);

    int baseCount = baseItem->WeaponData.AlphaModCounts[i-1];
    int selectedCount = selectedItem->WeaponData.AlphaModCounts[i-1];
    if (hasComparison && baseCount != selectedCount) {
      snprintf(equippedBuf, sizeof(equippedBuf), "%d", baseCount);
      snprintf(selectedBuf, sizeof(selectedBuf), ">%d", selectedCount);
      float scale = 0.6;
      float width = gfxGetFontWidth(equippedBuf, -1, scale) + gfxGetFontWidth(selectedBuf, -1, scale);
      if (width > alphamodWidth - 2) scale *= (alphamodWidth - 2) / width;
      float baseWidth = gfxGetFontWidth(equippedBuf, -1, scale);
      width = baseWidth + gfxGetFontWidth(selectedBuf, -1, scale);
      float x = (alphamodWidth - width) / 2;
      windowDrawText(&windowAlphaMod, TEXT_ALIGN_TOPLEFT, x, 18, scale, textColor, equippedBuf, -1, TEXT_ALIGN_TOPLEFT);
      windowDrawText(&windowAlphaMod, TEXT_ALIGN_TOPLEFT, x + baseWidth, 18, scale, inventoryDrawGetCompareColor(selectedCount - baseCount), selectedBuf, -1, TEXT_ALIGN_TOPLEFT);
    } else {
      snprintf(selectedBuf, sizeof(selectedBuf), "%d", selectedCount);
      windowDrawText(&windowAlphaMod, TEXT_ALIGN_TOPCENTER, 0, 18, 0.7, textColor, selectedBuf, -1, TEXT_ALIGN_TOPCENTER);
    }
  }
  gfxDoGifPaging();
}

//--------------------------------------------------------------------------
void inventoryDrawItemInfo(Window_t* drawWindow)
{
  const u32 textColor = RAIDS_MENU_TEXT_COLOR;
  const u32 secondaryColor = RAIDS_MENU_SECONDARY_COLOR;
  const u32 textRedColor = RAIDS_MENU_WARNING_COLOR;
  char strBuf[128];

  menuDrawShadowedBox(drawWindow, 4, 2, drawWindow->Width - 8, drawWindow->Height - 4, RAIDS_MENU_OPTION_COLOR);
  if (!bankGetHasAccount() || !inventoryGetHasInventoryPage()) {
    inventoryDrawSpinner(drawWindow);
    return;
  }

  RaidsInventoryItem_t* selectedItem = inventoryGetLocalItem(inventoryDrawState.SelectedIdx);
  if (!selectedItem) {
    windowDrawText(drawWindow, TEXT_ALIGN_MIDDLECENTER, 0, 0, 0.7, secondaryColor, "No item selected", -1, TEXT_ALIGN_MIDDLECENTER);
    return;
  }

  bankGetItemName(selectedItem, strBuf, sizeof(strBuf));
  menuDrawFittedText(drawWindow, 8, 8, drawWindow->Width - 16, 0.9, textColor, strBuf, TEXT_ALIGN_TOPLEFT);
  windowMove(drawWindow, 0, 26);

  RaidsInventoryItem_t* equippedItem = NULL;
  if (bankItemIsWeapon(selectedItem)) equippedItem = bankGetLocalEquippedWeapon(selectedItem->WeaponData.GadgetId);

  int canSell = 0, alreadyEquipped = 0, canEquip = 0, tooStrong = 0;
  inventoryGetSelectedItemInteraction(&canSell, &alreadyEquipped, &canEquip, &tooStrong);
  int classRestricted = bankItemIsWeapon(selectedItem) && bankGetHasEquippedClassProgress() && !bankCanUseItem(selectedItem);

  // Reserve this line so status changes do not move the comparison table.
  if (tooStrong) {
    snprintf(strBuf, sizeof(strBuf), "Must be Proficiency %d to equip%s", selectedItem->WeaponData.Proficiency + 1, classRestricted ? "; class restricted" : "");
    menuDrawFittedText(drawWindow, 8, 0, drawWindow->Width - 16, 0.6, textRedColor, strBuf, TEXT_ALIGN_TOPLEFT);
  } else if (classRestricted) {
    menuDrawFittedText(drawWindow, 8, 0, drawWindow->Width - 16, 0.6, textRedColor, "Not usable by current class", TEXT_ALIGN_TOPLEFT);
  } else if (bankItemIsConsumable(selectedItem)) {
    menuDrawFittedText(drawWindow, 8, 0, drawWindow->Width - 16, 0.6, RAIDS_MENU_SECONDARY_COLOR,
      bankGetConsumableRemainingMs(selectedItem->MiscData.Type) ? "Active boost" : "Consumable", TEXT_ALIGN_TOPLEFT);
  } else if (bankItemIsMisc(selectedItem)) {
    windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, 8, 0, 0.6, secondaryColor, "Misc - Not equippable", -1, TEXT_ALIGN_TOPLEFT);
  } else if (equippedItem && equippedItem->Uid == selectedItem->Uid) {
    windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, 8, 0, 0.6, secondaryColor, "Equipped", -1, TEXT_ALIGN_TOPLEFT);
  }
  windowMove(drawWindow, 0, 14);

  if (bankItemIsWeapon(selectedItem)) inventoryDrawWeaponInfo(drawWindow);
  else if (bankItemIsMisc(selectedItem)) inventoryDrawMiscInfo(drawWindow);
  windowReset(drawWindow);
}

//--------------------------------------------------------------------------
void inventoryDrawAccountInfo(Window_t* drawWindow, float statsWidth)
{
  const u32 textColor = RAIDS_MENU_TEXT_COLOR;
  const u32 secondaryColor = RAIDS_MENU_SECONDARY_COLOR;
  const float progressHeight = 10;
  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  char strBuf[128];

  menuDrawShadowedBox(drawWindow, 4, 2, drawWindow->Width - 8, drawWindow->Height - 6, RAIDS_MENU_OPTION_COLOR);
  if (!bankGetHasAccount()) {
    menuDrawFittedText(drawWindow, 8, 4, statsWidth - 16, 0.7, secondaryColor, "Loading account...", TEXT_ALIGN_TOPLEFT);
    return;
  }

  snprintf(strBuf, sizeof(strBuf), "Bolts: %'u", bankGetBolts());
  menuDrawFittedText(drawWindow, 8, 4, statsWidth - 16, 0.7, textColor, strBuf, TEXT_ALIGN_TOPLEFT);
  const float barWidth = 80;
  float barX = statsWidth - 8 - barWidth;
  float labelWidth = barX - 16;
  float rightBarX = drawWindow->Width - 8 - barWidth;
  float rightLabelWidth = rightBarX - statsWidth - 16;
  int level = bankGetLevel();
  if (level < LEVELUP_MAX_PLAYER_LEVEL) {
    snprintf(strBuf, sizeof(strBuf), "Hero Level: %d", level + 1);
  } else {
    snprintf(strBuf, sizeof(strBuf), "Hero Level: %d  [MAXED]", level + 1);
  }
  menuDrawFittedText(drawWindow, 8, 16, labelWidth, 0.7, textColor, strBuf, TEXT_ALIGN_TOPLEFT);
  menuDrawProgressBarEx(drawWindow, barX, 16, barWidth, progressHeight, bankGetLevelProgress(),
    RAIDS_MENU_TRACK_COLOR, RAIDS_MENU_PROGRESS_COLOR);

  const RaidsClassDef_t* classDef = classesGetDefinition(localBank->EquippedClassProgress.ClassType);
  if (bankGetHasEquippedClassProgress() && classDef) {
    RaidsPlayerClassProgress_t* playerClass = &localBank->EquippedClassProgress;
    int classLevel = bankGetClassLevel(playerClass, bankGetClassXP(playerClass->ClassType));
    char* className = classesGetName(playerClass->ClassType, classLevel);
    int nameLength = snprintf(strBuf, sizeof(strBuf), "%.32s", className);
    snprintf(strBuf, sizeof(strBuf), "Class: %.*s%s%s", nameLength, className, classLevel > 0 ? " " : "", bankGetClassLevelSuffix(classLevel));
    while (nameLength > 0 && gfxGetFontWidth(strBuf, -1, 0.7) > rightLabelWidth) {
      snprintf(strBuf, sizeof(strBuf), "Class: %.*s...%s%s", --nameLength, className, classLevel > 0 ? " " : "", bankGetClassLevelSuffix(classLevel));
    }
    windowDrawText(drawWindow, TEXT_ALIGN_TOPLEFT, statsWidth + 8, 4, 0.7, textColor, strBuf, -1, TEXT_ALIGN_TOPLEFT);

    double progress = 1;
    if (classLevel < RAIDS_CLASS_MAX_LEVEL) {
      u64 startXp = bankGetClassXpForLevel(playerClass, classLevel);
      u64 nextXp = bankGetClassXpForLevel(playerClass, classLevel + 1);
      progress = nextXp > startXp && bankGetClassXP(playerClass->ClassType) >= startXp
        ? (double)(bankGetClassXP(playerClass->ClassType) - startXp) / (double)(nextXp - startXp) : 0;
    }
    menuDrawProgressBarEx(drawWindow, rightBarX, 4, barWidth, progressHeight, progress,
      RAIDS_MENU_TRACK_COLOR, RAIDS_MENU_PROGRESS_COLOR);
  } else {
    menuDrawFittedText(drawWindow, statsWidth + 8, 4, rightLabelWidth, 0.7, secondaryColor, "Class: Loading...", TEXT_ALIGN_TOPLEFT);
  }

  int proficiency = bankGetWeaponProficiency();
  snprintf(strBuf, sizeof(strBuf), "Weapon Proficiency: %d%s", proficiency + 1,
    proficiency >= LEVELUP_MAX_PROF_LEVEL ? "  [MAXED]" : "");
  menuDrawFittedText(drawWindow, statsWidth + 8, 16, rightLabelWidth,
    0.7, textColor, strBuf, TEXT_ALIGN_TOPLEFT);
  menuDrawProgressBarEx(drawWindow, rightBarX, 16,
    barWidth, progressHeight, bankGetWeaponProficiencyProgress(),
    RAIDS_MENU_TRACK_COLOR, RAIDS_MENU_PROGRESS_COLOR);
}

//--------------------------------------------------------------------------
void inventoryDrawItem(Window_t* drawWindow, int idx)
{
  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  RaidsInventoryItem_t* item = inventoryGetLocalItem(idx);
  u32 equippedColor = INVENTORY_EQUIPPED_COLOR;
  int isSelected = idx == inventoryDrawState.SelectedIdx;
  int isEquipped = 0;
  float itemDim = minf(drawWindow->Width, drawWindow->Height) - 4;

  // no item info
  if (!item) {
    if (isSelected)
      windowFill(drawWindow, RAIDS_MENU_SELECTION_COLOR);
    return;
  }

  int isWeapon = bankItemIsWeapon(item);

  // seen
  if (isSelected && item->Notify == RAIDS_ITEM_NOTIFY_NEW) {
    item->Notify = RAIDS_ITEM_NOTIFY_NONE;
    bankSendInventoryItemToServer(item, RAIDS_ITEM_UPDATE_SET_NOTIFY);
  }
  
  // draw equipped
  if (isWeapon) {
    RaidsInventoryItem_t* equippedItem = bankGetLocalEquippedWeapon(item->WeaponData.GadgetId);
    isEquipped = equippedItem != NULL && equippedItem->Uid == item->Uid;
  }

  int isActive = bankItemIsConsumable(item) && bankGetConsumableRemainingMs(item->MiscData.Type) > 0;
  if (isActive) windowFill(drawWindow, INVENTORY_CONSUMABLE_ACTIVE_COLOR);
  else if (isEquipped) windowFill(drawWindow, equippedColor);

  // preserve active and equipped fills under focus
  if (isSelected && !isEquipped && !isActive)
    windowFill(drawWindow, RAIDS_MENU_SELECTION_COLOR);

  int slotId = isWeapon ? weaponIdToSlot(item->WeaponData.GadgetId) : 0;
  int iconSpriteId = bankGetItemTexIdOverride(item);
  if (!iconSpriteId) iconSpriteId = isWeapon ? inventoryWeaponSpriteIds[slotId] : INVENTORY_MISC_SPRITE_ID;
  
  // draw icon
  u32 iconColor = bankRarityColors[bankGetRarityFromQuality(item->Quality)];
  gfxSetupGifPaging(0);
  windowDrawSprite(drawWindow, TEXT_ALIGN_MIDDLECENTER, -1, -1, itemDim+2, itemDim+2, iconSpriteId, 0x80000000, TEXT_ALIGN_MIDDLECENTER);
  windowDrawSprite(drawWindow, TEXT_ALIGN_MIDDLECENTER, 0, 0, itemDim, itemDim, iconSpriteId, iconColor, TEXT_ALIGN_MIDDLECENTER);

  // draw notify
  if (item->Notify) {
    u32 notifyColor = item->Notify == RAIDS_ITEM_NOTIFY_NEW ? INVENTORY_NOTIFY_NEW_COLOR : INVENTORY_NOTIFY_FAV_COLOR;
    windowDrawSprite(drawWindow, TEXT_ALIGN_TOPRIGHT, 0, 0, 8, 8, INVENTORY_NOTIFY_SPRITE_ID, notifyColor, TEXT_ALIGN_TOPRIGHT);
  }

  // draw paint
  if (isWeapon && (item->WeaponData.Paint || item->WeaponData.PaintSpecialMask)) {
    windowDrawSprite(drawWindow, TEXT_ALIGN_BOTTOMLEFT, 0, 0, 8, 8, 80 + (item->WeaponData.PaintSpecialMask>0?1:0), bankPaintColors[item->WeaponData.Paint] | 0x80000000, TEXT_ALIGN_BOTTOMLEFT);
  }

  // draw omega
  if (isWeapon && item->WeaponData.ModType) {
    u32 omegaColor = bankGetWeaponOmegaModColor(item);
    windowDrawSprite(drawWindow, TEXT_ALIGN_BOTTOMRIGHT, 0, 0, 8, 8, 79, omegaColor | 0x80000000, TEXT_ALIGN_BOTTOMRIGHT);
  }

  if (bankItemIsMisc(item)) {
    char countBuf[16];
    u32 count = bankItemIsConsumable(item) && bankGetHasConsumables() ? bankGetConsumableCount(item->MiscData.Type) : item->MiscData.Count;
    snprintf(countBuf, sizeof(countBuf), "%u", count);
    menuDrawFittedTextEx(drawWindow, drawWindow->Width - 1, drawWindow->Height - 3,
      drawWindow->Width - 2, 0.5, RAIDS_MENU_TEXT_COLOR, countBuf, TEXT_ALIGN_BOTTOMRIGHT, isSelected);
  }

  inventoryDrawItemMarkers(drawWindow, item, isEquipped || isActive ? equippedColor : 0);

  gfxDoGifPaging();
}

//--------------------------------------------------------------------------
void inventoryDrawTab(Window_t* drawWindow)
{
  int i,j;

  if (!inventoryGetHasInventoryPage()) {
    inventoryDrawSpinner(drawWindow);
    return;
  }

  // draw the compact grid on a single flat background
  windowFill(drawWindow, 0x50101010);

  // draw items
  const int gridSize = 8;
  float itemW = drawWindow->Width / gridSize;
  float itemH = drawWindow->Height / gridSize;

  // each cell owns its inside border; shared edges cover both cells
  // draw underneath item fills and status markers
  for (i = 0; i <= gridSize; ++i) {
    float x = i ? i*itemW - 1 : 0;
    float y = i ? i*itemH - 1 : 0;
    float thickness = i > 0 && i < gridSize ? 2 : 1;
    windowDrawBox(drawWindow, TEXT_ALIGN_TOPLEFT, x, 0, thickness, drawWindow->Height,
      0x40404040, TEXT_ALIGN_TOPLEFT);
    windowDrawBox(drawWindow, TEXT_ALIGN_TOPLEFT, 0, y, drawWindow->Width, thickness,
      0x40404040, TEXT_ALIGN_TOPLEFT);
  }

  for (i = 0; i < gridSize; ++i) {
    for (j = 0; j < gridSize; ++j) {
      int idx = (i*gridSize)+j;
    
      Window_t windowItem;
      windowCreateFrom(&windowItem, drawWindow, (j * itemW), (i * itemH), itemW, itemH, TEXT_ALIGN_TOPLEFT);
      inventoryDrawItem(&windowItem, idx);
    }
  }

  // match the inside status borders and keep focus above all items
  menuDrawSelection(drawWindow, (inventoryDrawState.SelectedIdx % gridSize)*itemW + 1,
    (inventoryDrawState.SelectedIdx / gridSize)*itemH + 1, itemW - 2, itemH - 2, 0);
}

//--------------------------------------------------------------------------
void inventoryDrawTabs(Window_t* drawWindow)
{
  u32 textColor = RAIDS_MENU_TEXT_COLOR; // white
  u32 textFadedColor = 0x80808080; // light gray
  const float tabSize = drawWindow->Width / INVENTORY_TAB_COUNT;
  const float spriteWH = tabSize * 0.7;
  const float spriteBgWH = tabSize * 0.8;
  int i;

  // square tabs share one full-width background and shadow
  menuDrawShadowedBox(drawWindow, 0, 0, drawWindow->Width, tabSize, RAIDS_MENU_OPTION_COLOR);
  gfxSetupGifPaging(0);
  for (i = 0; i < INVENTORY_TAB_COUNT; ++i) {
    int isTabSelected = i == inventoryDrawState.FilterIdx;
    int spriteId = i == INVENTORY_TAB_MISC ? INVENTORY_MISC_SPRITE_ID : inventoryWeaponSpriteIds[i];
    u32 color = isTabSelected ? textColor : textFadedColor;
    float x = i*tabSize;

    Window_t windowTab;
    windowCreateFrom(&windowTab, drawWindow, x, 0, tabSize, tabSize, TEXT_ALIGN_TOPLEFT);
    if (i > 0)
      windowDrawBox(drawWindow, TEXT_ALIGN_TOPLEFT, x, 0, 1, tabSize, RAIDS_MENU_BORDER_COLOR, TEXT_ALIGN_TOPLEFT);
    if (isTabSelected)
      windowFill(&windowTab, RAIDS_MENU_SELECTION_COLOR);

    windowDrawSprite(&windowTab, TEXT_ALIGN_MIDDLECENTER, 0, 0, spriteBgWH, spriteBgWH, spriteId, 0x70000000, TEXT_ALIGN_MIDDLECENTER);
    windowDrawSprite(&windowTab, TEXT_ALIGN_MIDDLECENTER, 0, 0, spriteWH, spriteWH, spriteId, color, TEXT_ALIGN_MIDDLECENTER);
  }
  gfxDoGifPaging();

  // finish focus after all tab dividers and sprites
  menuDrawSelection(drawWindow, inventoryDrawState.FilterIdx*tabSize, 0, tabSize, tabSize, 0);
}

//--------------------------------------------------------------------------
void inventoryDrawFooter(Window_t* drawWindow)
{
  char strBuf[128];
  int canEquip = 0;
  int selectedTooStrong = 0;
  int canSell = 0;
  int alreadyEquipped = 0;
  int isLoading = !inventoryGetHasInventoryPage();
  RaidsInventoryItem_t* selectedItem = inventoryGetLocalItem(inventoryDrawState.SelectedIdx);
  inventoryGetSelectedItemInteraction(&canSell, &alreadyEquipped, &canEquip, &selectedTooStrong);

  strBuf[0] = 0;
  if (!isLoading) {
    strcat(strBuf, "\x14 \x15 TAB  ");
    if (bankItemIsConsumable(selectedItem) && bankCanConsume(selectedItem->MiscData.Type)) strcat(strBuf, "\x10 ACTIVATE  ");
    if (canEquip) strcat(strBuf, "\x10 EQUIP  ");
    if (alreadyEquipped && bankGetHasEquippedInventory() && !bankHasPendingEquippedInventoryRequest()) strcat(strBuf, "\x10 UNEQUIP  ");
    if (selectedItem) strcat(strBuf, "\x11 FAV  ");
    if (canSell) strcat(strBuf, "\x13 SELL  ");
  }
  strcat(strBuf, "\x1E SETTINGS  ");
  strcat(strBuf, "\x12 CLOSE");
  menuDrawFooter(drawWindow, bankConsumableActionPending() ? "Waiting for server..." : strBuf);
}

//--------------------------------------------------------------------------
void inventoryDrawPaging(Window_t* drawWindow)
{
  char strBuf[32];
  int hasPage = inventoryGetHasInventoryPage();
  int pageCount = inventoryGetPageCount();
  u32 pagingColor = hasPage && pageCount > 1 ? RAIDS_MENU_TEXT_COLOR : RAIDS_MENU_SECONDARY_COLOR;

  menuDrawShadowedBox(drawWindow, 0, 1, drawWindow->Width, drawWindow->Height - 3, RAIDS_MENU_FOOTER_COLOR);
  windowDrawText(drawWindow, TEXT_ALIGN_MIDDLELEFT, 4, 0, 0.55, pagingColor, "\x16 Prev", -1, TEXT_ALIGN_MIDDLELEFT);
  windowDrawText(drawWindow, TEXT_ALIGN_MIDDLERIGHT, -4, 0, 0.55, pagingColor, "Next \x17", -1, TEXT_ALIGN_MIDDLERIGHT);
  if (hasPage)
    snprintf(strBuf, sizeof(strBuf), "Page %d/%d", inventoryDrawState.PageIdx + 1, pageCount);
  else
    snprintf(strBuf, sizeof(strBuf), "Page %d/...", inventoryDrawState.PageIdx + 1);
  windowDrawText(drawWindow, TEXT_ALIGN_MIDDLECENTER, 0, 0, 0.55, RAIDS_MENU_TEXT_COLOR, strBuf, -1, TEXT_ALIGN_MIDDLECENTER);
}

//--------------------------------------------------------------------------
void inventoryDrawConsumeDialog(Window_t* drawWindow, RaidsInventoryItem_t* item)
{
  char strBuf[128];
  menuDrawPopupFrame(drawWindow, "Activate Consumable", RAIDS_MENU_TEXT_COLOR, "\x10 CONFIRM        \x12 CANCEL");
  menuDrawShadowedBox(drawWindow, 8, RAIDS_MENU_POPUP_TITLE_HEIGHT + 4, drawWindow->Width - 16,
    drawWindow->Height - RAIDS_MENU_POPUP_TITLE_HEIGHT - RAIDS_MENU_POPUP_FOOTER_HEIGHT - 12, RAIDS_MENU_OPTION_COLOR);
  bankGetItemName(item, strBuf, sizeof(strBuf));
  menuDrawFittedText(drawWindow, 12, 36, drawWindow->Width - 24, 0.85, RAIDS_MENU_TEXT_COLOR, strBuf, TEXT_ALIGN_TOPLEFT);
  menuDrawFittedText(drawWindow, 12, 58, 112, 0.7, RAIDS_MENU_SECONDARY_COLOR, "Duration added", TEXT_ALIGN_TOPLEFT);
  snprintf(strBuf, sizeof(strBuf), "+%d minutes", RAIDS_CONSUMABLE_DURATION_MS / TIME_MINUTE);
  menuDrawFittedText(drawWindow, drawWindow->Width - 12, 58, drawWindow->Width - 144, 0.8, RAIDS_MENU_HIGHLIGHT_COLOR, strBuf, TEXT_ALIGN_TOPRIGHT);
  menuDrawFittedText(drawWindow, 12, 78, 112, 0.7, RAIDS_MENU_SECONDARY_COLOR, "Maximum active", TEXT_ALIGN_TOPLEFT);
  snprintf(strBuf, sizeof(strBuf), "%d hours", RAIDS_CONSUMABLE_MAX_DURATION_MS / (60 * TIME_MINUTE));
  menuDrawFittedText(drawWindow, drawWindow->Width - 12, 78, drawWindow->Width - 144, 0.8, RAIDS_MENU_TEXT_COLOR, strBuf, TEXT_ALIGN_TOPRIGHT);
  menuDrawFittedText(drawWindow, 12, 98, drawWindow->Width - 24, 0.6, RAIDS_MENU_SECONDARY_COLOR,
    "Consumes 1 item. Time runs in the hub and offline.", TEXT_ALIGN_TOPLEFT);
  menuDrawFrameBorder(drawWindow);
}

//--------------------------------------------------------------------------
void inventoryDraw(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  const float windowWidth = 480;
  const float titleHeight = RAIDS_MENU_TITLE_HEIGHT;
  const float accountHeight = 32;
  const float gridWidth = 225;
  // leave room for the shared row/footer shadows before the panel divider
  const float gridSectionWidth = gridWidth - RAIDS_MENU_PADDING - RAIDS_MENU_SHADOW_OFFSET - RAIDS_MENU_LIST_SPACING;
  const float tabHeaderHeight = gridSectionWidth / INVENTORY_TAB_COUNT;
  const float tabHeaderSpacing = RAIDS_MENU_SHADOW_OFFSET + RAIDS_MENU_LIST_SPACING;
  const float pagingHeight = 16;
  const float footerHeight = RAIDS_MENU_FOOTER_HEIGHT;
  const float bodyY = titleHeight + accountHeight;
  // match the grid height to its width for square cells
  const float bodyHeight = tabHeaderHeight + tabHeaderSpacing + gridSectionWidth + pagingHeight;
  const float windowHeight = bodyY + bodyHeight + footerHeight;
  char strBuf[128];
  Window_t drawWindow;

  GameSettings* gs = gameGetSettings();
  Player* localPlayer = playerGetFromSlot(0);
  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  RaidsInventoryItem_t* selectedItem = inventoryGetLocalItem(inventoryDrawState.SelectedIdx);
  int isLoadingInventory = inventoryHasPendingInventoryPageRequest();
  int isLoadingAccount = bankHasPendingAccountRequest();

  // bad state
  if ((!isLoadingInventory && !inventoryGetHasInventoryPage()) || (!isLoadingAccount && !bankGetHasAccount())) {
    inventoryClose();
    return;
  }

  // setup draw state
  windowCreate(&drawWindow, SCREEN_WIDTH * 0.5, SCREEN_HEIGHT * 0.5, 0, 0, windowWidth, windowHeight, TEXT_ALIGN_MIDDLECENTER);

  // draw frame and title
  snprintf(strBuf, sizeof(strBuf), "Inventory - %s", gs->PlayerNames[localPlayer->PlayerId]);
  menuDrawFrame(&drawWindow, strBuf, titleHeight);

  // full-width account strip
  Window_t drawWindowAccount;
  windowCreateFrom(&drawWindowAccount, &drawWindow, 0, titleHeight, windowWidth, accountHeight, TEXT_ALIGN_TOPLEFT);
  inventoryDrawAccountInfo(&drawWindowAccount, windowWidth * 0.5);

  // draw tabs
  Window_t drawWindowTabs;
  windowCreateFrom(&drawWindowTabs, &drawWindow, RAIDS_MENU_PADDING, bodyY,
    gridSectionWidth, tabHeaderHeight, TEXT_ALIGN_TOPLEFT);
  inventoryDrawTabs(&drawWindowTabs);

  // draw tab
  Window_t drawWindowTab;
  windowCreateFrom(&drawWindowTab, &drawWindow, RAIDS_MENU_PADDING, bodyY + tabHeaderHeight + tabHeaderSpacing,
    gridSectionWidth, gridSectionWidth, TEXT_ALIGN_TOPLEFT);
  inventoryDrawTab(&drawWindowTab);

  Window_t drawWindowPaging;
  windowCreateFrom(&drawWindowPaging, &drawWindow, RAIDS_MENU_PADDING, bodyY + bodyHeight - pagingHeight,
    gridSectionWidth, pagingHeight, TEXT_ALIGN_TOPLEFT);
  inventoryDrawPaging(&drawWindowPaging);

  // draw info
  Window_t drawWindowInfo;
  windowCreateFrom(&drawWindowInfo, &drawWindow, gridWidth, bodyY, windowWidth - gridWidth, bodyHeight, TEXT_ALIGN_TOPLEFT);
  inventoryDrawItemInfo(&drawWindowInfo);
  menuDrawPanelDivider(&drawWindow, gridWidth, bodyY + 4, bodyHeight - 8);

  // draw footer
  Window_t windowFooter;
  windowCreateFrom(&windowFooter, &drawWindow, 0, 0, drawWindow.Width, footerHeight, TEXT_ALIGN_BOTTOMCENTER);
  inventoryDrawFooter(&windowFooter);

  // draw border
  menuDrawFrameBorder(&drawWindow);

  // pin the consumable type while confirming, even if the grid refreshes
  if (inventoryDrawState.ShowConsumeDialog) {
    menuDrawBackdrop(&drawWindow);
    Window_t popup;
    windowCreateFrom(&popup, &drawWindow, 0, 0, INVENTORY_CONSUMABLE_DIALOG_WIDTH, INVENTORY_CONSUMABLE_DIALOG_HEIGHT, TEXT_ALIGN_MIDDLECENTER);
    inventoryDrawConsumeDialog(&popup, &inventoryConsumeItem);
    return;
  }

  // draw sell dialog
  if (inventoryDrawState.ShowSellDialog) {
        
    // invalid
    if (!selectedItem) {
      inventoryDrawState.ShowSellDialog = 0;
      return;
    }

    char sellPriceBuf[64];
    char itemNameBuf[64];
    u32 sellPrice = selectedItem->Price;
    bankGetItemName(selectedItem, itemNameBuf, sizeof(itemNameBuf));
    snprintf(sellPriceBuf, sizeof(sellPriceBuf), "+%'u bolts", sellPrice);

    menuDrawBackdrop(&drawWindow);
    Window_t windowSellDialog;
    windowCreateFrom(&windowSellDialog, &drawWindow, 0, 0, 280, 100, TEXT_ALIGN_MIDDLECENTER);
    menuDrawPopupFrame(&windowSellDialog, bankItemIsMisc(selectedItem) ? "Sell Stack" : "Sell Item", RAIDS_MENU_TEXT_COLOR, inventorySellDialogFooter);
    menuDrawShadowedBox(&windowSellDialog, 8, RAIDS_MENU_POPUP_TITLE_HEIGHT + 4, windowSellDialog.Width - 16,
      windowSellDialog.Height - RAIDS_MENU_POPUP_TITLE_HEIGHT - RAIDS_MENU_POPUP_FOOTER_HEIGHT - 12, RAIDS_MENU_OPTION_COLOR);
    menuDrawFittedText(&windowSellDialog, 12, 36, windowSellDialog.Width - 24, 0.85, RAIDS_MENU_TEXT_COLOR, itemNameBuf, TEXT_ALIGN_TOPLEFT);
    menuDrawFittedText(&windowSellDialog, 12, 58, 112, 0.7, RAIDS_MENU_SECONDARY_COLOR, bankItemIsMisc(selectedItem) ? "Stack proceeds" : "Sale proceeds", TEXT_ALIGN_TOPLEFT);
    menuDrawFittedText(&windowSellDialog, windowSellDialog.Width - 12, 58, windowSellDialog.Width - 144, 0.8, RAIDS_MENU_HIGHLIGHT_COLOR, sellPriceBuf, TEXT_ALIGN_TOPRIGHT);
    menuDrawFrameBorder(&windowSellDialog);
    return;
  }
}

//--------------------------------------------------------------------------
void inventoryHandleInput(void)
{
  int canEquip = 0;
  int selectedTooStrong = 0;
  int canSell = 0;
  int alreadyEquipped = 0;

  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  RaidsPlayerBank_t* bank = bankGetLocalBank();
  if (!bank) return;

  if (inventoryDrawState.ShowConsumeDialog) {
    if (padGetButtonDown(0, PAD_TRIANGLE) > 0) {
      inventoryDrawState.ShowConsumeDialog = 0;
      uiPlaySound(UI_SOUND_ID_CANCEL, 0);
    } else if (padGetButtonDown(0, PAD_CROSS) > 0) {
      inventoryDrawState.ShowConsumeDialog = 0;
      int type = inventoryConsumeItem.MiscData.Type;
      if (!bankCanConsume(type) || !bankConsumableAction(RAIDS_CONSUMABLE_ACTIVATE, type, 0))
        uiPlaySound(UI_SOUND_ID_REJECT, 0);
    }
    return;
  }

  if (inventoryDrawState.ShowSellDialog) {

    // handle close input
    if (padGetButtonDown(0, PAD_TRIANGLE) > 0) {
      inventoryDrawState.ShowSellDialog = 0;
      uiPlaySound(UI_SOUND_ID_CANCEL, 0);
      return;
    } else if (padGetButtonDown(0, PAD_CROSS) > 0) {
      inventoryDrawState.ShowSellDialog = 0;
      if (inventoryGetHasInventoryPage() && bankSellItem(inventoryGetLocalItem(inventoryDrawState.SelectedIdx))) {
        uiPlaySound(UI_SOUND_ID_CONFIRM, 0);
        //inventoryPage.RefreshLocalInventory = 1;
        inventoryRequestPage();
      } else {
        uiPlaySound(UI_SOUND_ID_REJECT, 0);
      }
      //bankSellLocalItemAtIndex(inventoryFilterMapping[inventoryDrawState.SelectedIdx]);
    }

    return;
  }
  
  Player* localPlayer = playerGetFromSlot(0);
  RaidsInventoryItem_t* selectedItem = inventoryGetLocalItem(inventoryDrawState.SelectedIdx);
  inventoryGetSelectedItemInteraction(&canSell, &alreadyEquipped, &canEquip, &selectedTooStrong);

  // handle close input
  if (padGetButtonDown(0, PAD_TRIANGLE) > 0) {
    uiPlaySound(UI_SOUND_ID_SCREEN_TRANSITION, 0);
    inventoryClose();
    return;
  }

  if (padGetButtonDown(0, PAD_SELECT) > 0) {
    settingsOpen();
    return;
  }

  if (bankConsumableActionPending()) return;

  // handle input
  if (inventoryGetHasInventoryPage()) {
    int selIdx = inventoryDrawState.SelectedIdx;
    int previousPage = inventoryDrawState.PageIdx;
    int previousFilter = inventoryDrawState.FilterIdx;
    int pageCount = inventoryGetPageCount();
    if (padGetButtonDown(0, PAD_L2) > 0) {                               // PAGE PREVIOUS
      if (pageCount > 1) {
        inventoryDrawState.PageIdx = (inventoryDrawState.PageIdx + pageCount - 1) % pageCount;
        inventoryRequestPage();
      }
    } else if (padGetButtonDown(0, PAD_R2) > 0) {                        // PAGE NEXT
      if (pageCount > 1) {
        inventoryDrawState.PageIdx = (inventoryDrawState.PageIdx + 1) % pageCount;
        inventoryRequestPage();
      }
    } else if (padGetButtonDown(0, PAD_LEFT) > 0) {                      // NAV LEFT
      if (selIdx % INVENTORY_DRAW_WEAPONS_DIM == 0) selIdx += INVENTORY_DRAW_WEAPONS_DIM - 1;
      else --selIdx;
    } else if (padGetButtonDown(0, PAD_RIGHT) > 0) {                     // NAV RIGHT
      if ((selIdx + 1) % INVENTORY_DRAW_WEAPONS_DIM == 0) selIdx -= INVENTORY_DRAW_WEAPONS_DIM - 1;
      else ++selIdx;
    } else if (padGetButtonDown(0, PAD_DOWN) > 0) {                      // NAV DOWN
      selIdx = (selIdx + INVENTORY_DRAW_WEAPONS_DIM) % BANK_MAX_ITEMS;
    } else if (padGetButtonDown(0, PAD_UP) > 0) {                        // NAV UP
      selIdx = (selIdx - INVENTORY_DRAW_WEAPONS_DIM + BANK_MAX_ITEMS) % BANK_MAX_ITEMS;
    } else if (padGetButtonDown(0, PAD_L1) > 0) {                         // TAB LEFT
      selIdx = 0;
      inventoryDrawState.FilterIdx--;
      inventoryDrawState.PageIdx = 0;
      if (inventoryDrawState.FilterIdx < 0) inventoryDrawState.FilterIdx = INVENTORY_TAB_COUNT - 1;
      inventoryRequestPage();
    } else if (padGetButtonDown(0, PAD_R1) > 0) {                         // TAB RIGHT
      selIdx = 0;
      inventoryDrawState.PageIdx = 0;
      inventoryDrawState.FilterIdx = (inventoryDrawState.FilterIdx + 1) % INVENTORY_TAB_COUNT;
      inventoryRequestPage();
    } else if (padGetButtonDown(0, PAD_CROSS) > 0) {                      // EQUIP / UNEQUIP
      if (bankItemIsConsumable(selectedItem)) {
        if (bankCanConsume(selectedItem->MiscData.Type)) {
          inventoryConsumeItem = *selectedItem;
          inventoryDrawState.ShowConsumeDialog = 1;
          uiPlaySound(UI_SOUND_ID_OPEN_DIALOG, 0);
        } else {
          uiPlaySound(UI_SOUND_ID_REJECT, 0);
        }
      } else if (canEquip || alreadyEquipped) {
        int changed = alreadyEquipped ? bankUnequipItem(selectedItem) : bankEquipItem(selectedItem);
        if (changed) {
          playEquipSound(localPlayer);
          inventoryPage.RefreshLocalInventory = 1;
        } else {
          uiPlaySound(UI_SOUND_ID_REJECT, 0);
        }
      } else {
        uiPlaySound(UI_SOUND_ID_REJECT, 0);
      }
    } else if (canSell && padGetButtonDown(0, PAD_SQUARE) > 0) {          // SELL
      inventoryDrawState.ShowSellDialog = 1;
      uiPlaySound(UI_SOUND_ID_OPEN_DIALOG, 0);
    } else if (selectedItem && padGetButtonDown(0, PAD_CIRCLE) > 0) {   // FAVORITE
      if (selectedItem->Notify == RAIDS_ITEM_NOTIFY_FAV) selectedItem->Notify = 0;
      else selectedItem->Notify = RAIDS_ITEM_NOTIFY_FAV;

      bankSendInventoryItemToServer(selectedItem, RAIDS_ITEM_UPDATE_SET_NOTIFY);
      inventoryRequestPage();
      uiPlaySound(UI_SOUND_ID_CHANGE_OPTION, 0);
    }

    if (selIdx != inventoryDrawState.SelectedIdx || previousPage != inventoryDrawState.PageIdx
        || previousFilter != inventoryDrawState.FilterIdx)
      uiPlaySound(UI_SOUND_ID_NAVIGATE, 0);
    inventoryDrawState.SelectedIdx = selIdx;
    inventorySaveState();
  }
}

//--------------------------------------------------------------------------
void inventoryFrameTick(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  // draw
  if (state->MenuOpen == RAIDS_CUSTOM_MENU_INVENTORY) {
    inventoryDraw();
  }
}

//--------------------------------------------------------------------------
void inventoryTick(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  if (shouldCloseMenu()) {
    inventoryClose();
    return;
  }

  if (MapConfig.State->MenuOpen == RAIDS_CUSTOM_MENU_INVENTORY) {

    // return to the last page when selling removes a page
    if (inventoryGetHasInventoryPage() && inventoryDrawState.PageIdx >= inventoryGetPageCount()) {
      inventoryDrawState.PageIdx = inventoryGetPageCount() - 1;
      inventoryDrawState.SelectedIdx = 0;
      inventoryRequestPage();
    }
      
    // refresh changed stacks and let the server prune empty expired records
    long now = timerGetSystemTime();
    if (inventoryGetHasInventoryPage() && inventoryDrawState.FilterIdx == INVENTORY_TAB_MISC
        && bankGetHasConsumables() && !bankConsumableActionPending()
        && now - inventoryConsumableRefreshTime >= (TIME_SECOND / 2) * SYSTEM_TIME_TICKS_PER_MS) {
      int i;
      for (i = 0; i < BANK_MAX_ITEMS; ++i) {
        RaidsInventoryItem_t* item = &inventoryPage.Items[i];
        if (!bankItemIsConsumable(item)) continue;
        int type = item->MiscData.Type;
        if (item->MiscData.Count != bankGetConsumableCount(type)
            || (!item->MiscData.Count && !bankGetConsumableRemainingMs(type))) {
          inventoryConsumableRefreshTime = now;
          bankRequestConsumables();
          inventoryRequestPage();
          break;
        }
      }
    }

    // reset filter when inventory changes while menu is open
    RaidsPlayerBank_t* localBank = bankGetLocalBank();
    if (inventoryPage.RefreshLocalInventory) {
      //inventorySetFilter(inventoryDrawState.FilterIdx);
      inventoryPage.RefreshLocalInventory = 0;
    }

    inventoryHandleInput();
    return;
  }

  int canOpen = canOpenMenu() && padGetButtonDown(0, PAD_LEFT) > 0;
  if (canOpen) {
    inventoryOpen();
  }
}

//--------------------------------------------------------------------------
void inventoryInit(void)
{
  inventoryDrawState.ShowConsumeDialog = 0;
  memset(&inventoryConsumeItem, 0, sizeof(inventoryConsumeItem));
  inventoryConsumableRefreshTime = 0;
}
