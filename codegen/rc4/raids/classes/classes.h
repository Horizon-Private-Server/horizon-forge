#ifndef RAIDS_CLASSES_H
#define RAIDS_CLASSES_H

#include <tamtypes.h>
#include "classes/skills.h"

#define RAIDS_MAX_CLASSES             (16)
#define RAIDS_MAX_CLASS_UNLOCK_RULES  (8)
#define RAIDS_MAX_CLASS_SKILLS        (RAIDS_CLASS_GRID_SIZE * RAIDS_CLASS_GRID_SIZE)
#define RAIDS_CLASS_MAX_LEVEL        (30)
#define RAIDS_CLASS_GRID_SIZE         (21)
#define RAIDS_CLASS_GRID_CENTER       (RAIDS_CLASS_GRID_SIZE / 2)
#define RAIDS_CLASS_GRID_CENTER_INDEX (RAIDS_CLASS_GRID_CENTER * RAIDS_CLASS_GRID_SIZE + RAIDS_CLASS_GRID_CENTER)
#define RAIDS_CLASS_GRID_BYTES        ((RAIDS_MAX_CLASS_SKILLS + 7) / 8)

enum RaidsClassType
{
  RAIDS_CLASS_GUNNER = 0,
  RAIDS_CLASS_MELEE = 1,
  RAIDS_CLASS_GRENADIER = 2,
  RAIDS_CLASS_SUPPORT = 3,
  RAIDS_CLASS_SCOUT = 4,
  RAIDS_CLASS_MARKSMAN = 5,
  RAIDS_CLASS_BOMBER = 6,
  RAIDS_CLASS_JUGGERNAUT = 7,
  RAIDS_CLASS_DEMOLITIONIST = 8,
  RAIDS_CLASS_FIELD_MEDIC = 9,
  RAIDS_CLASS_INFILTRATOR = 10,
  RAIDS_CLASS_SHARPSHOOTER = 11,
  RAIDS_CLASS_BRAWLER = 12,
};

typedef struct RaidsClassUnlockRule
{
  u8 ClassType;
  u8 RequiredLevel;
} RaidsClassUnlockRule_t;

typedef struct RaidsClassSkillDef
{
  u8 SkillId;
  u8 MultiplierQuarters; // four units represent a 1x multiplier
} RaidsClassSkillDef_t;

typedef char RaidsClassSkillDefSizeCheck[sizeof(RaidsClassSkillDef_t) == 2 ? 1 : -1];

typedef struct RaidsClassDef
{
  int ClassType;
  int Tier; // Progression tier; individual skill nodes define their effect strength.
  char* Name;
  float ExperienceCurveMultiplier;
  // Vipers, Magma, Arbiter, Fusion, Mines, B6, Flail, Holoshield. Negative disables a weapon.
  s8 WeaponMaxRarities[8];
  int UnlockRulesCount;
  RaidsClassUnlockRule_t UnlockRules[RAIDS_MAX_CLASS_UNLOCK_RULES];
  RaidsClassSkillDef_t Skills[RAIDS_MAX_CLASS_SKILLS];
} RaidsClassDef_t;

const RaidsClassDef_t* classesGetDefinition(int classType);
const RaidsClassDef_t* classesGetDefinitionByIdx(int idx);
float classesGetSkillMultiplier(const RaidsClassSkillDef_t* skill);
int classesGridIsAdjacent(int cellIndex, int otherIndex);
int classesGridGetNeighbors(int cellIndex, u16* neighbors);
int classesGridIsPurchased(const u8* purchased, int cellIndex);
void classesGridSetPurchased(u8* purchased, int cellIndex);
int classesGridCountPurchased(const u8* purchased);
// connected must be a separate RAIDS_CLASS_GRID_BYTES buffer
void classesGridGetConnected(const RaidsClassDef_t* def, const u8* purchased, u8* connected);
int classesGridHasAccess(const RaidsClassDef_t* def, const u8* connected, int cellIndex);
int classesValidateDefinitions(void);
void classesInit(void);

#endif // RAIDS_CLASSES_H
