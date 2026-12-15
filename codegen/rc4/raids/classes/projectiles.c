/***************************************************
 * FILENAME :    projectiles.c
 *
 * DESCRIPTION :
 *      Viper and B6 projectiles, cluster bombs and combat medic beams.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <libdl/game.h>
#include <libdl/guber.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/random.h>
#include <libdl/weapon.h>
#include <libdl/utils.h>

#include "classes/skills.h"
#include "classes/internal.h"
#include "game.h"
#include "utils.h"

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
// native viper shot damage includes the firing player's damage multiplier
struct SkillsViperProjectileVars
{
  u8 Native00[0x24];
  float Damage;
};

// native fusion shooter pointer
struct SkillsFusionProjectileVars
{
  u8 Native00[0x64];
  Player* Player;         // 0x64: shooter, including remote players
};

// native b6 ball pvars for flight and detonation hooks
struct SkillsB6ProjectileVars
{
  u8 Sticky[0x40];
  VECTOR Velocity;        // 0x40: native velocity, in units per flight tick
  u8 Unused50[0x20];
  VECTOR ImpactNormal;    // 0x70: outward collision normal (up before impact)
  VECTOR Gravity;         // 0x80: gravity applied by the native flight step
  Player* Player;         // 0x90: shooter, including remote players
  Moby* PlayerMoby;       // 0x94: shooter collision exclusion
  u8 Unused98[0x0C];
  int ShotUID;            // 0xA4: native explosion damage metadata
  int NapalmArg;          // 0xA8: forwarded to the native napalm constructor
};

//--------------------------------------------------------------------------
// weapon projectile hooks
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
float skillsGetExplosionMinDamage(Player* player, int weaponId, float fullDamage, float minDamage)
{
  if (weaponId != WEAPON_ID_VIPERS && weaponId != WEAPON_ID_ARBITER
      && weaponId != WEAPON_ID_MINE_LAUNCHER && weaponId != WEAPON_ID_B6)
    return minDamage;

  float factor = skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_BLAST_REACH);
  if (factor >= 1.0f || minDamage >= fullDamage) return minDamage;

  // raise the shooter's minimum explosion damage without changing the blast radius
  return minDamage + (fullDamage - minDamage) * (1.0f - factor);
}

//--------------------------------------------------------------------------
void skillsViperAreaExplosion(float radius, float damage, VECTOR position, int damageFlags,
  Moby* shot, Moby* hitMoby)
{
  if (shot && shot->PVar) {
    const struct SkillsViperProjectileVars* pvars = (const struct SkillsViperProjectileVars*)shot->PVar;
    Player* player = guberMobyGetPlayerDamager(shot);
    damage = skillsGetExplosionMinDamage(player, WEAPON_ID_VIPERS, pvars->Damage, damage);
  }

  // preserve native radius, direct-hit exclusion and damage attribution
  ((void (*)(float, float, VECTOR, int, Moby*, Moby*))0x003C3A48)(
    radius, damage, position, damageFlags, shot, hitMoby);
}

//--------------------------------------------------------------------------
Moby* skillsViperShotSpawn(float damage, Moby* weaponMoby, Player* player, VECTOR position,
  VECTOR velocity, int damageFlags, int jointId, int specialShot, int immediateHit, int ricochetMode)
{
  VECTOR scaledVelocity;
  float factor = skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_VIPER_PROJECTILE_SPEED);
  if (factor > 1.0f) {
    vector_scale(scaledVelocity, velocity, factor);
    velocity = scaledVelocity;
  }

  // scale primary shots; v10 secondary shots inherit their parent's speed
  return ((Moby* (*)(float, Moby*, Player*, VECTOR, VECTOR, int, int, int, int, int))0x003C08E8)(
    damage, weaponMoby, player, position, velocity, damageFlags, jointId, specialShot, immediateHit, ricochetMode);
}

//--------------------------------------------------------------------------
int skillsFusionGetHits(Moby* shot, u128 from, u128 to)
{
  int count = ((int (*)(Moby*, u128, u128))0x003FBBE8)(shot, from, to);
  const struct SkillsFusionProjectileVars* pvars = (const struct SkillsFusionProjectileVars*)shot->PVar;
  Player* shooter = pvars->Player;
  float heal = skillsGetPlayerBonus(shooter, RAIDS_CLASS_SKILL_COMBAT_MEDIC);
  if (!(heal > 0)) return count;

  // reuse native beam hits, including teammates, without changing damage or networking
  // the recipient's owner applies healing; every client shows the splash
  Moby** hits = (Moby**)0x00373BF0;
  VECTOR* hitPositions = (VECTOR*)0x00373B50;
  Player** players = playerGetAll();
  int i, j;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* target = players[i];
    if (!playerIsValid(target) || target == shooter
        || target->PlayerId < 0 || target->PlayerId >= GAME_MAX_PLAYERS
        || playerIsDead(target) || target->Health <= 0
        || (shot->Xp & (1 << target->PlayerId)))
      continue;

    for (j = 0; j < count; ++j) {
      if (hits[j] != target->PlayerMoby) continue;

      // fusion leaves Xp (0xB6) unused and native spawning clears it
      // track recipients in its 16 bits to apply healing and feedback once per shot
      shot->Xp |= 1 << target->PlayerId;
      if (target->Health < target->MaxHealth) {
        if (target->IsLocal)
          playerSetHealth(target, minf(target->MaxHealth, target->Health + heal));
        spawnExplosion(hitPositions[j], 1.5f, 0x8000E080);
      }
      break;
    }
  }
  return count;
}

//--------------------------------------------------------------------------
void skillsB6ProjectileMove(Moby* moby)
{
  struct SkillsB6ProjectileVars* pvars = (struct SkillsB6ProjectileVars*)moby->PVar;
  float factor = skillsGetPlayerFactor(pvars->Player, RAIDS_CLASS_SKILL_B6_PROJECTILE_SPEED);
  if (!(factor > 1.0f)) {
    ((void (*)(Moby*))0x003F61F0)(moby);
    return;
  }

  // advance native flight while preserving aiming and collision sweeps
  vector_scale(pvars->Velocity, pvars->Velocity, factor);
  ((void (*)(Moby*))0x003F61F0)(moby);

  // native integration uses p += v; v += g, giving p(t) = p0 + t*v0 + t*(t-1)*g/2
  // correct gravity for the extra flight time, then restore native velocity units
  float positionCorrection = 0.5f * factor * (factor - 1.0f);
  float velocityCorrection = factor * factor - 1.0f;
  int i;
  for (i = 0; i < 3; ++i) {
    moby->Position[i] += positionCorrection * pvars->Gravity[i];
    pvars->Velocity[i] = (pvars->Velocity[i] + velocityCorrection * pvars->Gravity[i]) / factor;
  }
}

//--------------------------------------------------------------------------
void skillsB6SecondaryUpdate(Moby* moby)
{
  // identify secondary balls by callback without changing native pvars
  ((void (*)(Moby*))0x003F6298)(moby);
}

//--------------------------------------------------------------------------
void skillsB6OnExplode(Moby* moby)
{
  struct SkillsB6ProjectileVars* pvars = (struct SkillsB6ProjectileVars*)moby->PVar;
  int count = moby->PUpdate == &skillsB6SecondaryUpdate ? 0
    : (int)skillsGetPlayerBonus(pvars->Player, RAIDS_CLASS_SKILL_CLUSTER_BOMBS);

  if (count > 0) {
    VECTOR normal = {0, 0, 1, 0};
    VECTOR position, velocity;
    float startAngle = randRadian();

    if (vector_sqrmag(pvars->ImpactNormal) > 0.0001f) {
      vector_normalize(normal, pvars->ImpactNormal);
    }

    int i, j;
    for (i = 0; i < count; ++i) {
      // randomize the first heading and space bombs evenly around vertical
      float angle = startAngle + i * (MATH_TAU / count);
      vector_fromyaw(velocity, angle);
      vector_scale(velocity, velocity, 0.08f);
      velocity[2] = 0.12f;

      vector_copy(position, moby->Position);
      for (j = 0; j < 3; ++j) {
        position[j] += 0.25f * normal[j];
      }

      Moby* secondary = ((Moby* (*)(Moby*, VECTOR, VECTOR, int, Moby*, Player*, int, int))0x003F5F80)(
        moby->PParent, position, velocity, pvars->ShotUID, pvars->PlayerMoby, pvars->Player, pvars->NapalmArg, 0);
      if (secondary) {
        secondary->PUpdate = &skillsB6SecondaryUpdate;
      }
    }
  }

  // finish after native primary and v10 explosion handling
  ((void (*)(Moby*))0x003F6170)(moby);
}

//--------------------------------------------------------------------------
void skillsProjectilesInit(void)
{
  HOOK_JAL(0x003B6B88, &skillsViperShotSpawn);
  HOOK_JAL(0x003C2BB4, &skillsViperAreaExplosion);
  HOOK_JAL(0x003FC434, &skillsFusionGetHits);
  HOOK_JAL(0x003F6310, &skillsB6ProjectileMove);
  HOOK_JAL(0x003F7138, &skillsB6OnExplode);
}
