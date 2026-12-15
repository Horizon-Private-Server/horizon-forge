/***************************************************
 * FILENAME :    hud.c
 *
 * DESCRIPTION :
 *      Shared skill cooldown bars and nearby gold bolt indicator.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <tamtypes.h>
#include <libdl/color.h>
#include <libdl/game.h>
#include <libdl/graphics.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/string.h>
#include <libdl/utils.h>

#include "classes/skills.h"
#include "classes/internal.h"
#include "common.h"
#include "game.h"
#include "menus/menu.h"
#include "mobys/collectible.h"
#include "utils.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define SKILLS_GOLD_BOLT_CACHE_TICKS      (6)
#define SKILLS_COOLDOWN_HUD_ICON_SIZE     (24)
#define SKILLS_COOLDOWN_HUD_SPACING       (4)
#define SKILLS_COOLDOWN_HUD_BOTTOM        (5)
#define SKILLS_COOLDOWN_HUD_ACTIVE_COLOR  (0x804080FF)
#define SKILLS_COOLDOWN_HUD_BAR_COLOR     (0x80FFFFFF)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct SkillsCooldownHudEntry
{
  int Registered;
  int IconTexId;
  u32 Color;
  float Cooldown;
  int ShowCooldownBar;
  int ShowProgressBar;
  float Progress;
  u32 BarColor;
  int Active;
};

struct SkillsGoldBoltState
{
  u32 CollectiblesMask;
  int CacheTicks;
  int HasNearby;
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct SkillsCooldownHudEntry skillsCooldownHud[RAIDS_CLASS_SKILL_COUNT];
struct SkillsGoldBoltState skillsGoldBoltState;

// gold bolt indicator and cooldown hud
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int skillsHasNearbyGoldBolt(Player* player)
{
  if (!skillsPlayerIsReady(player) || MapConfig.State->CurrentMapStats.Invalid
      || skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR) <= 0) {
    memset(&skillsGoldBoltState, 0, sizeof(skillsGoldBoltState));
    return 0;
  }

  if (skillsGoldBoltState.CacheTicks > 0)
    --skillsGoldBoltState.CacheTicks;

  u32 collectiblesMask = MapConfig.State->CurrentMapStats.CollectiblesMask;
  if (skillsGoldBoltState.CollectiblesMask == collectiblesMask
      && skillsGoldBoltState.CacheTicks > 0)
    return skillsGoldBoltState.HasNearby;

  skillsGoldBoltState.CollectiblesMask = collectiblesMask;
  skillsGoldBoltState.CacheTicks = SKILLS_GOLD_BOLT_CACHE_TICKS;
  skillsGoldBoltState.HasNearby = 0;

  Moby* moby = mobyListGetStart();
  while ((moby = mobyFindNextByOClass(moby, COLLECTIBLE_OCLASS))) {
    if (!mobyIsDestroyed(moby) && moby->PVar) {
      int index = ((struct CollectiblePVar*)moby->PVar)->Index;
      if (index >= 0 && index < 32 && !(collectiblesMask & (1U << index))
          && vector_sqrdistance(player->PlayerPosition, moby->Position) <= 400) {
        skillsGoldBoltState.HasNearby = 1;
        break;
      }
    }
    ++moby;
  }
  return skillsGoldBoltState.HasNearby;
}

//--------------------------------------------------------------------------
void skillsGoldIndicatorTick(Player* player)
{
  if (skillsHasNearbyGoldBolt(player))
    skillsRegisterCooldown(RAIDS_CLASS_SKILL_GOLD_BOLT_INDICATOR, 4, 0x8000DFFF, 0, 0);
}

//--------------------------------------------------------------------------
void skillsRegisterCooldown(enum RaidsClassSkillId skillId, int iconTexId, u32 color, float cooldown, int showCooldownBar)
{
  if (!skillsIsValid(skillId) || iconTexId < 0) return;

  struct SkillsCooldownHudEntry* entry = &skillsCooldownHud[skillId];
  entry->Registered = 1;
  entry->IconTexId = iconTexId;
  entry->Color = color;
  entry->Cooldown = clamp(cooldown, 0, 1);
  entry->ShowCooldownBar = showCooldownBar != 0;
  entry->ShowProgressBar = 0;
  entry->Progress = 0;
  entry->BarColor = 0;
  entry->Active = 0;
}

//--------------------------------------------------------------------------
void skillsRegisterPowerupCooldown(enum RaidsClassSkillId skillId, int iconTexId, float cooldown, float progress, int active)
{
  if (!skillsIsValid(skillId) || iconTexId < 0) return;
  skillsRegisterCooldown(skillId, iconTexId, 0x80FFFFFF, cooldown, 1);
  struct SkillsCooldownHudEntry* entry = &skillsCooldownHud[skillId];
  entry->ShowProgressBar = 1;
  entry->Progress = clamp(progress, 0, 1);
  entry->Active = active != 0;
}

//--------------------------------------------------------------------------
void skillsRegisterProgressCooldown(enum RaidsClassSkillId skillId, int iconTexId, u32 iconColor, u32 barColor, float cooldown, float progress)
{
  if (!skillsIsValid(skillId) || iconTexId < 0) return;

  skillsRegisterCooldown(skillId, iconTexId, iconColor, cooldown, 1);
  struct SkillsCooldownHudEntry* entry = &skillsCooldownHud[skillId];
  entry->ShowProgressBar = 1;
  entry->Progress = clamp(progress, 0, 1);
  entry->BarColor = cooldown > 0 ? SKILLS_COOLDOWN_HUD_ACTIVE_COLOR : barColor;
}

//--------------------------------------------------------------------------
void skillsDrawCooldowns(void)
{
  int i, count = 0;
  for (i = 0; i < COUNT_OF(skillsCooldownHud); ++i)
    count += skillsCooldownHud[i].Registered != 0;
  if (!count) return;

  float iconSize = SKILLS_COOLDOWN_HUD_ICON_SIZE;
  float spacing = SKILLS_COOLDOWN_HUD_SPACING;
  float barHeight = 2;
  // wrap icons into rows in skill order
  int columns = (int)((SCREEN_WIDTH - 40 + spacing) / (iconSize + spacing));
  if (columns < 1) columns = 1;
  if (columns > count) columns = count;
  int rows = (count + columns - 1) / columns;
  float cellHeight = iconSize + barHeight + spacing;
  Window_t window;
  windowCreate(&window, SCREEN_WIDTH * 0.5f, SCREEN_HEIGHT - SKILLS_COOLDOWN_HUD_BOTTOM,
    0, 0, columns * (iconSize + spacing) - spacing, rows * cellHeight - spacing, TEXT_ALIGN_BOTTOMCENTER);
  windowSetScreen(&window, 0);

  int index = 0;
  for (i = 0; i < COUNT_OF(skillsCooldownHud); ++i) {
    struct SkillsCooldownHudEntry* entry = &skillsCooldownHud[i];
    if (!entry->Registered) continue;

    float x = (index % columns) * (iconSize + spacing);
    float y = (index / columns) * cellHeight;
    u32 color = colorLerp(0, entry->Color, entry->Cooldown > 0 ? 0.5f : 1.0f);
    windowDrawSprite(&window, TEXT_ALIGN_TOPLEFT, x + 1, y + 1, iconSize, iconSize,
      entry->IconTexId, 0x20000000, TEXT_ALIGN_TOPLEFT);
    windowDrawSprite(&window, TEXT_ALIGN_TOPLEFT, x, y, iconSize, iconSize,
      entry->IconTexId, color, TEXT_ALIGN_TOPLEFT);
    if ((entry->ShowCooldownBar && entry->Cooldown > 0) || entry->ShowProgressBar) {
      float progress = entry->Cooldown > 0 ? entry->Cooldown : entry->Progress;
      u32 barColor = entry->BarColor;
      if (!barColor)
        barColor = entry->Active ? SKILLS_COOLDOWN_HUD_ACTIVE_COLOR : SKILLS_COOLDOWN_HUD_BAR_COLOR;
      windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, x, y + iconSize, iconSize, barHeight,
        RAIDS_MENU_TRACK_COLOR, TEXT_ALIGN_TOPLEFT);
      windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, x, y + iconSize, ceilf(iconSize * progress), barHeight,
        barColor, TEXT_ALIGN_TOPLEFT);
    }
    ++index;
  }
}

//--------------------------------------------------------------------------
void skillsHudBeginTick(void)
{
  memset(skillsCooldownHud, 0, sizeof(skillsCooldownHud));
}

//--------------------------------------------------------------------------
void skillsHudInit(void)
{
  skillsHudBeginTick();
  memset(&skillsGoldBoltState, 0, sizeof(skillsGoldBoltState));
}
