/***************************************************
 * FILENAME :    skillfield.h
 *
 * DESCRIPTION :
 *      Networked support field definitions and gameplay queries.
 */

#ifndef RAIDS_SKILLFIELD_H
#define RAIDS_SKILLFIELD_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <stddef.h>
#include <tamtypes.h>
#include <libdl/guber.h>
#include <libdl/moby.h>
#include <libdl/player.h>

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define SKILLFIELD_OCLASS (0x4013)
#define SKILLFIELD_MAX_ICONS (8)
#define SKILLFIELD_DZO_PREFIX_SIZE (0x54)
#define SKILLFIELD_HEALING_COLOR (0x0000E080)
#define SKILLFIELD_AMMO_COLOR (0x0000FFFF)
#define SKILLFIELD_SHIELD_COLOR (0x00FFD060)
#define SKILLFIELD_DAMAGE_COLOR (0x004060FF)
#define SKILLFIELD_HACKING_COLOR (0x00E0B060)
#define SKILLFIELD_HEALING_ICON_TEX_ID (94)
#define SKILLFIELD_AMMO_ICON_TEX_ID (90)
#define SKILLFIELD_HACKING_ICON_TEX_ID (18)

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
enum SkillFieldType
{
  SKILLFIELD_TYPE_NONE = 0,
  SKILLFIELD_TYPE_HEALING = (1 << 0),
  SKILLFIELD_TYPE_AMMO = (1 << 1),
  SKILLFIELD_TYPE_SHIELD = (1 << 2),
  SKILLFIELD_TYPE_DAMAGE = (1 << 3),
  SKILLFIELD_TYPE_HACKING = (1 << 4),
  SKILLFIELD_TYPE_ALL = SKILLFIELD_TYPE_HEALING | SKILLFIELD_TYPE_AMMO | SKILLFIELD_TYPE_SHIELD
    | SKILLFIELD_TYPE_DAMAGE | SKILLFIELD_TYPE_HACKING,
};

enum SkillFieldEventType
{
  SKILLFIELD_EVENT_SPAWN,
};

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
// sent in the guber spawn event; leave room for the engine's spawn header
struct SkillFieldSpawnArgs
{
  float Position[3];
  float Radius;
  float HealingAmount;
  float AmmoFraction;
  int StartTime;
  int DurationMs;
  int PulseIntervalMs;
  float ShieldFraction;
  float DamageBonus;
  float HackingBonus;
  u8 CasterPlayerId;
  u8 CasterClassType;
  u8 Type;
};

struct SkillFieldIcon
{
  int TexId;
  u32 Color;
};

struct SkillFieldPVar
{
  // fixed dzo rendering prefix; keep gameplay state below this block
  float Radius;
  u32 HillColor;
  int IconCount;
  struct SkillFieldIcon Icons[SKILLFIELD_MAX_ICONS];
  u8 Initialized;
  u8 Expired;
  float LifetimeProgress; // remaining field lifetime, from 1 to 0

  int LastPulse;
  int CreatorClientId;
  struct SkillFieldSpawnArgs Config;
};

//--------------------------------------------------------------------------
// layout checks
//--------------------------------------------------------------------------
typedef char SkillFieldSpawnArgsSizeCheck[sizeof(struct SkillFieldSpawnArgs) == 52 ? 1 : -1];
typedef char SkillFieldDamageBonusOffsetCheck[offsetof(struct SkillFieldSpawnArgs, DamageBonus) == 40 ? 1 : -1];
typedef char SkillFieldHackingBonusOffsetCheck[offsetof(struct SkillFieldSpawnArgs, HackingBonus) == 44 ? 1 : -1];
typedef char SkillFieldCasterOffsetCheck[offsetof(struct SkillFieldSpawnArgs, CasterPlayerId) == 48 ? 1 : -1];
typedef char SkillFieldRadiusOffsetCheck[offsetof(struct SkillFieldPVar, Radius) == 0x00 ? 1 : -1];
typedef char SkillFieldHillColorOffsetCheck[offsetof(struct SkillFieldPVar, HillColor) == 0x04 ? 1 : -1];
typedef char SkillFieldIconSizeCheck[sizeof(struct SkillFieldIcon) == 8 ? 1 : -1];
typedef char SkillFieldIconCountOffsetCheck[offsetof(struct SkillFieldPVar, IconCount) == 0x08 ? 1 : -1];
typedef char SkillFieldIconsOffsetCheck[offsetof(struct SkillFieldPVar, Icons) == 0x0C ? 1 : -1];
typedef char SkillFieldInitializedOffsetCheck[offsetof(struct SkillFieldPVar, Initialized) == 0x4C ? 1 : -1];
typedef char SkillFieldExpiredOffsetCheck[offsetof(struct SkillFieldPVar, Expired) == 0x4D ? 1 : -1];
typedef char SkillFieldLifetimeProgressOffsetCheck[offsetof(struct SkillFieldPVar, LifetimeProgress) == 0x50 ? 1 : -1];
typedef char SkillFieldDzoPrefixSizeCheck[offsetof(struct SkillFieldPVar, LastPulse) == SKILLFIELD_DZO_PREFIX_SIZE ? 1 : -1];
typedef char SkillFieldConfigOffsetCheck[offsetof(struct SkillFieldPVar, Config) == 0x5C ? 1 : -1];
typedef char SkillFieldPVarSizeCheck[sizeof(struct SkillFieldPVar) == 0x90 ? 1 : -1];

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
float skillfieldGetDamageFactor(Player* player);
float skillfieldGetDamageBoostProgress(Player* player);
float skillfieldGetHackingBonus(Player* player);
float skillfieldGetHackingBoostProgress(Player* player);
int skillfieldCreate(struct SkillFieldSpawnArgs* args);
struct Guber* skillfieldGetGuber(Moby* moby);
int skillfieldHandleEvent(Moby* moby, GuberEvent* event);
void skillfieldTick(void);
void skillfieldInit(void);

#endif // RAIDS_SKILLFIELD_H
