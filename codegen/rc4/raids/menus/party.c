/***************************************************
 * FILENAME :		party.c
 *
 * DESCRIPTION :
 * 		Party status overlay.
 */

#include <libdl/game.h>
#include <libdl/gamesettings.h>
#include <libdl/graphics.h>
#include <libdl/hud.h>
#include <libdl/math.h>
#include <libdl/moby.h>
#include <libdl/net.h>
#include <libdl/pad.h>
#include <libdl/patch.h>
#include <libdl/player.h>
#include <libdl/spawnpoint.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/team.h>
#include <libdl/time.h>
#include <libdl/utils.h>

#include "bank/bank.h"
#include "bank/banktitles.h"
#include "classes/classes.h"
#include "game.h"
#include "menus/menu.h"
#include "mobys/npc.h"
#include "menus/party.h"
#include "utils.h"

#define PARTY_BROADCAST_INTERVAL_TICKS     (15 * TPS)
#define PARTY_MEMBER_TIMEOUT_TICKS         (3 * PARTY_BROADCAST_INTERVAL_TICKS)
#define PARTY_COLUMN_GAP                   (6)
#define PARTY_NAME_MAX_WIDTH_RATIO         (0.5f)

enum PartyMenu
{
  PARTY_MENU_PATCH = -1,
  PARTY_MENU_START = -2,
  PARTY_MENU_SCOREBOARD = -3,
};

struct PartyMember
{
  int ClientId;
  int HeroLevel;
  int ClassLevel;
  char ClassName[32];
  int Menu;
  int ZoneIdx;
  int TalkingNpcUid;
  int Title;
};

struct PartyState
{
  struct PartyMember Members[GAME_MAX_PLAYERS];
  int ValidTicks[GAME_MAX_PLAYERS];
  struct PartyMember LastBroadcast;
  int BroadcastTicks;
  int IsHidden;
} partyState;

//--------------------------------------------------------------------------
int partyGetZoneIdx(Player* player)
{
  if (!player) return -1;

  // match player difficulty zoning
  int i;
  for (i = 0; i < mapDifficultyZonesCount; ++i) {
    int cuboidIdx = mapDifficultyZones[i].CuboidIdx;
    if (cuboidIdx < 0 || cuboidIdx >= spawnPointGetCount()) continue;
    SpawnPoint* cuboid = spawnPointGet(cuboidIdx);
    if (cuboid && spawnPointIsPointInside(cuboid, player->PlayerPosition, NULL)) return i;
  }

  return -1;
}

//--------------------------------------------------------------------------
char* partyGetActivityName(int menu, int zoneIdx, int talkingNpcUid, char* buf, int bufSize)
{
  switch (menu) {
    case PARTY_MENU_PATCH: return "Patch Menu";
    case PARTY_MENU_START: return "Start Menu";
    case PARTY_MENU_SCOREBOARD: return "Scoreboard";
    case RAIDS_CUSTOM_MENU_NONE:
      if (talkingNpcUid >= 0) {
        Moby* npc = mobyFindByUID(talkingNpcUid);
        if (npc && !mobyIsDestroyed(npc) && npc->OClass == NPC_MOBY_OCLASS && npc->PVar) {
          char* name = npcGetPVars(npc)->Name;
          snprintf(buf, bufSize, "Talking to %.32s", name && name[0] ? name : "NPC");
          return buf;
        }
      }
      if (zoneIdx >= 0 && zoneIdx < mapDifficultyZonesCount && mapDifficultyZones[zoneIdx].Name[0])
        return mapDifficultyZones[zoneIdx].Name;
      return isOnHubWorld() ? "Exploring Hub" : "Exploring";
    case RAIDS_CUSTOM_MENU_INVENTORY: return "Inventory";
    case RAIDS_CUSTOM_MENU_LEVELSELECT: return "Planet Select";
    case RAIDS_CUSTOM_MENU_STORE: return "Store";
    case RAIDS_CUSTOM_MENU_SKILLS: return "Skills";
    case RAIDS_CUSTOM_MENU_UPGRADE: return "Weapon Upgrader";
    case RAIDS_CUSTOM_MENU_CONTRACTS: return "Contracts";
    case RAIDS_CUSTOM_MENU_WELCOME: return "Welcome";
    case RAIDS_CUSTOM_MENU_DEBUG: return "Debug";
    case RAIDS_CUSTOM_MENU_SETTINGS: return "Settings";
    case RAIDS_CUSTOM_MENU_TITLES: return "Titles";
    case RAIDS_CUSTOM_MENU_RESERVED_FOR_MAP: return isOnHubWorld() ? "Classes" : "In menu";
    case RAIDS_CUSTOM_MENU_RESERVED_FOR_MAP + 1: return isOnHubWorld() ? "Help Desk" : "In menu";
  }
  return "In menu";
}

//--------------------------------------------------------------------------
int partyOnMemberRemote(void* connection, void* data)
{
  struct PartyMember msg;
  memcpy(&msg, data, sizeof(msg));

  GameSettings* gs = gameGetSettings();
  if (!gs || !MapConfig.State || msg.ClientId < 0) return sizeof(msg);

  // validate member data
  msg.ClassName[sizeof(msg.ClassName) - 1] = 0;
  if (msg.HeroLevel < 1 || msg.HeroLevel > LEVELUP_MAX_PLAYER_LEVEL + 1) msg.HeroLevel = 0;
  if (msg.ClassLevel < 0 || msg.ClassLevel > RAIDS_CLASS_MAX_LEVEL || !msg.ClassName[0]) {
    msg.ClassLevel = 0;
    msg.ClassName[0] = 0;
  }
  if (msg.ZoneIdx < 0 || msg.ZoneIdx >= mapDifficultyZonesCount) msg.ZoneIdx = -1;

  if (msg.Title < 0 || msg.Title >= RAIDS_PLAYER_TITLE_COUNT) msg.Title = 0;

  // update matching players
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if ((s8)gs->PlayerClients[i] != msg.ClientId) continue;
    partyState.Members[i] = msg;
    partyState.ValidTicks[i] = PARTY_MEMBER_TIMEOUT_TICKS;
  }

  return sizeof(msg);
}

//--------------------------------------------------------------------------
void partyTick(void)
{
  if (!MapConfig.State || !isInGame() || gameHasEnded() || hasPendingWorldHop()) return;

  GameSettings* gs = gameGetSettings();
  if (!gs) return;

  // toggle overlay
  if (MapConfig.State->MenuOpen == RAIDS_CUSTOM_MENU_NONE && !gameIsAnyStartMenuOpen()
      && !PATCH_POINTERS_PATCHMENU && !PATCH_POINTERS_SCOREBOARD && padGetButtonDown(0, PAD_L3) > 0) {
    partyState.IsHidden = !partyState.IsHidden;
  }

  // expire stale member data
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if (partyState.ValidTicks[i] > 0) --partyState.ValidTicks[i];
    if ((s8)gs->PlayerClients[i] != partyState.Members[i].ClientId)
      partyState.ValidTicks[i] = 0;
  }

  // get local activity
  RaidsPlayerBank_t* bank = bankGetLocalBank();
  struct PartyMember msg = {
    .ClientId = gameGetMyClientId(),
    .Menu = MapConfig.State->MenuOpen,
    .ZoneIdx = partyGetZoneIdx(playerGetFromSlot(0)),
    .TalkingNpcUid = -1
  };
  if (PATCH_POINTERS_PATCHMENU) msg.Menu = PARTY_MENU_PATCH;
  else if (gameIsAnyStartMenuOpen()) msg.Menu = PARTY_MENU_START;
  else if (PATCH_POINTERS_SCOREBOARD) msg.Menu = PARTY_MENU_SCOREBOARD;

  // keep the conversation activity until it closes or loses focus
  if (msg.Menu == RAIDS_CUSTOM_MENU_NONE) {
    Moby* npc = dialogSequenceGetLocalNpc();
    if (npc) msg.TalkingNpcUid = npc->UID;
  }

  // get hero and class levels
  if (bank && bankGetHasAccount()) {
    msg.HeroLevel = bankGetLevel() + 1;
    msg.Title = bank->Account.EquippedTitle;
  }
  const RaidsClassDef_t* classDef = bank ? classesGetDefinition(bank->EquippedClassProgress.ClassType) : NULL;
  if (bank && bankGetHasAccount() && bankGetHasEquippedClassProgress() && classDef) {
    msg.ClassLevel = bankGetClassLevel(&bank->EquippedClassProgress, bankGetClassXP(bank->EquippedClassProgress.ClassType));
    safe_strcpy(msg.ClassName, classesGetName(bank->EquippedClassProgress.ClassType, msg.ClassLevel), sizeof(msg.ClassName));
    msg.ClassName[sizeof(msg.ClassName) - 1] = 0;
  }

  // update local member
  partyOnMemberRemote(NULL, &msg);

  // send changes immediately, otherwise refresh every 15 seconds
  if (partyState.BroadcastTicks > 0) --partyState.BroadcastTicks;
  if (partyState.BroadcastTicks && memcmp(&msg, &partyState.LastBroadcast, sizeof(msg)) == 0) return;

  void* connection = netGetDmeServerConnection();
  if (!connection) return;

  netBroadcastCustomAppMessage(NET_DELIVERY_CRITICAL, connection, CUSTOM_MSG_PARTY_MEMBER, sizeof(msg), &msg);
  partyState.LastBroadcast = msg;
  partyState.BroadcastTicks = PARTY_BROADCAST_INTERVAL_TICKS;
}

//--------------------------------------------------------------------------
void partyDrawMember(Window_t* window, float x, float y, float width, char* name, u32 nameColor,
  int heroLevel, char* className, int classLevel, int title, char* activity)
{
  char buf[64];
  char level[16];
  char suffix[32];
  int hasClass = className && className[0];
  int hasTitle = title > 0 && title < RAIDS_PLAYER_TITLE_COUNT;
  char* classText = hasClass ? className : "Class: --";
  snprintf(buf, sizeof(buf), "%.16s", name);
  char* classSuffix = hasClass ? bankGetClassLevelSuffix(classLevel) : "";
  if (heroLevel > 0) snprintf(level, sizeof(level), "Lv%d", heroLevel);
  else strcpy(level, "Lv--");
  snprintf(suffix, sizeof(suffix), "%s%s%s", classSuffix, classSuffix[0] ? " - " : "- ", level);
  float suffixWidth = gfxGetFontWidth(suffix, -1, 0.5);
  float suffixGap = suffix[0] ? 2 : 0;
  float classWidth = minf(gfxGetFontWidth(classText, -1, 0.5) + suffixGap + suffixWidth, width - PARTY_COLUMN_GAP);
  float activityWidth = width - classWidth - PARTY_COLUMN_GAP;
  float nameWidth = hasTitle ? minf(gfxGetFontWidth(buf, -1, 0.6), width * PARTY_NAME_MAX_WIDTH_RATIO) : width;
  float titleWidth = width - nameWidth - PARTY_COLUMN_GAP;

  // give the title any space the name does not need, up to half the row for long names
  menuDrawFittedText(window, x, y, nameWidth, 0.6, nameColor, buf, TEXT_ALIGN_TOPLEFT);
  if (hasTitle)
    menuDrawFittedText(window, x + width, y + 1, titleWidth, 0.5,
      bankGetTitleColor(title), bankGetTitleName(title), TEXT_ALIGN_TOPRIGHT);

  // give the class and levels their natural width before fitting the activity
  float drawnClassWidth = menuDrawFittedText(window, x, y + 11, classWidth - suffixWidth - suffixGap,
    0.5, RAIDS_MENU_SECONDARY_COLOR, classText, TEXT_ALIGN_TOPLEFT);
  if (suffixWidth > 0)
    menuDrawFittedText(window, x + drawnClassWidth + suffixGap, y + 11, suffixWidth,
      0.5, RAIDS_MENU_SECONDARY_COLOR, suffix, TEXT_ALIGN_TOPLEFT);
  if (activityWidth > 0)
    menuDrawFittedText(window, x + width, y + 11, activityWidth, 0.5, 0x80B0B050, activity, TEXT_ALIGN_TOPRIGHT);
}

//--------------------------------------------------------------------------
void partyDraw(void)
{
  float width = PARTY_OVERLAY_WIDTH;
  const float padding = 4;
  const float headerHeight = PARTY_OVERLAY_HEADER_HEIGHT;
  const float rowHeight = PARTY_OVERLAY_ROW_HEIGHT;
  GameSettings* gs = gameGetSettings();
  struct RaidsState* state = MapConfig.State;

  if (!gs || !state || !isInGame() || gameHasEnded() || hasPendingWorldHop()) return;
  if (state->MenuOpen != RAIDS_CUSTOM_MENU_NONE || gameIsAnyStartMenuOpen() || PATCH_POINTERS_PATCHMENU != 0) return;
  if (PATCH_POINTERS_SCOREBOARD) return;

  // count party members
  int count = 0;
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if ((s8)gs->PlayerClients[i] >= 0) ++count;
  }
  if (!count) return;

  // setup draw state
  Window_t window;
  char strBuf[64];
  char* toggleText = partyState.IsHidden ? "L3 SHOW" : "L3 HIDE";
  float toggleWidth = gfxGetFontWidth(toggleText, -1, 0.55);
  snprintf(strBuf, sizeof(strBuf), "Party (%d)", count);
  if (partyState.IsHidden)
    width = 2*padding + gfxGetFontWidth(strBuf, -1, 0.6) + 8 + toggleWidth;
  float height = partyState.IsHidden ? headerHeight : headerHeight + count*rowHeight + padding;

  // leave room for planet difficulty and timer
  float top = isOnHubWorld() ? 64 : PARTY_OVERLAY_MAP_TOP;
  windowCreate(&window, SCREEN_WIDTH, 0, -PARTY_OVERLAY_RIGHT, top, width, height, TEXT_ALIGN_TOPRIGHT);

  // draw collapsed header
  if (partyState.IsHidden) {
    menuDrawFittedText(&window, padding, headerHeight * 0.5, width - 2*padding - toggleWidth - 8, 0.6,
      RAIDS_MENU_SECONDARY_COLOR, strBuf, TEXT_ALIGN_MIDDLELEFT);
    menuDrawFittedText(&window, width - padding, headerHeight * 0.5, toggleWidth, 0.55,
      RAIDS_MENU_SECONDARY_COLOR, toggleText, TEXT_ALIGN_MIDDLERIGHT);
    return;
  }

  // draw frame and header
  windowFill(&window, 0x70404040);
  windowBorder(&window, RAIDS_MENU_BORDER_COLOR, 1, 1, 1, 1);
  menuDrawFittedText(&window, padding, headerHeight * 0.5, width - 2*padding - toggleWidth - 8, 0.6,
    RAIDS_MENU_SECONDARY_COLOR, strBuf, TEXT_ALIGN_MIDDLELEFT);
  menuDrawFittedText(&window, width - padding, headerHeight * 0.5, toggleWidth, 0.55,
    RAIDS_MENU_SECONDARY_COLOR, toggleText, TEXT_ALIGN_MIDDLERIGHT);
  windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, padding, headerHeight - 1, width - 2*padding, 1, RAIDS_MENU_TRACK_COLOR, TEXT_ALIGN_TOPLEFT);

  // draw party members
  int row = 0;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if ((s8)gs->PlayerClients[i] < 0) continue;

    struct PartyMember* member = &partyState.Members[i];
    int hasData = partyState.ValidTicks[i] > 0 && member->ClientId == (s8)gs->PlayerClients[i];
    char activityBuf[64];
    char* activity = hasData
      ? partyGetActivityName(member->Menu, member->ZoneIdx, member->TalkingNpcUid, activityBuf, sizeof(activityBuf))
      : "Syncing...";
    float y = headerHeight + row*rowHeight + 2;
    int team = (u8)gs->PlayerTeams[i];
    u32 nameColor = team <= TEAM_WHITE ? hudGetTeamColor(team, 1) : RAIDS_MENU_TEXT_COLOR;
    partyDrawMember(&window, padding, y, width - 2*padding, gs->PlayerNames[i], nameColor,
      hasData ? member->HeroLevel : 0, hasData ? member->ClassName : NULL,
      hasData ? member->ClassLevel : 0, hasData ? member->Title : 0, activity);
    ++row;
  }
}

//--------------------------------------------------------------------------
void partyInit(int showByDefault)
{
  memset(&partyState, 0, sizeof(partyState));
  partyState.IsHidden = !showByDefault;
  netInstallCustomMsgHandler(CUSTOM_MSG_PARTY_MEMBER, &partyOnMemberRemote);
}

//--------------------------------------------------------------------------
void partyCleanup(void)
{
  netUninstallCustomMsgHandler(CUSTOM_MSG_PARTY_MEMBER, &partyOnMemberRemote);
}
