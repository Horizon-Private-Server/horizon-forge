/***************************************************
 * FILENAME :    movement.c
 *
 * DESCRIPTION :
 *      Chargeboots, extra jumps, hovering and wall-walk coordination.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <libdl/game.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/moby.h>
#include <libdl/pad.h>
#include <libdl/player.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/weapon.h>
#include <libdl/utils.h>

#include "classes/skills.h"
#include "classes/internal.h"
#include "classes/wallwalk.h"
#include "bank/bank.h"
#include "game.h"
#include "utils.h"

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct SkillsMovementState
{
  Player* Player;
  int ClassType;
  int ExtraJumps;
  int ExtraJumpLimit;
  int HoverTicks;
  int HoverDuration;
  int ChargebootExtraTicks;
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct SkillsMovementState skillsMovementStates[GAME_MAX_PLAYERS];

//--------------------------------------------------------------------------
// movement skills
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
struct SkillsMovementState* skillsSyncMovementState(Player* player)
{
  if (!skillsPlayerIsReady(player)) return NULL;

  struct SkillsMovementState* state = &skillsMovementStates[player->PlayerId];
  RaidsPlayerClassProgress_t* playerClass = bankGetPlayerEquippedClass(player->PlayerId);
  int extraJumps = (int)skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_EXTRA_JUMPS);
  int hoverDuration = (int)(TPS * skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_HOVERBOOTS));

  if (state->Player != player || state->ClassType != playerClass->ClassType
      || state->ExtraJumpLimit != extraJumps || state->HoverDuration != hoverDuration) {
    // preserve the wall-walk budget when movement ranks change in midair
    if (state->Player != player || state->ClassType != playerClass->ClassType)
      skillsResetPlayer(player);
    else {
      skillsCombatResetPlayer(player->PlayerId);
      skillsSuppliesResetPlayer(player->PlayerId);
      memset(state, 0, sizeof(*state));
      state->HoverTicks = -1;
    }
    state->Player = player;
    state->ClassType = playerClass->ClassType;
    state->ExtraJumpLimit = extraJumps;
    state->HoverDuration = hoverDuration;
  }
  return state;
}

//--------------------------------------------------------------------------
void skillsChargebootUpdate(Player* player, struct SkillsMovementState* state)
{
  if (player->PlayerState != PLAYER_STATE_CHARGE) {
    state->ChargebootExtraTicks = -1; // refill the budget on the next charge
    return;
  }

  if (state->ChargebootExtraTicks < 0) {
    float factor = skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_CHARGEBOOT_LENGTH);
    state->ChargebootExtraTicks = (int)floorf(TPS * (factor - 1.0f) + 0.5f);
  }

  // extend full-speed travel between the native ramp at 50 and exit at 61
  if (state->ChargebootExtraTicks > 0 && player->timers.state > 55 && player->timers.state < 61) {
    int ticks = player->timers.state - 55;
    if (ticks > state->ChargebootExtraTicks)
      ticks = state->ChargebootExtraTicks;
    player->timers.state -= ticks;
    state->ChargebootExtraTicks -= ticks;
  }
}

//--------------------------------------------------------------------------
void skillsExtraJumpsOnDoubleJump(Player* player, int stateId, int a2, int a3, int t0)
{
  PlayerVTable* vtable = playerGetVTable(player);
  if (!vtable || !vtable->UpdateState) return;

  struct SkillsMovementState* state = skillsPlayerHasMovementInput(player) ? skillsSyncMovementState(player) : NULL;
  if (wallwalkIsActive(player)) return;
  if (state && state->ExtraJumpLimit > 0
      && (player->PlayerState == PLAYER_STATE_JUMP || player->PlayerState == PLAYER_STATE_RUN_JUMP)
      && (state->ExtraJumps < state->ExtraJumpLimit || player->timers.state < 6)) {
    POKE_U8((u32)player + 0x1CA0 + 0xFF, 0); // native double-jump/flip flag
    return;
  }
  if (state)
    state->ExtraJumps = 0;
  vtable->UpdateState(player, stateId, a2, a3, t0);
}

//--------------------------------------------------------------------------
void skillsExtraJumpsUpdate(Player* player, struct SkillsMovementState* state)
{
  if (wallwalkIsActive(player)) return;
  if (player->Ground.onGood || (player->PlayerState != PLAYER_STATE_JUMP && player->PlayerState != PLAYER_STATE_RUN_JUMP)) {
    state->ExtraJumps = 0;
    return;
  }

  if (state->ExtraJumpLimit <= 0) return;

  int mappedJump = padGetMappedPad(0x40, player->PlayerId);
  PlayerVTable* vtable = playerGetVTable(player);
  if (mappedJump > 0 && vtable && vtable->UpdateState && player->timers.state > 6
      && playerPadGetAnyButtonDown(player, mappedJump << 8) > 0) {
    if (state->ExtraJumps < state->ExtraJumpLimit) {
      ++state->ExtraJumps;
      vtable->UpdateState(player, PLAYER_STATE_JUMP, 1, 1, 1);
      POKE_U8((u32)player + 0x1CA0 + 0xFF, 0);
    } else {
      POKE_U8((u32)player + 0x1CA0 + 0xFF, 1);
    }
  }
}

//--------------------------------------------------------------------------
void skillsHoverbootsUpdate(Player* player, struct SkillsMovementState* state)
{
  if (wallwalkIsActive(player)) {
    state->HoverTicks = -1;
    return;
  }
  if (player->Ground.onGood) {
    state->HoverTicks = 0;
    return;
  }

  int canHover = player->PlayerState == PLAYER_STATE_WALK || player->PlayerState == PLAYER_STATE_IDLE
    || player->PlayerState == PLAYER_STATE_FALL || player->PlayerState == PLAYER_STATE_GET_HIT;
  if (!canHover) {
    state->HoverTicks = -1;
    return;
  }

  if (state->HoverDuration > 0 && state->HoverTicks >= 0 && state->HoverTicks < state->HoverDuration) {
    player->Ground.offGood = 0;
    ++state->HoverTicks;

    if ((state->HoverTicks % 10) == 0) {
      mobySpawnExplosion(vector_read(player->PlayerPosition),
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, NULL,
        0, 0, 0, 0, 0, 0, 0, 0, 0x80003080, 0, NULL, NULL, 0, 0.5, 0, 0, 0);
    }
  }
}

//--------------------------------------------------------------------------
void skillsWallWalkTick(Player* player, struct SkillsMovementState* state)
{
  float duration = skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_WALL_WALKING);
  wallwalkUpdate(player, state->ClassType, duration, skillsPlayerHasMovementInput(player));

  if (player->IsLocal && player->Health > 0 && duration > 0)
    skillsRegisterCooldown(RAIDS_CLASS_SKILL_WALL_WALKING, 60, 0x80FFB060,
      wallwalkGetCooldown(player), 1);
}

//--------------------------------------------------------------------------
void skillsMovementResetPlayer(int playerId)
{
  memset(&skillsMovementStates[playerId], 0, sizeof(skillsMovementStates[0]));
  skillsMovementStates[playerId].ClassType = -1;
  skillsMovementStates[playerId].HoverTicks = -1; // landing arms hover; changing class in midair does not
}

//--------------------------------------------------------------------------
void skillsOnPlayerUpdate(Player* player)
{
  if (!skillsPlayerIsReady(player) || playerIsDead(player)) {
    skillsResetPlayer(player);
    return;
  }

  struct SkillsMovementState* state = skillsSyncMovementState(player);
  skillsChargebootUpdate(player, state);
  skillsDamageImmunityUpdate(player);
  skillsSuppliesUpdate(player);
  if (!skillsPlayerHasMovementInput(player)) {
    if (!player->Ground.onGood)
      state->HoverTicks = -1;
    return;
  }
  skillsHoverbootsUpdate(player, state);
}

//--------------------------------------------------------------------------
void skillsMovementTick(Player* player)
{
  struct SkillsMovementState* state = skillsSyncMovementState(player);
  skillsWallWalkTick(player, state);
  if (skillsPlayerHasMovementInput(player)) {
    // poll before dlPostUpdate advances the map's pad history
    skillsExtraJumpsUpdate(player, state);
  }
}

//--------------------------------------------------------------------------
void skillsMovementInit(void)
{
  memset(skillsMovementStates, 0, sizeof(skillsMovementStates));
  HOOK_JAL(0x0060C660, &skillsExtraJumpsOnDoubleJump);
}
