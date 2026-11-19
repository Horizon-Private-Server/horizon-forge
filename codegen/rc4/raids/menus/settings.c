#include <libdl/net.h>
#include <libdl/pad.h>
#include <libdl/time.h>
#include <libdl/utils.h>
#include <libdl/ui.h>
#include "game.h"
#include "menus/menu.h"
#include "menus/settings.h"
#include "utils.h"

#define SETTINGS_RETRY_TIME ((long)5 * TIME_SECOND * SYSTEM_TIME_TICKS_PER_MS)
#define SETTINGS_SAVE_DELAY ((long)500 * SYSTEM_TIME_TICKS_PER_MS)
#define SETTINGS_ROW_COUNT (8)

// the patch owns the live values so they survive map hops
RaidsUserSettings_t* settingsUserSettings = NULL;

RaidsUserSettings_t settingsResponse;
RaidsUserSettings_t settingsPendingSave;
volatile int settingsHasResponse = 0;
volatile int settingsAckRevision = 0;
int settingsLoaded = 0;
int settingsRevision = 0;
int settingsSavedRevision = 0;
int settingsSentRevision = 0;
long settingsLastRequest = 0;
long settingsLastSave = 0;
long settingsLastEdit = 0;

int settingsSelectedRow = 0;
int settingsDrawFrom = 0;
int settingsReturnPending = 0;

char* settingsLodNames[] = {
  "Potato",
  "Low",
  "Normal",
  "High"
};

char* settingsLabels[] = {
  "Map Level of Detail",
  "Mob Level of Detail",
  "Ammo Pickup Popups",
  "Contract Progress Bars",
  "Kill XP Popups",
  "Automatic Dallas and Juanita",
  "Dialogue Playback Speed",
  "Spawn Bolt Mobys"
};

char* settingsDescriptions[] = {
  "Lower map detail to reduce graphics load on demanding planets.",
  "Lower mob detail to reduce graphics load when many enemies are present.",
  "Show the ammo gained when you collect an ammo pickup.",
  "Show contract bars above the tracker while the tracker is enabled.",
  "Show XP near the crosshair for your own kills.",
  "Toggle automatic commentary. Scripted map voice lines still play.",
  "Choose Normal or Fast text playback. Instant dialogue stays instant.",
  "Spawn bolts on mob death. When off, receive bolts immediately."
};

//--------------------------------------------------------------------------
void settingsSave(void)
{
  if (!settingsUserSettings || !settingsLoaded || settingsSavedRevision == settingsRevision)
    return;

  void* connection = netGetLobbyServerConnection();
  if (!connection)
    return;

  // wait before retrying an unconfirmed save
  long now = timerGetSystemTime();
  if (settingsSentRevision > settingsSavedRevision && now - settingsLastSave < SETTINGS_RETRY_TIME)
    return;

  // keep the same snapshot until the server confirms it
  if (settingsSentRevision <= settingsSavedRevision) {
    settingsSentRevision = settingsRevision;
    settingsPendingSave = *settingsUserSettings;
  }

  // send pending settings
  struct RaidsSaveSettingsRequest msg = {
    .Settings = settingsPendingSave,
    .AckAddress = (u32)&settingsAckRevision,
    .Revision = settingsSentRevision
  };

  settingsLastSave = now;
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
    CUSTOM_MSG_ID_RAIDS_SAVE_SETTINGS_REQUEST, sizeof(msg), &msg);
}

//--------------------------------------------------------------------------
void settingsOpen(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state || shouldCloseMenu() || state->MenuOpen != RAIDS_CUSTOM_MENU_INVENTORY)
    return;

  state->MenuOpen = RAIDS_CUSTOM_MENU_SETTINGS;
  settingsReturnPending = 0;
  padDisableInput();
  uiPlaySound(UI_SOUND_ID_OPEN_SUBMENU, 0);
}

//--------------------------------------------------------------------------
void settingsClose(int returnToInventory)
{
  struct RaidsState* state = MapConfig.State;
  if (!state || state->MenuOpen != RAIDS_CUSTOM_MENU_SETTINGS) return;

  settingsSave();
  settingsReturnPending = 0;
  state->MenuOpen = returnToInventory ? RAIDS_CUSTOM_MENU_INVENTORY : RAIDS_CUSTOM_MENU_NONE;

  // inventory keeps ownership of player input when returning
  if (!returnToInventory)
    restoreInputAfterMenu();
}

//--------------------------------------------------------------------------
void settingsHandleInput(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state || state->MenuOpen != RAIDS_CUSTOM_MENU_SETTINGS) return;

  if (shouldCloseMenu()) {
    settingsClose(0);
    return;
  }

  // wait for release so inventory does not also handle the back button
  if (settingsReturnPending) {
    if (padGetButton(0, PAD_TRIANGLE) <= 0)
      settingsClose(1);
    return;
  }

  if (padGetButtonDown(0, PAD_TRIANGLE) > 0) {
    settingsSave();
    settingsReturnPending = 1;
    uiPlaySound(UI_SOUND_ID_BACK_SUBMENU, 0);
    return;
  }

  if (!settingsLoaded || !settingsUserSettings) return;

  if (padGetButtonDown(0, PAD_UP) > 0) {
    settingsSelectedRow = (settingsSelectedRow + SETTINGS_ROW_COUNT - 1) % SETTINGS_ROW_COUNT;
    uiPlaySound(UI_SOUND_ID_NAVIGATE, 0);
  } else if (padGetButtonDown(0, PAD_DOWN) > 0) {
    settingsSelectedRow = (settingsSelectedRow + 1) % SETTINGS_ROW_COUNT;
    uiPlaySound(UI_SOUND_ID_NAVIGATE, 0);
  } else {
    int direction = 0;
    if (padGetButtonDown(0, PAD_LEFT) > 0)
      direction = -1;
    else if (padGetButtonDown(0, PAD_RIGHT) > 0 || padGetButtonDown(0, PAD_CROSS) > 0)
      direction = 1;
    if (!direction) return;

    RaidsUserSettings_t updated = *settingsUserSettings;
    u8* value = &updated.MapLod;
    int flag = 0;
    int count = 3;
#if DEBUG
    count = 4;
#endif
    if (settingsSelectedRow == 1) {
      value = &updated.MobLod;
      count = 4;
    } else if (settingsSelectedRow == 2) {
      flag = RAIDS_USER_SETTINGS_AMMO_DROP_POPUPS;
    } else if (settingsSelectedRow == 3) {
      flag = RAIDS_USER_SETTINGS_CONTRACT_PROGRESS_BARS;
    } else if (settingsSelectedRow == 4) {
      flag = RAIDS_USER_SETTINGS_KILL_XP_POPUPS;
    } else if (settingsSelectedRow == 5) {
      flag = RAIDS_USER_SETTINGS_ANNOUNCER_COMMENTARY_DISABLED;
    } else if (settingsSelectedRow == 6) {
      flag = RAIDS_USER_SETTINGS_FAST_DIALOGUE;
    } else if (settingsSelectedRow == 7) {
      flag = RAIDS_USER_SETTINGS_BOLT_MOBYS_DISABLED;
    }

    if (flag)
      updated.Flags ^= flag;
    else
      *value = (*value + direction + count) % count;
    *settingsUserSettings = updated;
    ++settingsRevision;
    settingsLastEdit = timerGetSystemTime();

    uiPlaySound(UI_SOUND_ID_CHANGE_OPTION, 0);
  }
}

//--------------------------------------------------------------------------
void settingsTick(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;
  settingsUserSettings = state->Settings;
  if (!settingsUserSettings) return;

  long now = timerGetSystemTime();

  // load account settings
  if (!settingsLoaded) {
    if (settingsHasResponse) {
      // copy the response once so late retries cannot overwrite local edits
      // validate values before using them to index menu labels
      if (settingsResponse.MapLod <= 3 && settingsResponse.MobLod <= 3 && !(settingsResponse.Flags & ~(RAIDS_USER_SETTINGS_AMMO_DROP_POPUPS | RAIDS_USER_SETTINGS_CONTRACT_PROGRESS_BARS | RAIDS_USER_SETTINGS_KILL_XP_POPUPS | RAIDS_USER_SETTINGS_ANNOUNCER_COMMENTARY_DISABLED | RAIDS_USER_SETTINGS_FAST_DIALOGUE | RAIDS_USER_SETTINGS_BOLT_MOBYS_DISABLED))) {
        *settingsUserSettings = settingsResponse;
        settingsLoaded = 1;
      } else {
        settingsHasResponse = 0;
      }
    }

    // retry if the account response timed out
    if (!settingsLoaded && (!settingsLastRequest || now - settingsLastRequest >= SETTINGS_RETRY_TIME)) {
      void* connection = netGetLobbyServerConnection();
      if (connection) {
        struct RaidsGetSettingsRequest msg = {
          .DestAddress = (u32)&settingsResponse,
          .DestHasFlagAddress = (u32)&settingsHasResponse
        };

        settingsLastRequest = now;
        netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX,
          CUSTOM_MSG_ID_RAIDS_GET_SETTINGS_REQUEST, sizeof(msg), &msg);
      }
    }
  }

  // accept confirmed saves without moving back to an older revision
  int ack = settingsAckRevision;
  if (ack > settingsSavedRevision && ack <= settingsSentRevision)
    settingsSavedRevision = ack;

  // keep saving during the hop countdown after menus close
  // wait for input to settle before saving
  if (now - settingsLastEdit >= SETTINGS_SAVE_DELAY)
    settingsSave();
  settingsHandleInput();
}

//--------------------------------------------------------------------------
void settingsFrameTick(void)
{
  struct RaidsState* state = MapConfig.State;
  if (!state || state->MenuOpen != RAIDS_CUSTOM_MENU_SETTINGS || shouldCloseMenu()) return;

  Window_t window;
  Window_t footer;
  windowCreate(&window, SCREEN_WIDTH * 0.5, SCREEN_HEIGHT * 0.5, 0, 0, 420, 240, TEXT_ALIGN_MIDDLECENTER);
  menuDrawFrame(&window, "Raids Settings", RAIDS_MENU_TITLE_HEIGHT);
  windowCreateFrom(&footer, &window, 0, 0, window.Width, RAIDS_MENU_FOOTER_HEIGHT, TEXT_ALIGN_BOTTOMCENTER);
  menuDrawFooter(&footer, "\x1D \x1C SETTING    \x1B \x1A CHANGE    \x12 BACK");

  const RaidsUserSettings_t* current = settingsLoaded ? settingsUserSettings : NULL;
  if (!current) {
    menuDrawShadowedBox(&window, 8, 40, window.Width - 16 - RAIDS_MENU_SHADOW_OFFSET, 28, RAIDS_MENU_OPTION_COLOR);
    windowDrawText(&window, TEXT_ALIGN_TOPLEFT, 16, 48, 0.8, RAIDS_MENU_SECONDARY_COLOR,
      "Loading account settings...", -1, TEXT_ALIGN_TOPLEFT);
    menuDrawFrameBorder(&window);
    return;
  }

  const float rowWidth = window.Width - 16 - RAIDS_MENU_SHADOW_OFFSET;
  const float descriptionY = window.Height - RAIDS_MENU_FOOTER_HEIGHT - RAIDS_MENU_PADDING - 16;
  int visibleRows;
  float rowStride = menuGetListRowStride(descriptionY - 32 - RAIDS_MENU_LIST_SPACING, 20, &visibleRows);
  float rowHeight = rowStride - RAIDS_MENU_LIST_SPACING - RAIDS_MENU_SHADOW_OFFSET;
  menuDrawListRows(&window, 8, 32, rowWidth, rowHeight, rowStride, visibleRows);
  if (settingsSelectedRow < settingsDrawFrom) settingsDrawFrom = settingsSelectedRow;
  if (settingsSelectedRow >= settingsDrawFrom + visibleRows) settingsDrawFrom = settingsSelectedRow - visibleRows + 1;
  int i;
  for (i = settingsDrawFrom; i < SETTINGS_ROW_COUNT && i < settingsDrawFrom + visibleRows; ++i) {
    float y = 36 + rowStride * (i - settingsDrawFrom);
    if (i == settingsSelectedRow)
      menuDrawSelection(&window, 8, y - 4, rowWidth, rowHeight, 1);

    windowDrawText(&window, TEXT_ALIGN_TOPLEFT, 16, y, 0.8, RAIDS_MENU_TEXT_COLOR,
      settingsLabels[i], -1, TEXT_ALIGN_TOPLEFT);

    char* value;
    if (i < 2) {
      value = settingsLodNames[i == 0 ? current->MapLod : current->MobLod];
    } else if (i == 5) {
      value = current->Flags & RAIDS_USER_SETTINGS_ANNOUNCER_COMMENTARY_DISABLED ? "Off" : "On";
    } else if (i == 6) {
      value = current->Flags & RAIDS_USER_SETTINGS_FAST_DIALOGUE ? "Fast" : "Normal";
    } else if (i == 7) {
      value = current->Flags & RAIDS_USER_SETTINGS_BOLT_MOBYS_DISABLED ? "Off" : "On";
    } else {
      int flag = i == 2 ? RAIDS_USER_SETTINGS_AMMO_DROP_POPUPS
        : i == 3 ? RAIDS_USER_SETTINGS_CONTRACT_PROGRESS_BARS : RAIDS_USER_SETTINGS_KILL_XP_POPUPS;
      value = current->Flags & flag ? "On" : "Off";
    }
    windowDrawText(&window, TEXT_ALIGN_TOPLEFT, window.Width - 16, y, 0.8, RAIDS_MENU_TEXT_COLOR,
      value, -1, TEXT_ALIGN_TOPRIGHT);
  }

  menuDrawShadowedBox(&window, 8, descriptionY, rowWidth, 20, RAIDS_MENU_OPTION_COLOR);
  windowDrawText(&window, TEXT_ALIGN_BOTTOMLEFT, 16, -RAIDS_MENU_FOOTER_HEIGHT - RAIDS_MENU_PADDING, 0.65, RAIDS_MENU_SECONDARY_COLOR,
    settingsDescriptions[settingsSelectedRow], -1, TEXT_ALIGN_BOTTOMLEFT);
  menuDrawFrameBorder(&window);
}

//--------------------------------------------------------------------------
void settingsAmmoPopup(int playerId, int messageId, int amount)
{
  if (!settingsUserSettings || (settingsUserSettings->Flags & RAIDS_USER_SETTINGS_AMMO_DROP_POPUPS))
    ((void (*)(int, int, int))0x005401c8)(playerId, messageId, amount);
}

//--------------------------------------------------------------------------
void settingsInit(void)
{
  settingsUserSettings = MapConfig.State ? MapConfig.State->Settings : NULL;
  // hook pickup messages on each map load
  // pickup code already computes the actual ammo gained before this call
  HOOK_JAL(0x003ac400, &settingsAmmoPopup);
}

//--------------------------------------------------------------------------
void settingsCleanup(void)
{
  settingsClose(0);
  settingsSave();
}
