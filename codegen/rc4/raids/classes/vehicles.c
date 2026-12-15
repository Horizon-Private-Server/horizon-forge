/***************************************************
 * FILENAME :    vehicles.c
 *
 * DESCRIPTION :
 *      Vehicle health and damage tuning for equipped class skills.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <float.h>

#include <libdl/game.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/string.h>
#include <libdl/vehicle.h>
#include <libdl/utils.h>

#include "classes/skills.h"
#include "classes/internal.h"
#include "game.h"
#include "utils.h"

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct SkillsVehicleTuning
{
  float HealthMultiplier;
  float DriverDamage;
  float PassengerDamage;
};

struct SkillsVehicleState
{
  Vehicle* Vehicle;
  Moby* Moby;
  int UID;
  float BaseMaxHealth;
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
static const struct SkillsVehicleTuning skillsVehicleTuning[] = {
  { 2, 50, 100 }, // puma
  { 3, 75, 120 }, // hovership
  { 0, 0, 0 },
  { 0, 0, 0 },
  { 0, 0, 0 },
  { 3, 50, 120 }, // landstalker
  { 1, 50, 0 }, // hoverbike
};

struct SkillsVehicleState skillsVehicleStates[GAME_MAX_PLAYERS * 2];

//--------------------------------------------------------------------------
// vehicle skills
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
int skillsVehicleIsSupported(Vehicle* vehicle)
{
  return vehicle && vehicle->vehicleType >= 0 && vehicle->vehicleType < COUNT_OF(skillsVehicleTuning)
    && skillsVehicleTuning[vehicle->vehicleType].HealthMultiplier > 0;
}

//--------------------------------------------------------------------------
int skillsVehicleStateIsValid(struct SkillsVehicleState* state)
{
  return state->Vehicle && state->Moby && !mobyIsDestroyed(state->Moby) && state->Moby->UID == state->UID
    && state->Vehicle->pMoby == state->Moby && skillsVehicleIsSupported(state->Vehicle);
}

//--------------------------------------------------------------------------
struct SkillsVehicleState* skillsTrackVehicle(Vehicle* vehicle)
{
  if (!skillsVehicleIsSupported(vehicle) || !vehicle->pMoby) return NULL;

  int i;
  struct SkillsVehicleState* freeState = NULL;
  for (i = 0; i < COUNT_OF(skillsVehicleStates); ++i) {
    struct SkillsVehicleState* state = &skillsVehicleStates[i];
    if (skillsVehicleStateIsValid(state)) {
      if (state->Vehicle == vehicle) return state;
    } else if (!freeState) {
      freeState = state;
    }
  }
  if (!freeState) return NULL;

  freeState->Vehicle = vehicle;
  freeState->Moby = vehicle->pMoby;
  freeState->UID = vehicle->pMoby->UID;
  freeState->BaseMaxHealth = vehicle->maxHP;
  return freeState;
}

//--------------------------------------------------------------------------
Player* skillsGetVehicleOccupant(Vehicle* vehicle, Player* player)
{
  return playerIsValid(player) && playerIsConnected(player) && !playerIsDead(player)
    && player->Health > 0 && player->InVehicle && player->Vehicle == vehicle ? player : NULL;
}

//--------------------------------------------------------------------------
void skillsUpdateVehicle(struct SkillsVehicleState* state)
{
  if (!skillsVehicleStateIsValid(state)) {
    memset(state, 0, sizeof(*state));
    return;
  }

  Vehicle* vehicle = state->Vehicle;
  const struct SkillsVehicleTuning* tuning = &skillsVehicleTuning[vehicle->vehicleType];
  Player* driver = skillsGetVehicleOccupant(vehicle, vehicle->pDriver);
  Player* passenger = skillsGetVehicleOccupant(vehicle, vehicle->pPassenger);
  float maxHealth = state->BaseMaxHealth;
  if (driver) {
    vector_write(driver->Velocity, 0); // make sure predictive movements aren't used
    state->BaseMaxHealth = driver->MaxHealth * tuning->HealthMultiplier;
    maxHealth = state->BaseMaxHealth * skillsGetPlayerFactor(driver, RAIDS_CLASS_SKILL_VEHICLE_HEALTH);
  }

  // set vehicle stats
  if (maxHealth > 0 && maxHealth <= FLT_MAX) {
    vehicle->maxHP = maxHealth;
    if (vehicle->hitPoints > maxHealth)
      vehicle->hitPoints = maxHealth;
  }
  vehicle->fDriverAttackDamage = tuning->DriverDamage * skillsGetPlayerFactor(driver, RAIDS_CLASS_SKILL_VEHICLE_DAMAGE);
  vehicle->fPassengerAttackDamage = tuning->PassengerDamage * skillsGetPlayerFactor(passenger, RAIDS_CLASS_SKILL_VEHICLE_DAMAGE);
}

//--------------------------------------------------------------------------
void skillsOnVehicleInitialized(Vehicle* vehicle)
{
  if (!skillsVehicleIsSupported(vehicle)) return;

  vehicle->maxHP = vehicle->hitPoints = 10000;
  vehicle->fDriverAttackDamage = skillsVehicleTuning[vehicle->vehicleType].DriverDamage;
  vehicle->fPassengerAttackDamage = skillsVehicleTuning[vehicle->vehicleType].PassengerDamage;
  struct SkillsVehicleState* state = skillsTrackVehicle(vehicle);
  if (state)
    state->BaseMaxHealth = 10000;
}

//--------------------------------------------------------------------------
void skillsVehiclesTick(void)
{
  int i;
  Player** players = playerGetAll();

  if (!MapConfig.State) return;

  // track when a player is in a vehicle
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = players[i];
    if (playerIsValid(player) && player->InVehicle)
      skillsTrackVehicle(player->Vehicle);
  }

  // update each tracked vehicle
  for (i = 0; i < COUNT_OF(skillsVehicleStates); ++i)
    skillsUpdateVehicle(&skillsVehicleStates[i]);

  // release empty vehicles after removing their bonuses
  for (i = 0; i < COUNT_OF(skillsVehicleStates); ++i) {
    struct SkillsVehicleState* state = &skillsVehicleStates[i];
    if (state->Vehicle && !skillsGetVehicleOccupant(state->Vehicle, state->Vehicle->pDriver)
        && !skillsGetVehicleOccupant(state->Vehicle, state->Vehicle->pPassenger))
      memset(state, 0, sizeof(*state));
  }
}

//--------------------------------------------------------------------------
void skillsVehiclesInit(void)
{
  memset(skillsVehicleStates, 0, sizeof(skillsVehicleStates));
}
