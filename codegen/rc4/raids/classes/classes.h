#ifndef RAIDS_CLASSES_H
#define RAIDS_CLASSES_H

#include <tamtypes.h>
#include "classes/skills.h"

#define RAIDS_MAX_CLASSES             (5)
#define RAIDS_MAX_CLASS_SKILLS        (RAIDS_CLASS_GRID_SIZE * RAIDS_CLASS_GRID_SIZE)
#define RAIDS_CLASS_MAX_LEVEL        (30)
#define RAIDS_CLASS_LEVELS_PER_TIER   (10)
#define RAIDS_CLASS_DISPLAY_TIERS     (RAIDS_CLASS_MAX_LEVEL / RAIDS_CLASS_LEVELS_PER_TIER)
#define RAIDS_CLASS_GRID_SIZE         (21)
#define RAIDS_CLASS_GRID_CENTER       (RAIDS_CLASS_GRID_SIZE / 2)
#define RAIDS_CLASS_GRID_CENTER_INDEX (RAIDS_CLASS_GRID_CENTER * RAIDS_CLASS_GRID_SIZE + RAIDS_CLASS_GRID_CENTER)
#define RAIDS_CLASS_GRID_BYTES        ((RAIDS_MAX_CLASS_SKILLS + 7) / 8)

enum RaidsClassType
{
  RAIDS_CLASS_SHARPSHOOTER = 0,
  RAIDS_CLASS_DEMOLITIONIST = 1,
  RAIDS_CLASS_JUGGERNAUT = 2,
  RAIDS_CLASS_INFILTRATOR = 3,
  RAIDS_CLASS_FIELD_MEDIC = 4,
};

typedef struct RaidsClassSkillDef
{
  u8 SkillId;
  u8 MultiplierQuarters; // resolved in classesInit; four units represent a 1x multiplier
} RaidsClassSkillDef_t;

typedef char RaidsClassSkillDefSizeCheck[sizeof(RaidsClassSkillDef_t) == 2 ? 1 : -1];

typedef struct RaidsClassDef
{
  char* Name;
  int ClassType;
  // vipers, magma, arbiter, fusion, mines, b6, flail, holoshield; negative disables a weapon
  s8 WeaponMaxRarities[8];
  u8 RequiredHeroLevel; // displayed hero level; zero means available immediately
  RaidsClassSkillDef_t Skills[RAIDS_MAX_CLASS_SKILLS];
} RaidsClassDef_t;

const RaidsClassDef_t* classesGetDefinition(int classType);
const RaidsClassDef_t* classesGetDefinitionByIdx(int idx);
char* classesGetName(int classType, int level);
float classesGetSkillMultiplier(const RaidsClassSkillDef_t* skill);
// earliest class level for the tier ring; zero means no tier restriction, -1 means invalid
int classesGridGetRequiredLevel(int cellIndex);
int classesGridIsAdjacent(int cellIndex, int otherIndex);
int classesGridGetNeighbors(int cellIndex, u16* neighbors);
int classesGridIsPurchased(const u8* purchased, int cellIndex);
void classesGridSetPurchased(u8* purchased, int cellIndex);
int classesGridCountPurchased(const u8* purchased);
// connected must be a separate RAIDS_CLASS_GRID_BYTES buffer
void classesGridGetConnected(const RaidsClassDef_t* def, const u8* purchased, u8* connected);
// tier-locked purchases and paths through them contribute no effects
void classesGridGetConnectedAtLevel(const RaidsClassDef_t* def, const u8* purchased, u8* connected, int level);
int classesGridHasAccess(const RaidsClassDef_t* def, const u8* connected, int cellIndex);
int classesValidateDefinitions(void);
void classesInit(void);

#endif // RAIDS_CLASSES_H
