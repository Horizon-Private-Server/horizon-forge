/***************************************************
 * FILENAME :    powerups.h
 *
 * DESCRIPTION :
 *      Blood Frenzy and Ironclad powerup charging and synchronization.
 */

#ifndef RAIDS_POWERUPS_H
#define RAIDS_POWERUPS_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <libdl/moby.h>
#include <libdl/player.h>

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct MobDamageEventArgs;

//--------------------------------------------------------------------------
// globals
//--------------------------------------------------------------------------
// resolved by RaidsModeData from the final build sprite list
extern int powerupsQuadIconTexId;
extern int powerupsShieldIconTexId;

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
void powerupsOnMobDamaged(Moby* moby, struct MobDamageEventArgs* args, float appliedDamage);
void powerupsOnTargetDamaged(Player* player, Moby* target, int weaponId, float appliedDamage);
int powerupsIsEnemyDamage(Moby* source);
void powerupsOnPlayerDamaged(Player* player, float healthLost, float maxHealth);
void powerupsResetPlayer(Player* player);
void powerupsTick(void);
void powerupsInit(void);
void powerupsCleanup(void);

#endif // RAIDS_POWERUPS_H
