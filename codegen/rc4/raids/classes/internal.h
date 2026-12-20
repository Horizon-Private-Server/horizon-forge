/***************************************************
 * FILENAME :    internal.h
 *
 * DESCRIPTION :
 *      Skill module lifecycle and shared implementation helpers.
 */

#ifndef RAIDS_SKILLS_INTERNAL_H
#define RAIDS_SKILLS_INTERNAL_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include "classes/skills.h"

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
float skillsGetHealthPickupFraction(float suppliesFactor);
int skillsPlayerHasMovementInput(Player* player);
void skillsOnPlayerDecHealth(Player* player, float damage);
void skillsDamageImmunityUpdate(Player* player);

void skillsCombatInit(void);
void skillsCombatResetPlayer(int playerId);
void skillsSuppliesInit(void);
void skillsSuppliesResetPlayer(int playerId);
void skillsSuppliesUpdate(Player* player);
void skillsShieldInit(void);
void skillsShieldCleanup(void);
void skillsShieldResetPlayer(int playerId);
void skillsShieldFxTick(void);
void skillsShieldFxDraw(void);
void skillsShieldRegisterHud(Player* player);
void skillsMovementInit(void);
void skillsMovementResetPlayer(int playerId);
void skillsMovementTick(Player* player);
void skillsHackingInit(void);
void skillsHackingResetPlayer(int playerId);
void skillsProjectilesInit(void);
void skillsVehiclesInit(void);
void skillsVehiclesTick(void);
void skillsFieldsInit(void);
void skillsFieldsResetPlayer(int playerId);
void skillsFieldsActivate(Player* player);
void skillsFieldsRegisterCooldowns(Player* player);
void skillsHudInit(void);
void skillsHudBeginTick(void);
void skillsGoldIndicatorTick(Player* player);
void skillsRegisterFieldCooldown(float cooldown);
void skillsDamageFieldBoostRegisterHud(Player* player);
void skillsHackingFieldBoostRegisterHud(Player* player);
void skillsRegisterProgressCooldown(enum RaidsClassSkillId skillId, int iconTexId, u32 iconColor, u32 barColor, float cooldown, float progress);

#endif // RAIDS_SKILLS_INTERNAL_H
