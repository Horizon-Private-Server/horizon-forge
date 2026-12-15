/***************************************************
 * FILENAME :    skillfield.h
 *
 * DESCRIPTION :
 *      Networked healing, ammo and shield field definitions.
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

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define SKILLFIELD_OCLASS (0x4013)
#define SKILLFIELD_MAX_ICONS (8)
#define SKILLFIELD_HEALING_COLOR (0x0000E080)
#define SKILLFIELD_AMMO_COLOR (0x0000FFFF)
#define SKILLFIELD_SHIELD_COLOR (0x00FFD060)
#define SKILLFIELD_HEALING_ICON_TEX_ID (94)
#define SKILLFIELD_AMMO_ICON_TEX_ID (90)

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
enum SkillFieldType
{
  SKILLFIELD_TYPE_NONE = 0,
  SKILLFIELD_TYPE_HEALING = (1 << 0),
  SKILLFIELD_TYPE_AMMO = (1 << 1),
  SKILLFIELD_TYPE_SHIELD = (1 << 2),
  SKILLFIELD_TYPE_ALL = SKILLFIELD_TYPE_HEALING | SKILLFIELD_TYPE_AMMO | SKILLFIELD_TYPE_SHIELD,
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
  struct SkillFieldSpawnArgs Config;
  int LastPulse;
  int CreatorClientId;
  // fit flags before DZO's published color and icon offsets
  u8 Initialized;
  u8 Expired;
  u32 HillColor;
  int IconCount;
  struct SkillFieldIcon Icons[SKILLFIELD_MAX_ICONS]; // for dzo
};

//--------------------------------------------------------------------------
// layout checks
//--------------------------------------------------------------------------
typedef char SkillFieldSpawnArgsSizeCheck[sizeof(struct SkillFieldSpawnArgs) == 44 ? 1 : -1];
typedef char SkillFieldHillColorOffsetCheck[offsetof(struct SkillFieldPVar, HillColor) == 0x38 ? 1 : -1];
typedef char SkillFieldIconSizeCheck[sizeof(struct SkillFieldIcon) == 8 ? 1 : -1];
typedef char SkillFieldIconCountOffsetCheck[offsetof(struct SkillFieldPVar, IconCount) == 0x3C ? 1 : -1];
typedef char SkillFieldIconsOffsetCheck[offsetof(struct SkillFieldPVar, Icons) == 0x40 ? 1 : -1];

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
int skillfieldCreate(struct SkillFieldSpawnArgs* args);
struct Guber* skillfieldGetGuber(Moby* moby);
int skillfieldHandleEvent(Moby* moby, GuberEvent* event);
void skillfieldInit(void);

#endif // RAIDS_SKILLFIELD_H
