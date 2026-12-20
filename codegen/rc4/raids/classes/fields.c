/***************************************************
 * FILENAME :    fields.c
 *
 * DESCRIPTION :
 *      Hyperstrike field activation, modifiers and independent cooldowns.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <libdl/collision.h>
#include <libdl/game.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/player.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/utils.h>

#include "classes/skills.h"
#include "classes/internal.h"
#include "bank/bank.h"
#include "game.h"
#include "mobys/skillfield.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define SKILLS_FIELD_RADIUS               (5.0)
#define SKILLS_FIELD_DURATION_MS          (10 * TIME_SECOND)
#define SKILLS_FIELD_COOLDOWN_MS          (30 * TIME_SECOND)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct SkillsFieldCasterState
{
  int CooldownMask;
  int HealingActivatedAt;
  int AmmoActivatedAt;
  int ShieldActivatedAt;
  int DamageActivatedAt;
  int HackingActivatedAt;
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct SkillsFieldCasterState skillsFieldCasters[GAME_MAX_PLAYERS];

//--------------------------------------------------------------------------
// hyperstrike fields
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int skillsGetFieldCooldownMs(Player* player)
{
  float reduction = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_FIELD_RECHARGE) / 100.0f;
  return (int)maxf(TIME_SECOND, SKILLS_FIELD_COOLDOWN_MS * (1.0f - reduction));
}

//--------------------------------------------------------------------------
void skillsFieldsActivate(Player* player)
{
  if (!skillsPlayerHasMovementInput(player)) return;
  if (player->PlayerState != PLAYER_STATE_JUMP_ATTACK) return;
  if (player->WeaponHeldId != WEAPON_ID_WRENCH || player->Ground.onGood != 1) return;

  struct SkillsFieldCasterState* caster = &skillsFieldCasters[player->PlayerId];
  int cooldownMs = skillsGetFieldCooldownMs(player);
  float radiusFactor = 1.0f + skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_FIELD_RADIUS) / 100.0f;
  float extraDuration = TIME_SECOND * skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_FIELD_DURATION);
  struct SkillFieldSpawnArgs args = {
    .Radius = SKILLS_FIELD_RADIUS * radiusFactor,
    .StartTime = gameGetTime(),
    .DurationMs = SKILLS_FIELD_DURATION_MS + (int)extraDuration,
    .PulseIntervalMs = TIME_SECOND,
    .CasterPlayerId = player->PlayerId,
    .CasterClassType = bankGetPlayerEquippedClass(player->PlayerId)->ClassType,
  };

  VECTOR position;
  VECTOR from = {0, 0, 1, 0};
  VECTOR to = {0, 0, -10, 0};
  vector_copy(position, player->PlayerPosition);
  vector_add(from, position, from);
  vector_add(to, position, to);
  if (CollLine_Fix(from, to, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, player->PlayerMoby, NULL))
    vector_copy(position, CollLine_Fix_GetHitPosition());
  memcpy(args.Position, position, sizeof(args.Position));

  // check for healing
  if (!(caster->CooldownMask & SKILLFIELD_TYPE_HEALING)
      || (int)((u32)args.StartTime - (u32)caster->HealingActivatedAt) >= cooldownMs) {
    args.HealingAmount = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_HEALING_FIELD);
    if (args.HealingAmount > 0)
      args.Type |= SKILLFIELD_TYPE_HEALING;
  }

  // check for ammo
  if (!(caster->CooldownMask & SKILLFIELD_TYPE_AMMO)
      || (int)((u32)args.StartTime - (u32)caster->AmmoActivatedAt) >= cooldownMs) {
    args.AmmoFraction = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_AMMO_FIELD);
    if (args.AmmoFraction > 0)
      args.Type |= SKILLFIELD_TYPE_AMMO;
  }

  // check for shield
  if (!(caster->CooldownMask & SKILLFIELD_TYPE_SHIELD)
      || (int)((u32)args.StartTime - (u32)caster->ShieldActivatedAt) >= cooldownMs) {
    args.ShieldFraction = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_SHIELD_FIELD);
    if (args.ShieldFraction > 0)
      args.Type |= SKILLFIELD_TYPE_SHIELD;
  }

  // check for damage
  if (!(caster->CooldownMask & SKILLFIELD_TYPE_DAMAGE)
      || (int)((u32)args.StartTime - (u32)caster->DamageActivatedAt) >= cooldownMs) {
    args.DamageBonus = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_DAMAGE_FIELD);
    if (args.DamageBonus > 0)
      args.Type |= SKILLFIELD_TYPE_DAMAGE;
  }

  // check for hacking
  if (!(caster->CooldownMask & SKILLFIELD_TYPE_HACKING)
      || (int)((u32)args.StartTime - (u32)caster->HackingActivatedAt) >= cooldownMs) {
    args.HackingBonus = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_HACKING_FIELD);
    if (args.HackingBonus > 0)
      args.Type |= SKILLFIELD_TYPE_HACKING;
  }

  // try spawn skillfield
  if (args.Type != SKILLFIELD_TYPE_NONE && skillfieldCreate(&args)) {
    if (args.Type & SKILLFIELD_TYPE_HEALING)
      caster->HealingActivatedAt = args.StartTime;
    if (args.Type & SKILLFIELD_TYPE_AMMO)
      caster->AmmoActivatedAt = args.StartTime;
    if (args.Type & SKILLFIELD_TYPE_SHIELD)
      caster->ShieldActivatedAt = args.StartTime;
    if (args.Type & SKILLFIELD_TYPE_DAMAGE)
      caster->DamageActivatedAt = args.StartTime;
    if (args.Type & SKILLFIELD_TYPE_HACKING)
      caster->HackingActivatedAt = args.StartTime;
    caster->CooldownMask |= args.Type;
  }
}

//--------------------------------------------------------------------------
void skillsFieldsRegisterCooldowns(Player* player)
{
  struct SkillsFieldCasterState* caster = &skillsFieldCasters[player->PlayerId];
  struct {
    enum RaidsClassSkillId SkillId;
    int Type;
    int IconTexId;
    u32 Color;
    int ActivatedAt;
  } fields[] = {
    { RAIDS_CLASS_SKILL_HEALING_FIELD, SKILLFIELD_TYPE_HEALING, SKILLFIELD_HEALING_ICON_TEX_ID,
      0x80000000 | SKILLFIELD_HEALING_COLOR, caster->HealingActivatedAt },
    { RAIDS_CLASS_SKILL_AMMO_FIELD, SKILLFIELD_TYPE_AMMO, SKILLFIELD_AMMO_ICON_TEX_ID,
      0x80000000 | SKILLFIELD_AMMO_COLOR, caster->AmmoActivatedAt },
    { RAIDS_CLASS_SKILL_SHIELD_FIELD, SKILLFIELD_TYPE_SHIELD, skillsShieldFieldIconTexId,
      0x80808080, caster->ShieldActivatedAt },
    { RAIDS_CLASS_SKILL_DAMAGE_FIELD, SKILLFIELD_TYPE_DAMAGE, skillsDamageFieldIconTexId,
      0x80808080, caster->DamageActivatedAt },
    { RAIDS_CLASS_SKILL_HACKING_FIELD, SKILLFIELD_TYPE_HACKING, SKILLFIELD_HACKING_ICON_TEX_ID,
      0x80000000 | SKILLFIELD_HACKING_COLOR, caster->HackingActivatedAt },
  };

  int now = gameGetTime();
  int i;
  for (i = 0; i < COUNT_OF(fields); ++i) {
    if (skillsGetPlayerBonus(player, fields[i].SkillId) <= 0) continue;

    float cooldown = 0;
    if (caster->CooldownMask & fields[i].Type)
      cooldown = 1 - (int)((u32)now - (u32)fields[i].ActivatedAt) / (float)skillsGetFieldCooldownMs(player);
    skillsRegisterCooldown(fields[i].SkillId, fields[i].IconTexId, fields[i].Color, cooldown, 1);
  }
}

//--------------------------------------------------------------------------
void skillsFieldsResetPlayer(int playerId)
{
  memset(&skillsFieldCasters[playerId], 0, sizeof(skillsFieldCasters[0]));
}

//--------------------------------------------------------------------------
void skillsFieldsInit(void)
{
  memset(skillsFieldCasters, 0, sizeof(skillsFieldCasters));
}
