/***************************************************
 * FILENAME :    skillfield.c
 *
 * DESCRIPTION :
 *      Networked support field pulses, rendering and lifecycle.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <float.h>

#include <libdl/camera.h>
#include <libdl/color.h>
#include <libdl/game.h>
#include <libdl/gamesettings.h>
#include <libdl/graphics.h>
#include <libdl/guber.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/utils.h>
#include <libdl/weapon.h>

#include "mobys/skillfield.h"
#include "classes/skills.h"
#include "common.h"
#include "game.h"
#include "maputils.h"
#include "utils.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define SKILLFIELD_HILL_OPACITY_MULTIPLIER (0.5)
#define SKILLFIELD_HILL_HEIGHT (1.5)
#define SKILLFIELD_HILL_COLOR_ALL (0x00E0E080)
#define SKILLFIELD_ICON_SIZE (0.5f)
#define SKILLFIELD_LIFETIME_BAR_HEIGHT (0.06f)
#define SKILLFIELD_LIFETIME_BAR_GAP (0.08f)
#define SKILLFIELD_LIFETIME_BAR_COLOR (0x804080FF)
#define SKILLFIELD_LIFETIME_BAR_BACKGROUND (0x60000000)
#define SKILLFIELD_DAMAGE_ENTRY_MS (TIME_SECOND / 2)
#define SKILLFIELD_DAMAGE_PULSE_MS (TIME_SECOND)
#define SKILLFIELD_DAMAGE_MAX_MS (3 * TIME_SECOND)
#define SKILLFIELD_HACKING_CARRYOVER_MS (TIME_SECOND)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct SkillFieldDamageBoost
{
  Player* Player;
  float Bonus;
  float PendingBonus;
  int RemainingMs;
  int LastPulseTime;
  int PendingPulseTime;
  u8 PendingPulsed;
  u8 HasPulsed;
};

struct SkillFieldHackingBoost
{
  Player* Player;
  float Bonus;
  float PendingBonus;
  int RemainingMs;
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct SkillFieldDamageBoost skillfieldDamageBoosts[GAME_MAX_PLAYERS];
struct SkillFieldHackingBoost skillfieldHackingBoosts[GAME_MAX_PLAYERS];
int skillfieldLastTickTime;

//--------------------------------------------------------------------------
// field effects
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int skillfieldArgsAreValid(struct SkillFieldSpawnArgs* args)
{
  int i;
  for (i = 0; i < 3; ++i) {
    if (!(args->Position[i] >= -FLT_MAX && args->Position[i] <= FLT_MAX)) return 0;
  }

  if (args->Type == SKILLFIELD_TYPE_NONE || (args->Type & ~SKILLFIELD_TYPE_ALL)) return 0;
  if ((args->Type & SKILLFIELD_TYPE_HEALING) && !(args->HealingAmount > 0 && args->HealingAmount <= FLT_MAX))
    return 0;
  if ((args->Type & SKILLFIELD_TYPE_AMMO) && !(args->AmmoFraction > 0 && args->AmmoFraction <= FLT_MAX))
    return 0;
  if ((args->Type & SKILLFIELD_TYPE_SHIELD) && !(args->ShieldFraction > 0 && args->ShieldFraction <= FLT_MAX))
    return 0;
  if ((args->Type & SKILLFIELD_TYPE_DAMAGE) && !(args->DamageBonus > 0 && args->DamageBonus <= FLT_MAX))
    return 0;
  if ((args->Type & SKILLFIELD_TYPE_HACKING) && !(args->HackingBonus > 0 && args->HackingBonus <= FLT_MAX))
    return 0;

  if (args->CasterPlayerId >= GAME_MAX_PLAYERS) return 0;
  if (args->CasterClassType >= BANK_MAX_CLASSES) return 0;
  if (!(args->Radius > 0 && args->Radius <= FLT_MAX)) return 0;
  if (args->DurationMs <= 0 || args->PulseIntervalMs <= 0) return 0;
  return args->PulseIntervalMs <= args->DurationMs;
}

//--------------------------------------------------------------------------
int skillfieldPlayerIsReady(Player* player)
{
  if (!MapConfig.State || !playerIsValid(player)) return 0;
  if (!playerIsConnected(player)) return 0;
  if (player->PlayerId < 0 || player->PlayerId >= GAME_MAX_PLAYERS) return 0;
  return !playerIsDead(player) && player->Health > 0;
}

//--------------------------------------------------------------------------
void skillfieldUpdateDamageBoosts(Moby* moby, int pulse)
{
  struct SkillFieldPVar* pvars = (struct SkillFieldPVar*)moby->PVar;
  struct SkillFieldSpawnArgs* config = &pvars->Config;
  if (!(config->Type & SKILLFIELD_TYPE_DAMAGE)) return;

  int pulsed = pulse > 0 && pulse > pvars->LastPulse;
  int pulseTime = (int)((u32)config->StartTime + (u32)pulse * config->PulseIntervalMs);
  Player** players = playerGetAll();
  float radiusSquared = config->Radius * config->Radius;
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = players[i];
    if (!skillfieldPlayerIsReady(player)) continue;
    if (!(vector_sqrdistance(player->PlayerPosition, moby->Position) <= radiusSquared)) continue;

    struct SkillFieldDamageBoost* boost = &skillfieldDamageBoosts[player->PlayerId];
    if (boost->Player != player) {
      memset(boost, 0, sizeof(*boost));
      boost->Player = player;
    }

    // merge overlaps now; only skillfieldTick publishes the completed pass
    if (config->DamageBonus < boost->PendingBonus) continue;
    if (config->DamageBonus > boost->PendingBonus) {
      boost->PendingBonus = config->DamageBonus;
      boost->PendingPulsed = 0;
    }
    if (pulsed) {
      if (!boost->PendingPulsed || (int)((u32)pulseTime - (u32)boost->PendingPulseTime) > 0)
        boost->PendingPulseTime = pulseTime;
      boost->PendingPulsed = 1;
    }
  }
}

//--------------------------------------------------------------------------
float skillfieldGetDamageFactor(Player* player)
{
  if (!skillfieldPlayerIsReady(player)) return 1;

  struct SkillFieldDamageBoost* boost = &skillfieldDamageBoosts[player->PlayerId];
  return boost->Player == player ? 1.0f + boost->Bonus : 1.0f;
}

//--------------------------------------------------------------------------
float skillfieldGetDamageBoostProgress(Player* player)
{
  if (!skillfieldPlayerIsReady(player)) return 0;

  struct SkillFieldDamageBoost* boost = &skillfieldDamageBoosts[player->PlayerId];
  if (boost->Player != player || boost->Bonus <= 0) return 0;
  return clamp(boost->RemainingMs / (float)SKILLFIELD_DAMAGE_MAX_MS, 0, 1);
}

//--------------------------------------------------------------------------
void skillfieldUpdateHackingBoosts(Moby* moby)
{
  struct SkillFieldPVar* pvars = (struct SkillFieldPVar*)moby->PVar;
  struct SkillFieldSpawnArgs* config = &pvars->Config;
  if (!(config->Type & SKILLFIELD_TYPE_HACKING)) return;

  Player** players = playerGetAll();
  float radiusSquared = config->Radius * config->Radius;
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = players[i];
    if (!skillfieldPlayerIsReady(player)) continue;
    if (!(vector_sqrdistance(player->PlayerPosition, moby->Position) <= radiusSquared)) continue;

    struct SkillFieldHackingBoost* boost = &skillfieldHackingBoosts[player->PlayerId];
    if (boost->Player != player) {
      memset(boost, 0, sizeof(*boost));
      boost->Player = player;
    }

    // merge overlaps before publishing the boost in skillfieldTick
    boost->PendingBonus = maxf(boost->PendingBonus, config->HackingBonus);
  }
}

//--------------------------------------------------------------------------
float skillfieldGetHackingBonus(Player* player)
{
  if (!skillfieldPlayerIsReady(player)) return 0;

  struct SkillFieldHackingBoost* boost = &skillfieldHackingBoosts[player->PlayerId];
  return boost->Player == player ? boost->Bonus : 0;
}

//--------------------------------------------------------------------------
float skillfieldGetHackingBoostProgress(Player* player)
{
  if (!skillfieldPlayerIsReady(player)) return 0;

  struct SkillFieldHackingBoost* boost = &skillfieldHackingBoosts[player->PlayerId];
  if (boost->Player != player || boost->Bonus <= 0) return 0;
  return clamp(boost->RemainingMs / (float)SKILLFIELD_HACKING_CARRYOVER_MS, 0, 1);
}

//--------------------------------------------------------------------------
void skillfieldPulse(Moby* moby)
{
  struct SkillFieldPVar* pvars = (struct SkillFieldPVar*)moby->PVar;
  struct SkillFieldSpawnArgs* config = &pvars->Config;
  int i;
  Player** players = playerGetAll();
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = players[i];
    if (!playerIsValid(player)) continue;
    if (!player->IsLocal || playerIsDead(player) || player->Health <= 0) continue;
    if (!(vector_sqrdistance(player->PlayerPosition, moby->Position) <= config->Radius * config->Radius)) continue;

    if (config->Type & SKILLFIELD_TYPE_HEALING)
      playerSetHealth(player, minf(player->MaxHealth, player->Health + config->HealingAmount));

    if (config->Type & SKILLFIELD_TYPE_SHIELD)
      skillsRechargeShield(player, config->ShieldFraction);

    if ((config->Type & SKILLFIELD_TYPE_AMMO) && player->GadgetBox) {
      int weaponId = player->WeaponHeldId;
      int slot = weaponIdToSlot(weaponId);
      if (slot <= 0 || slot >= WEAPON_SLOT_COUNT || player->GadgetBox->Gadgets[weaponId].Level < 0)
        continue;

      int maxAmmo = playerGetWeaponMaxAmmo(player->GadgetBox, weaponId);
      skillsGiveAmmo(player, weaponId, maxAmmo * config->AmmoFraction);
    }
  }
}

//--------------------------------------------------------------------------
// drawing
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
u32 skillfieldGetHillColor(Moby* moby, int age)
{
  struct SkillFieldPVar* pvars = (struct SkillFieldPVar*)moby->PVar;
  struct SkillFieldSpawnArgs* config = &pvars->Config;
  if (pvars->Expired || age < 0 || age >= config->DurationMs) return 0;

  int supportType = config->Type & (SKILLFIELD_TYPE_HEALING | SKILLFIELD_TYPE_AMMO);
  u32 color = supportType == SKILLFIELD_TYPE_HEALING ? SKILLFIELD_HEALING_COLOR : SKILLFIELD_AMMO_COLOR;
  if (supportType == (SKILLFIELD_TYPE_HEALING | SKILLFIELD_TYPE_AMMO))
    color = SKILLFIELD_HILL_COLOR_ALL;
  if (config->Type & SKILLFIELD_TYPE_SHIELD)
    color = supportType ? colorLerp(color, SKILLFIELD_SHIELD_COLOR, 0.5f) : SKILLFIELD_SHIELD_COLOR;
  if (config->Type & SKILLFIELD_TYPE_DAMAGE)
    color = (supportType || (config->Type & SKILLFIELD_TYPE_SHIELD))
      ? colorLerp(color, SKILLFIELD_DAMAGE_COLOR, 0.5f) : SKILLFIELD_DAMAGE_COLOR;
  if (config->Type & SKILLFIELD_TYPE_HACKING)
    color = (config->Type & ~SKILLFIELD_TYPE_HACKING) ? colorLerp(color, SKILLFIELD_HACKING_COLOR, 0.5f) : SKILLFIELD_HACKING_COLOR;

  // restart opacity on each pulse; shorten the last fade to end at expiration
  int pulseAge = age % config->PulseIntervalMs;
  int pulseDuration = config->DurationMs - (age - pulseAge);
  if (pulseDuration > config->PulseIntervalMs)
    pulseDuration = config->PulseIntervalMs;
  float pulseOpacity = 1 - pulseAge / (float)pulseDuration;
  float radius = config->Radius;
  GameCamera* camera = cameraGetGameCamera(0);
  if (!camera) return 0;

  // match the native hill fade: 52 units from the bounding sphere, then fade over 12
  float bound = sqrtf(radius * radius + SKILLFIELD_HILL_HEIGHT * SKILLFIELD_HILL_HEIGHT);
  float distance = vector_distance(camera->pos, moby->Position) - bound;
  float opacity = 1 - clamp((distance - 52) / 12, 0, 1);
  int alpha = (int)(128 * clamp(SKILLFIELD_HILL_OPACITY_MULTIPLIER, 0, 1) * opacity * pulseOpacity);
  return (color & 0xFFFFFF) | (alpha << 24);
}

//--------------------------------------------------------------------------
void skillfieldDrawHillRing(Moby* moby)
{
  // match hill (0x2604) post-draw at 0x00444F20 using two vertical strips
  // supply vertices directly; native hill post-draw requires an active hill cuboid
  struct SkillFieldPVar* pvars = (struct SkillFieldPVar*)moby->PVar;
  u32 color = pvars->HillColor;
  if (!(color >> 24)) return;

  enum { SEGMENTS = 32, VERTEX_COUNT = (SEGMENTS + 1) * 2 };
  VECTOR positions[VERTEX_COUNT];
  // the packet writer copies colors in 16-byte blocks
  u32 colors[(VERTEX_COUNT + 3) & ~3] __attribute__((aligned(16))) = {0};
  struct UV uvs[VERTEX_COUNT] __attribute__((aligned(16)));
  float radius = pvars->Config.Radius;
  float boundaryHeight = SKILLFIELD_HILL_HEIGHT / 3;
  float scroll = ((u32)gameGetTime() % (2 * TIME_SECOND)) / (float)(2 * TIME_SECOND);
  u32 rgb = color & 0xFFFFFF;
  int i, pass;
  for (i = 0; i <= SEGMENTS; ++i) {
    int vertex = i * 2;
    float angle = (i % SEGMENTS) * (2 * MATH_PI / SEGMENTS);
    positions[vertex][0] = moby->Position[0] + cosf(angle) * radius;
    positions[vertex][1] = moby->Position[1] + sinf(angle) * radius;
    positions[vertex][2] = moby->Position[2] + boundaryHeight;
    positions[vertex][3] = 1;
    colors[vertex] = color;
    colors[vertex + 1] = rgb;
    uvs[vertex] = (struct UV){16.0f * i / SEGMENTS - 8, scroll};
    uvs[vertex + 1].U = uvs[vertex].U;
  }

  // use the native hill's texture and blend mode with wrapping uvs
  ((void (*)(void*, int))0x004C9A58)((void*)0x00222590, 0x20);
  ((void (*)(void*, int, int, int))0x004C97D8)((void*)0x00222590, 0, 1, 1);
  for (pass = 0; pass < 2; ++pass) {
    for (i = 0; i <= SEGMENTS; ++i) {
      int vertex = i * 2;
      vector_copy(positions[vertex + 1], positions[vertex]);
      positions[vertex + 1][2] += pass == 0 ? SKILLFIELD_HILL_HEIGHT - boundaryHeight : -boundaryHeight;
      uvs[vertex + 1].V = scroll + (pass == 0 ? -0.4f : 0.4f);
    }

    // DrawStrip copies the arrays, allowing stack buffers to be reused for each pass
    ((void (*)(void*, int, VECTOR*, u32*, struct UV*, int, int))0x004C9F08)
      ((void*)0x00222590, VERTEX_COUNT, positions, colors, uvs, 1, 1);
  }
}

//--------------------------------------------------------------------------
void skillfieldUpdateVisuals(struct SkillFieldPVar* pvars, int age)
{
  pvars->LifetimeProgress = 0;
  pvars->IconCount = 0;
  memset(pvars->Icons, 0, sizeof(pvars->Icons));
  if (!pvars->Initialized || pvars->Expired || age < 0 || age >= pvars->Config.DurationMs) return;

  pvars->LifetimeProgress = 1 - age / (float)pvars->Config.DurationMs;

  const struct {
    int Type;
    int TexId;
    u32 Color;
  } icons[] = {
    { SKILLFIELD_TYPE_HEALING, SKILLFIELD_HEALING_ICON_TEX_ID, 0x80000000 | SKILLFIELD_HEALING_COLOR },
    { SKILLFIELD_TYPE_AMMO, SKILLFIELD_AMMO_ICON_TEX_ID, 0x80000000 | SKILLFIELD_AMMO_COLOR },
    { SKILLFIELD_TYPE_SHIELD, skillsEnergyShieldIconTexId, 0x80808080 },
    { SKILLFIELD_TYPE_DAMAGE, skillsDamageFieldIconTexId, 0x80808080 },
    { SKILLFIELD_TYPE_HACKING, SKILLFIELD_HACKING_ICON_TEX_ID, 0x80000000 | SKILLFIELD_HACKING_COLOR },
  };

  int i;
  for (i = 0; i < COUNT_OF(icons) && pvars->IconCount < SKILLFIELD_MAX_ICONS; ++i) {
    if (!(pvars->Config.Type & icons[i].Type)) continue;

    struct SkillFieldIcon* icon = &pvars->Icons[pvars->IconCount++];
    icon->TexId = icons[i].TexId;
    icon->Color = icons[i].Color;
  }
}

//--------------------------------------------------------------------------
void skillfieldPostDraw(Moby* moby)
{
  struct SkillFieldPVar* pvars = (struct SkillFieldPVar*)moby->PVar;
  if (!pvars || !pvars->Initialized || pvars->Expired || mobyIsDestroyed(moby)) return;

  int age = (int)((u32)gameGetTime() - (u32)pvars->Config.StartTime);
  if (age < 0 || age >= pvars->Config.DurationMs) return;

  skillfieldDrawHillRing(moby);

  int iconCount = pvars->IconCount;
  if (iconCount > SKILLFIELD_MAX_ICONS) iconCount = SKILLFIELD_MAX_ICONS;
  if (iconCount <= 0) return;

  VECTOR position;
  vector_copy(position, moby->Position);
  position[2] += 0.5f;

  // dzo renders its own icons and bar from the rendering prefix
  gfxHelperSetDrawTarget(COMMON_DRAW_TARGET_NATIVE);
  int i;
  for (i = 0; i < iconCount; ++i) {
    struct SkillFieldIcon* icon = &pvars->Icons[i];
    float offset = (i - (iconCount - 1) * 0.5f) * SKILLFIELD_ICON_SIZE;

    gfxHelperDrawBillboard_WS(position, offset, 0, SKILLFIELD_ICON_SIZE, SKILLFIELD_ICON_SIZE, 0,
      icon->Color, icon->TexId, COMMON_QUAD_TEXTURE_FRAME, COMMON_QUAD_BLEND_SEMITRANSPARENT,
      COMMON_QUAD_ZWRITE | COMMON_QUAD_CLAMP);
  }

  // one shared lifetime bar beneath the native icon row
  float width = iconCount * SKILLFIELD_ICON_SIZE;
  float height = SKILLFIELD_LIFETIME_BAR_HEIGHT;
  float offsetY = -(SKILLFIELD_ICON_SIZE + height) * 0.5f - SKILLFIELD_LIFETIME_BAR_GAP;
  float fillWidth = width * pvars->LifetimeProgress;
  gfxHelperDrawBillboard_WS(position, 0, offsetY, width, height, 0,
    SKILLFIELD_LIFETIME_BAR_BACKGROUND, -1, COMMON_QUAD_TEXTURE_FX, COMMON_QUAD_BLEND_SEMITRANSPARENT, 0);
  gfxHelperDrawBillboard_WS(position, (fillWidth - width) * 0.5f, offsetY, fillWidth, height, 0,
    SKILLFIELD_LIFETIME_BAR_COLOR, -1, COMMON_QUAD_TEXTURE_FX, COMMON_QUAD_BLEND_SEMITRANSPARENT, 0);
  gfxHelperResetDrawTarget();
}

//--------------------------------------------------------------------------
// field updates
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillfieldUpdate(Moby* moby)
{
  struct SkillFieldPVar* pvars = (struct SkillFieldPVar*)moby->PVar;
  if (!pvars || !pvars->Initialized || !MapConfig.State) return;

  struct SkillFieldSpawnArgs* config = &pvars->Config;
  int age = (int)((u32)gameGetTime() - (u32)config->StartTime);
  // publish rendering state for dzo even without a ps2 draw callback
  pvars->HillColor = skillfieldGetHillColor(moby, age);
  if (age >= config->DurationMs)
    pvars->Expired = 1;
  skillfieldUpdateVisuals(pvars, age);

  if (pvars->Expired) {
    guberMobyDestroy(moby);
    return;
  }
  if (age < 0) return;

  int pulse = age / config->PulseIntervalMs;
  // the spawn pulse restores resources immediately; damage carryover starts with the entry grace
  skillfieldUpdateDamageBoosts(moby, pulse);
  skillfieldUpdateHackingBoosts(moby);
  gfxRegisterDrawFunction((void**)0x0022251C, (gfxDrawFuncDef*)&skillfieldPostDraw, moby);
  if (pulse <= pvars->LastPulse) return;

  // skip missed pulses instead of applying a burst after a late update
  pvars->LastPulse = pulse;
  skillfieldPulse(moby);
}

//--------------------------------------------------------------------------
// network events
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int skillfieldHandleEvent_Spawn(Moby* moby, GuberEvent* event)
{
  struct SkillFieldPVar* pvars = (struct SkillFieldPVar*)moby->PVar;
  if (pvars->Initialized) return 0;

  struct SkillFieldSpawnArgs args;
  guberEventRead(event, &args, sizeof(args));
  GameSettings* gs = gameGetSettings();
  if (!skillfieldArgsAreValid(&args) || !gs
      || (s8)gs->PlayerClients[args.CasterPlayerId] != event->NetEvent.OriginClientIdx) {
    guberMobyDestroy(moby);
    return 0;
  }

  memset(pvars, 0, sizeof(*pvars));
  memcpy(&pvars->Config, &args, sizeof(args));
  pvars->Radius = args.Radius;
  pvars->Initialized = 1;
  pvars->LastPulse = -1;
  pvars->CreatorClientId = event->NetEvent.OriginClientIdx;
  skillfieldUpdateVisuals(pvars, (int)((u32)gameGetTime() - (u32)args.StartTime));
  memcpy(moby->Position, args.Position, sizeof(args.Position));
  moby->PUpdate = &skillfieldUpdate;
  moby->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;
  moby->CollData = NULL;
  moby->CollActive = -1;
  moby->DrawDist = 0;
  moby->UpdateDist = -1;
  mobySetState(moby, 0, -1);
  return 0;
}

//--------------------------------------------------------------------------
struct Guber* skillfieldGetGuber(Moby* moby)
{
  if (moby && moby->OClass == SKILLFIELD_OCLASS && moby->PVar)
    return (Guber*)moby->GuberMoby;

  return NULL;
}

//--------------------------------------------------------------------------
int skillfieldHandleEvent(Moby* moby, GuberEvent* event)
{
  if (!moby || !event || !isInGame() || mobyIsDestroyed(moby)
      || moby->OClass != SKILLFIELD_OCLASS || !moby->PVar)
    return 0;

  switch (event->NetEvent.EventID)
  {
    case SKILLFIELD_EVENT_SPAWN: return skillfieldHandleEvent_Spawn(moby, event);
  }
  return 0;
}

//--------------------------------------------------------------------------
int skillfieldCreate(struct SkillFieldSpawnArgs* args)
{
  if (!MapConfig.State || !args || !skillfieldArgsAreValid(args)) return 0;

  GuberEvent* event = NULL;
  guberMobyCreateSpawned(SKILLFIELD_OCLASS, sizeof(struct SkillFieldPVar), &event, NULL);
  if (event)
    guberEventWrite(event, args, sizeof(*args));
  else
    DPRINTF("failed to create skill field spawn event\n");

  return event != NULL;
}

//--------------------------------------------------------------------------
// map lifecycle
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillfieldTickHackingBoosts(u32 elapsed)
{
  Player** players = playerGetAll();
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    struct SkillFieldHackingBoost* boost = &skillfieldHackingBoosts[i];
    Player* player = players[i];
    if (!skillfieldPlayerIsReady(player) || boost->Player != player || player->PlayerId != i) {
      memset(boost, 0, sizeof(*boost));
      continue;
    }

    // only matching or stronger fields refresh the fixed carryover
    if (boost->PendingBonus < boost->Bonus) {
      boost->RemainingMs = elapsed >= (u32)boost->RemainingMs ? 0 : boost->RemainingMs - (int)elapsed;
      if (!boost->RemainingMs)
        boost->Bonus = 0;
    }
    if (boost->PendingBonus > 0 && boost->PendingBonus >= boost->Bonus) {
      boost->Bonus = boost->PendingBonus;
      boost->RemainingMs = SKILLFIELD_HACKING_CARRYOVER_MS;
    }
    boost->PendingBonus = 0;
  }
}

//--------------------------------------------------------------------------
void skillfieldTick(void)
{
  int now = gameGetTime();
  u32 elapsed = (u32)now - (u32)skillfieldLastTickTime;
  skillfieldLastTickTime = now;
  skillfieldTickHackingBoosts(elapsed);
  Player** players = playerGetAll();
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    struct SkillFieldDamageBoost* boost = &skillfieldDamageBoosts[i];
    Player* player = players[i];
    if (!skillfieldPlayerIsReady(player) || boost->Player != player || player->PlayerId != i) {
      memset(boost, 0, sizeof(*boost));
      continue;
    }

    // weaker fields do not pause or extend a stronger stored boost
    if (boost->PendingBonus < boost->Bonus) {
      boost->RemainingMs = elapsed >= (u32)boost->RemainingMs ? 0 : boost->RemainingMs - (int)elapsed;
      if (!boost->RemainingMs)
        boost->Bonus = 0;
    }

    // a new strength starts fresh rather than inheriting the previous boost's duration
    if (boost->PendingBonus > boost->Bonus) {
      boost->Bonus = boost->PendingBonus;
      boost->RemainingMs = SKILLFIELD_DAMAGE_ENTRY_MS;
      boost->HasPulsed = 0;
    }

    if (boost->PendingBonus > 0 && boost->PendingBonus == boost->Bonus) {
      if (boost->RemainingMs < SKILLFIELD_DAMAGE_ENTRY_MS)
        boost->RemainingMs = SKILLFIELD_DAMAGE_ENTRY_MS;

      // use scheduled times to count regular pulses despite frame jitter, without multiplying overlaps
      int pulseElapsed = (int)((u32)boost->PendingPulseTime - (u32)boost->LastPulseTime);
      if (boost->PendingPulsed && (!boost->HasPulsed || pulseElapsed >= SKILLFIELD_DAMAGE_PULSE_MS)) {
        boost->RemainingMs += SKILLFIELD_DAMAGE_PULSE_MS;
        if (boost->RemainingMs > SKILLFIELD_DAMAGE_MAX_MS)
          boost->RemainingMs = SKILLFIELD_DAMAGE_MAX_MS;
        boost->LastPulseTime = boost->PendingPulseTime;
        boost->HasPulsed = 1;
      }
    }

    boost->PendingBonus = 0;
    boost->PendingPulsed = 0;
  }
}

//--------------------------------------------------------------------------
void skillfieldInit(void)
{
  memset(skillfieldDamageBoosts, 0, sizeof(skillfieldDamageBoosts));
  memset(skillfieldHackingBoosts, 0, sizeof(skillfieldHackingBoosts));
  skillfieldLastTickTime = gameGetTime();
  Moby* temp = mobySpawn(SKILLFIELD_OCLASS, 0);
  if (!temp) return;

  MobyFunctions* functions = mobyGetFunctions(temp);
  if (functions)
    mapInstallMobyFunctions(functions);

  mobyDestroy(temp);
}
