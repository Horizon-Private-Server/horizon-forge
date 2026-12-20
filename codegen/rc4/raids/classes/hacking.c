/***************************************************
 * FILENAME :    hacking.c
 *
 * DESCRIPTION :
 *      Player skill bonuses for security orbs and boltcrank capture.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <tamtypes.h>

#include <libdl/game.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/utils.h>

#include "classes/skills.h"
#include "classes/internal.h"
#include "game.h"
#include "mobys/skillfield.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define SKILLS_HACKING_ACTIVE_WINDOW_MS  (2 * TIME_SECOND / TPS)
#define SKILLS_HACKING_ORB_TIMER_OFFSET  (0x114)
#define SKILLS_HACKING_CRANK_FORWARD     (3)
#define SKILLS_HACKING_CRANK_REVERSE     (4)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct SkillsHackingState
{
  Moby* Orb;
  int OrbUID;
  int LastHackTime; // game time in milliseconds
  float ExtraTicks; // fractional capture ticks carried between updates
};

// preserve native mp crank offsets, including padding between fields
struct SkillsHackingCrankVars
{
  u8 Native00[0x10];
  int PlayerIdx;      // 0x10: index into playerGetAll()
  u8 Native14[0x14];
  float Rotations;    // 0x28: authored turns required for full capture
};

// valid only while the native crank update runs
struct SkillsHackingCrankUpdate
{
  Player* Player;
  Moby* Crank;
  float StartX;
  float StartY;
  float Factor;
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct SkillsHackingState skillsHackingStates[GAME_MAX_PLAYERS];
struct SkillsHackingCrankUpdate skillsHackingCrankUpdate;

//--------------------------------------------------------------------------
// security orbs
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillsHackerOrbOnHack(Player* player, Moby* orb)
{
  // retain native activation, interrupted progress and state transitions
  ((void (*)(Player*, Moby*))0x00427020)(player, orb);

  if (!orb || !orb->PVar) return;
  if (!skillsPlayerIsReady(player)) return;
  if (playerIsDead(player) || player->Health <= 0) return;

  int now = gameGetTime();
  struct SkillsHackingState* state = &skillsHackingStates[player->PlayerId];

  // discard fractional progress when changing targets or resuming after an interruption
  if (state->Orb != orb || state->OrbUID != orb->UID
      || (u32)(now - state->LastHackTime) > SKILLS_HACKING_ACTIVE_WINDOW_MS) {
    state->ExtraTicks = 0;
  }

  state->Orb = orb;
  state->OrbUID = orb->UID;
  state->LastHackTime = now;
}

//--------------------------------------------------------------------------
int skillsHackerOrbDecCaptureTimer(Moby* orb)
{
  short* timer = (short*)((u8*)orb->PVar + SKILLS_HACKING_ORB_TIMER_OFFSET);
  struct SkillsHackingState* hacker = NULL;
  float factor = 1.0f;
  int now = gameGetTime();

  // native capture advances once per orb tick; use the strongest active hacker
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    struct SkillsHackingState* state = &skillsHackingStates[i];
    if (state->Orb != orb || state->OrbUID != orb->UID) continue;
    if ((u32)(now - state->LastHackTime) > SKILLS_HACKING_ACTIVE_WINDOW_MS) continue;

    Player* player = playerGetFromIndex(i);
    if (!skillsPlayerIsReady(player)) continue;
    if (playerIsDead(player) || player->Health <= 0) continue;

    float playerFactor = skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_HACKING_SPEED)
      + skillfieldGetHackingBonus(player);
    if (playerFactor > factor) {
      factor = playerFactor;
      hacker = state;
    }
  }

  // accumulate sub-tick bonuses before applying whole ticks to the native timer
  if (hacker && *timer > 0) {
    hacker->ExtraTicks += factor - 1.0f;
    int extraTicks = (int)hacker->ExtraTicks;
    hacker->ExtraTicks -= extraTicks;

    // leave the final decrement to the native helper so completion keeps its return value
    if (extraTicks >= *timer) extraTicks = *timer - 1;
    *timer -= extraTicks;
  }

  return ((int (*)(short*))0x004D6DF0)(timer);
}

//--------------------------------------------------------------------------
// boltcranks
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
// scale the tangent step before native radius correction, facing and capture accounting
float skillsBoltCrankMovePlayer(float dx, float dy)
{
  struct SkillsHackingCrankUpdate* update = &skillsHackingCrankUpdate;
  Player* player = update->Player;
  if (player) {
    player->PlayerPosition[0] = update->StartX + (player->PlayerPosition[0] - update->StartX) * update->Factor;
    player->PlayerPosition[1] = update->StartY + (player->PlayerPosition[1] - update->StartY) * update->Factor;
    dx = update->Crank->Position[0] - player->PlayerPosition[0];
    dy = update->Crank->Position[1] - player->PlayerPosition[1];
  }

  return ((float (*)(float, float))0x004D7368)(dx, dy);
}

//--------------------------------------------------------------------------
void skillsBoltCrankUpdate(Moby* crank)
{
  struct SkillsHackingCrankVars* pvars = crank->PVar;
  struct SkillsHackingCrankUpdate* update = &skillsHackingCrankUpdate;
  update->Player = NULL;

  if (pvars && pvars->Rotations > 0
      && (crank->State == SKILLS_HACKING_CRANK_FORWARD || crank->State == SKILLS_HACKING_CRANK_REVERSE)) {
    Player* player = playerGetFromIndex(pvars->PlayerIdx);
    if (skillsPlayerIsReady(player) && !playerIsDead(player) && player->Health > 0
        && player->PlayerState == PLAYER_STATE_BOLT_CRANK) {
      float factor = skillsGetPlayerFactor(player, RAIDS_CLASS_SKILL_HACKING_SPEED)
        + skillfieldGetHackingBonus(player);
      if (factor > 1.0f) {
        update->Player = player;
        update->Crank = crank;
        update->StartX = player->PlayerPosition[0];
        update->StartY = player->PlayerPosition[1];
        update->Factor = factor;
      }
    }
  }

  // native progress follows the faster movement with the authored turn count
  ((void (*)(Moby*))0x003D7510)(crank);
  update->Player = NULL;
}

//--------------------------------------------------------------------------
// lifecycle
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillsHackingResetPlayer(int playerId)
{
  if (playerId < 0 || playerId >= GAME_MAX_PLAYERS) return;

  memset(&skillsHackingStates[playerId], 0, sizeof(skillsHackingStates[playerId]));
}

//--------------------------------------------------------------------------
void skillsHackingInit(void)
{
  memset(skillsHackingStates, 0, sizeof(skillsHackingStates));
  memset(&skillsHackingCrankUpdate, 0, sizeof(skillsHackingCrankUpdate));

  // reinstall hooks in the reloaded map overlays (code.0002 and code.0006)
  // the orb interface supplies the actual hacker, including remote players
  POKE_U32(0x00383900, (u32)&skillsHackerOrbOnHack);
  HOOK_JAL_OP(0x00426864, &skillsHackerOrbDecCaptureTimer, 0x0220202D); // move a0, s1

  // replace the post-movement angle lookup for forward and reverse cranking
  HOOK_JAL(0x003D83D0, &skillsBoltCrankMovePlayer);
  HOOK_JAL(0x003D8ED0, &skillsBoltCrankMovePlayer);

  Moby* crank = mobyListGetStart();
  while ((crank = mobyFindNextByOClass(crank, MOBY_ID_BOLT_CRANK_MP))) {
    if (!mobyIsDestroyed(crank)) crank->PUpdate = &skillsBoltCrankUpdate;
    ++crank;
  }
}
