/***************************************************
 * FILENAME :    goalpad.c
 *
 * DESCRIPTION :
 *      Goal pads with team beams and player arrival tracking.
 */

#include <tamtypes.h>

#include <libdl/game.h>
#include <libdl/math3d.h>
#include <libdl/player.h>
#include <libdl/radar.h>
#include <libdl/sound.h>
#include <libdl/team.h>
#include <libdl/ui.h>
#include "common.h"
#include "goalpad.h"

// native cq light pvars (ntsc-u update: 0x003ea4d0)
struct GoalpadBeamPVar
{
  u32 Alpha;
  int PulseDirection;
  int Pulse;
  float CaptureProgress;
  short Team;
  short CaptureTeam;
  short Neutral;
  short AlwaysRender;
  float Reserved18;
  float Flash;
  int Handle;
  int Reserved24[3];
};

//--------------------------------------------------------------------------
void goalpadUpdateSound(Moby* moby, int active)
{
  struct GoalpadPVar* pvars = moby->PVar;

  // discard finished sounds and reused channels
  if (pvars->SoundHandle != -1) {
    SoundData* sound = soundGetData(pvars->SoundHandle & 0x3f);
    if (sound->unique_id != ((u16)pvars->SoundHandle >> 6)
        || sound->pMoby != moby || !sound->status)
      pvars->SoundHandle = -1;
  }

  // keep the pad's native sound playing while active
  if (active) {
    if (pvars->SoundHandle == -1)
      pvars->SoundHandle = (short)mobyPlaySound(0, 4, moby);
  } else if (pvars->SoundHandle != -1) {
    soundKillByHandle(pvars->SoundHandle);
    pvars->SoundHandle = -1;
  }
}

//--------------------------------------------------------------------------
void goalpadRemoveBeam(Moby* moby)
{
  struct GoalpadPVar* pvars = moby->PVar;
  Moby* beam = pvars->Beam;

  // destroy the pad's beam
  if (beam && !mobyIsDestroyed(beam) && beam->OClass == MOBY_ID_CQ_LIGHT && beam->PParent == moby)
    mobyDestroy(beam);

  pvars->Beam = NULL;
  pvars->BeamUpdate = NULL;
  goalpadUpdateSound(moby, 0);
}

//--------------------------------------------------------------------------
void goalpadBeamUpdate(Moby* beam)
{
  Moby* pad = beam->PParent;

  // destroy orphaned beams
  if (!pad || mobyIsDestroyed(pad) || pad->OClass != GOALPAD_OCLASS || !pad->PVar) {
    mobyDestroy(beam);
    return;
  }

  struct GoalpadPVar* pvars = pad->PVar;
  if (pvars->Beam != beam || !pvars->Initialized
      || pad->State != GOALPAD_STATE_ON || !pvars->BeamUpdate) {
    mobyDestroy(beam);
    return;
  }

  // update position and team
  vector_copy(beam->Position, pad->Position);
  struct GoalpadBeamPVar* beamPvars = beam->PVar;
  beamPvars->Team = pvars->Team <= TEAM_WHITE ? pvars->Team : TEAM_BLUE;
  beamPvars->CaptureTeam = TEAM_WHITE;
  beamPvars->CaptureProgress = 1;

  // run native initialization, pulse and draw registration
  pvars->BeamUpdate(beam);

  // native initialization clears progress and applies conquest flags
  // restore the standalone beam settings before drawing
  beamPvars->CaptureProgress = 1;
  beamPvars->Neutral = 0;
  beamPvars->AlwaysRender = 0;
}

//--------------------------------------------------------------------------
void goalpadUpdateBeam(Moby* moby)
{
  struct GoalpadPVar* pvars = moby->PVar;
  Moby* beam = pvars->Beam;

  if (beam && !mobyIsDestroyed(beam) && beam->OClass == MOBY_ID_CQ_LIGHT && beam->PParent == moby)
    return;

  pvars->Beam = NULL;
  pvars->BeamUpdate = NULL;

  // spawn beam
  beam = mobySpawn(MOBY_ID_CQ_LIGHT, sizeof(struct GoalpadBeamPVar));
  if (!beam) return;

  if (!beam->PVar || !beam->PUpdate) {
    mobyDestroy(beam);
    return;
  }

  // attach local beam
  pvars->Beam = beam;
  pvars->BeamUpdate = (void (*)(Moby*))beam->PUpdate;
  beam->PParent = moby;
  beam->PUpdate = &goalpadBeamUpdate;
  beam->UpdateDist = 255;
  beam->DrawDist = 0x7FFF;

  // cq lights have no model; draw only through the native fx callback
  beam->ModeBits |= MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;
  beam->ModeBits &= ~MOBY_MODE_BIT_NO_UPDATE;
  beam->CollActive = -1;

  vector_copy(beam->Position, moby->Position);
  vector_write(beam->Rotation, 0);
}

//--------------------------------------------------------------------------
void goalpadClearBlip(Moby* moby)
{
  RadarBlip* blips = radarGetBlips();
  int i;
  for (i = 0; i < RADAR_BLIPS_ARRAY_SIZE; ++i) {
    if (blips[i].Moby != moby) continue;

    blips[i].Life = 0;
    blips[i].Type = -1;
    blips[i].Moby = NULL;
  }
}

//--------------------------------------------------------------------------
void goalpadUpdateVisibility(Moby* moby)
{
  struct GoalpadPVar* pvars = moby->PVar;
  int team = pvars->Team <= TEAM_WHITE ? pvars->Team : TEAM_BLUE;

  // apply team glow
  moby->ModeBits |= MOBY_MODE_BIT_HAS_GLOW;
  moby->GlowRGBA = TEAM_COLORS[team];

  // show active and completed pads
  if (moby->State == GOALPAD_STATE_ON || moby->State == GOALPAD_STATE_COMPLETED)
    moby->ModeBits &= ~MOBY_MODE_BIT_HIDDEN;
  else
    moby->ModeBits |= MOBY_MODE_BIT_HIDDEN;

  // collision only while visible
  moby->CollActive = (moby->ModeBits & (MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_DISABLED)) ? -1 : 0;
}

//--------------------------------------------------------------------------
void goalpadOnStateChanged(Moby* moby)
{
  struct GoalpadPVar* pvars = moby->PVar;

  // clear arrivals when activated or switched off
  if (moby->State == GOALPAD_STATE_OFF || moby->State == GOALPAD_STATE_ON) {
    pvars->ReachedMask = 0;
    pvars->NearbyMask = 0;
  }

  pvars->Initialized = 1;
  goalpadUpdateVisibility(moby);

  // remove inactive effects
  if (moby->State != GOALPAD_STATE_ON) {
    pvars->NearbyMask = 0;
    goalpadClearBlip(moby);
    goalpadRemoveBeam(moby);
  }
}

//--------------------------------------------------------------------------
int goalpadPlayersReached(Moby* moby)
{
  struct GoalpadPVar* pvars = moby->PVar;
  u32 requiredMask = 0;
  u32 participatingMask = 0;
  u32 nearbyMask = 0;
  int team = pvars->Team <= TEAM_WHITE ? pvars->Team : TEAM_BLUE;
  float radius = pvars->ReachRadius;

  // validate reach radius
  if (!(radius > 0 && radius <= 1000)) radius = 3;

  // find eligible players
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    if (!playerIsValid(player)) continue;

    if (pvars->Completion == GOALPAD_COMPLETION_LOCAL && !player->IsLocal) continue;
    if (pvars->SameTeamOnly && player->Team != team) continue;

    // retain arrival history for eligible dead players
    participatingMask |= 1u << i;

    // count required players
    int isDead = playerIsDead(player);
    if (isDead && !pvars->IncludeDeadPlayers) continue;

    requiredMask |= 1u << i;
    if (isDead) continue;

    // check reach radius
    VECTOR delta;
    vector_subtract(delta, player->PlayerPosition, moby->Position);
    if (vector_sqrmag(delta) <= radius * radius)
      nearbyMask |= 1u << i;
  }

  // keep arrivals or require current proximity
  pvars->ReachedMask = pvars->RequirePlayersStayNearby
    ? nearbyMask : (pvars->ReachedMask | nearbyMask) & participatingMask;

  // check completion
  int completed = requiredMask && (pvars->Completion == GOALPAD_COMPLETION_ALL
    ? (pvars->ReachedMask & requiredMask) == requiredMask
    : (pvars->ReachedMask & requiredMask) != 0);

  // notify local players on entry while waiting for others
  u32 enteredMask = nearbyMask & ~pvars->NearbyMask;
  pvars->NearbyMask = nearbyMask;
  if (!completed && pvars->Completion == GOALPAD_COMPLETION_ALL) {
    for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
      if (!(enteredMask & (1u << i))) continue;

      Player* player = playerGetFromIndex(i);
      if (player->IsLocal && player->LocalPlayerIndex >= 0
          && player->LocalPlayerIndex < GAME_MAX_LOCALS)
        uiShowPopup(player->LocalPlayerIndex, "Waiting for players");
    }
  }

  return completed;
}

//--------------------------------------------------------------------------
void goalpadUpdate(Moby* moby)
{
  struct GoalpadPVar* pvars = moby->PVar;

  if (!isInGame() || gameHasEnded()) {
    goalpadUpdateSound(moby, 0);
    return;
  }

  // detect when state was changed
  if ((moby->Triggers & 1) == 0) {
    goalpadOnStateChanged(moby);
    moby->Triggers |= 1;
  }

  goalpadUpdateVisibility(moby);

  if (!pvars->Initialized || moby->State != GOALPAD_STATE_ON
      || (moby->ModeBits & (MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_DISABLED))) {
    pvars->NearbyMask = 0;
    goalpadClearBlip(moby);
    goalpadRemoveBeam(moby);
    return;
  }

  // complete when the player requirement is met
  if (goalpadPlayersReached(moby)) {
    mobySetState(moby, GOALPAD_STATE_COMPLETED, -1);
    goalpadUpdateSound(moby, 0);
    return;
  }

  // update beam and radar blip
  goalpadUpdateBeam(moby);
  goalpadUpdateSound(moby, pvars->Beam != NULL);

  int blipIdx = radarGetBlipIndex(moby);
  if (blipIdx >= 0) {
    RadarBlip* blip = radarGetBlips() + blipIdx;
    blip->X = moby->Position[0];
    blip->Y = moby->Position[1];
    blip->Life = 0x1F;
    blip->Type = 17;
    blip->Team = pvars->Team <= TEAM_WHITE ? pvars->Team : TEAM_BLUE;
    blip->Moby = moby;
  }
}

//--------------------------------------------------------------------------
void goalpadInit(void)
{
  // set update functions
  Moby* moby = mobyListGetStart();
  while ((moby = mobyFindNextByOClass(moby, GOALPAD_OCLASS))) {
    if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct GoalpadPVar* pvars = moby->PVar;

      // reset runtime state
      pvars->Initialized = 0;
      pvars->ReachedMask = 0;
      pvars->NearbyMask = 0;
      pvars->Beam = NULL;
      pvars->BeamUpdate = NULL;
      pvars->SoundHandle = -1;

      // set update function and initial state
      moby->PUpdate = &goalpadUpdate;
      moby->UpdateDist = 255;
      moby->ModeBits = MOBY_MODE_BIT_NO_POST_UPDATE;
      mobySetState(moby, pvars->DefaultState == GOALPAD_STATE_ON ? GOALPAD_STATE_ON : GOALPAD_STATE_OFF, -1);
      moby->Triggers &= ~1;
      goalpadUpdateVisibility(moby);
    }

    ++moby;
  }
}
