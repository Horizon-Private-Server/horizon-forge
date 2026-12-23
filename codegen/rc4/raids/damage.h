/***************************************************
 * FILENAME :    damage.h
 *
 * DESCRIPTION :
 *      Shared Raids damage flags, sources and event contracts.
 */

#ifndef RAIDS_DAMAGE_H
#define RAIDS_DAMAGE_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/weapon.h>

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define MOB_DAMAGE_FLAG_SHOCK (0x40)
#define MOB_DAMAGE_FLAG_BASE (0x00081801)

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
enum MobDamageSource
{
  MOB_DAMAGE_SOURCE_UNKNOWN = 0,
  MOB_DAMAGE_SOURCE_WRENCH,
  MOB_DAMAGE_SOURCE_DUAL_VIPERS,
  MOB_DAMAGE_SOURCE_MAGMA_CANNON,
  MOB_DAMAGE_SOURCE_ARBITER,
  MOB_DAMAGE_SOURCE_FUSION_RIFLE,
  MOB_DAMAGE_SOURCE_MINE_LAUNCHER,
  MOB_DAMAGE_SOURCE_B6_OBLITERATOR,
  MOB_DAMAGE_SOURCE_SCORPION_FLAIL,
  MOB_DAMAGE_SOURCE_HOLOSHIELD,
  MOB_DAMAGE_SOURCE_PUMA,
  MOB_DAMAGE_SOURCE_HOVERBIKE,
  MOB_DAMAGE_SOURCE_LANDSTALKER,
  MOB_DAMAGE_SOURCE_HOVERSHIP,
  MOB_DAMAGE_SOURCE_COUNT
};

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------

// shared map/patch ABI; add fields before Reserved and reduce its width
struct RaidsDamageFlags
{
  // visual only; damage was already reduced, so show a green damage bubble
  u32 ReducedDamage : 1;

  // gameplay; validated weak point hit for the target's counters and reactions
  // may carry zero hp damage when reporting a counter independently of hp damage
  u32 WeakPointHit : 1;

  // gameplay; applies or refreshes slag and selects damage scaling on coated mobs
  u32 Slag : 1;

  // gameplay; gates crit modifiers and the finalizer's single CritMultiplier application
  // required for both normal and super crit damage; also selects crit bubble feedback
  u32 Critical : 1;

  // visual only; marks an upgraded crit with red bubbles, a larger pop and '!'
  // requires Critical for damage scaling; the producer sets CritMultiplier separately
  // setting this flag alone neither selects nor applies a damage multiplier
  u32 SuperCritical : 1;

  // gameplay; refreshes the brief movement slowdown, including holoshield hits
  u32 SlowdownTrap : 1;

  // gameplay; sets strong knockback parameters and requests a forced flinch
  u32 ForceKnockback : 1;

  // unused; keep zero and allocate future flags from these bits
  u32 Reserved : 25;
};

struct Knockback
{
  short Angle;
  u8 Power;
  u8 Ticks;
  char Force;
};

struct MobDamageEventArgs
{
  int SourceUID;
  u32 DamageFlags;
  u32 DamageQuarters;
  struct RaidsDamageFlags CustomFlags;
  struct Knockback Knockback;
  u16 SourceOClass;
  u8 ActionId;
};

// native contacts may have zero damage; only validated weak points can forward those hits
struct MobLocalDamageEventArgs
{
  float Damage;
  u32 DamageFlags;
  struct RaidsDamageFlags CustomFlags;
  Moby* Damager;
  Player* PlayerDamager;
  MobyColDamage* Collision;
};

// local calculation only; damage is quantized once when the event is sent
struct RaidsPlayerDamageContext
{
  Player* Attacker;
  Moby* Source;
  Moby* Target;
  int WeaponId;
  int DamageSource; // enum MobDamageSource
  float Damage;
  float CritChance;
  float CritMultiplier;
  u32 DamageFlags;
  struct RaidsDamageFlags CustomFlags;
};

//--------------------------------------------------------------------------
// layout checks
//--------------------------------------------------------------------------
typedef char RaidsDamageFlagsSizeCheck[sizeof(struct RaidsDamageFlags) == 4 ? 1 : -1];
typedef char MobDamageEventArgsSizeCheck[sizeof(struct MobDamageEventArgs) == 28 ? 1 : -1];

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
enum MobDamageSource getDamageSourceFromOClass(short oclass);
enum WEAPON_IDS getWeaponIdFromDamageSource(enum MobDamageSource source);

#endif // RAIDS_DAMAGE_H
