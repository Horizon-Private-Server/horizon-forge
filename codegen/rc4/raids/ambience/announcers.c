/***************************************************
 * FILENAME :    announcers.c
 *
 * DESCRIPTION :
 *      Handles shared Dallas and Juanita raid commentary.
 */

#include <tamtypes.h>

#include <libdl/dialog.h>
#include <libdl/game.h>
#include <libdl/gamesettings.h>
#include <libdl/net.h>
#include <libdl/player.h>
#include <libdl/random.h>
#include <libdl/string.h>
#include <libdl/time.h>

#include "common.h"
#include "maputils.h"
#include "game.h"
#include "utils.h"
#include "checkpoint.h"
#include "ambience/announcers.h"

#define ANNOUNCERS_INITIAL_DELAY_MS        (37 * TIME_SECOND)
#define ANNOUNCERS_MIN_SILENCE_MS          (110 * TIME_SECOND)
#define ANNOUNCERS_MAX_SILENCE_MS          (170 * TIME_SECOND)
#define ANNOUNCERS_DIALOG_QUIET_MS         (5 * TIME_SECOND)
#define ANNOUNCERS_COMBAT_WINDOW_MS        (8 * TIME_SECOND)
#define ANNOUNCERS_EVENT_LIFETIME_MS       (12 * TIME_SECOND)
#define ANNOUNCERS_CHECKPOINT_LIFETIME_MS  (45 * TIME_SECOND)
#define ANNOUNCERS_HEALTH_GAP_MS           (15 * TIME_SECOND)
#define ANNOUNCERS_CHECKPOINT_MIN_GAP_MS   (20 * TIME_SECOND)
#define ANNOUNCERS_CHECKPOINT_MAX_GAP_MS   (30 * TIME_SECOND)
#define ANNOUNCERS_FLAVOR_MIN_GAP_MS       (60 * TIME_SECOND)
#define ANNOUNCERS_FLAVOR_MAX_GAP_MS       (90 * TIME_SECOND)
#define ANNOUNCERS_BANTER_FOLLOWUP_MS      (10 * TIME_SECOND)
#define ANNOUNCERS_BUSY_RETRY_MS           (8 * TIME_SECOND)
#define ANNOUNCERS_KILL_CHANCE             (5)
#define ANNOUNCERS_STREAK_KILLS            (5)
#define ANNOUNCERS_LOW_HEALTH_RATIO        (0.15f)
#define ANNOUNCERS_RECOVERY_RATIO          (0.40f)
#define ANNOUNCERS_MAX_DIALOGS             (3)

// lower categories take priority when several reactions are pending
enum AnnouncerCategory
{
  ANNOUNCER_VICTORY,
  ANNOUNCER_DEATH,
  ANNOUNCER_LOW_HEALTH,
  ANNOUNCER_CHECKPOINT,
  ANNOUNCER_STREAK,
  ANNOUNCER_KILL,
  ANNOUNCER_BANTER,
  ANNOUNCER_DEFEAT,
  ANNOUNCER_CATEGORY_COUNT
};

enum AnnouncerCooldown
{
  ANNOUNCER_COOLDOWN_COMBAT,
  ANNOUNCER_COOLDOWN_HEALTH,
  ANNOUNCER_COOLDOWN_CHECKPOINT,
  ANNOUNCER_COOLDOWN_BANTER,
  ANNOUNCER_COOLDOWN_VICTORY,
  ANNOUNCER_COOLDOWN_COUNT
};

struct AnnouncerExchange
{
  u8 Category;
  u8 Count;
  u8 LandstalkerOnly;
  short DialogIds[ANNOUNCERS_MAX_DIALOGS];
  int FollowupDelayMs;
};

// play each exchange in dialog order
const struct AnnouncerExchange announcerExchanges[] = {
  // kills
  { ANNOUNCER_KILL, 1, 0, { DIALOG_ID_DALLAS_OH_THERES_ONE_FOR_THE_HIGHLIGHT_REEL } },
  { ANNOUNCER_KILL, 1, 0, { DIALOG_ID_DALLAS_WHOA_I_WOULDNT_WANT_TO_BE_THE_CLEANING } },
  { ANNOUNCER_KILL, 1, 0, { DIALOG_ID_DALLAS_RATCHET_RUNG_HIS_BELL } },
  { ANNOUNCER_KILL, 1, 0, { DIALOG_ID_DALLAS_WHOA_THIS_ANNOUNCER_IS_IMPRESSED } },
  { ANNOUNCER_KILL, 1, 0, { DIALOG_ID_DALLAS_MAN_LOOK_AT_HIM_GO_YOU_KNOW } },

  // kill streaks
  { ANNOUNCER_STREAK, 3, 0, {
    DIALOG_ID_DALLAS_HO_RATCHET_IS_CUTTING_THEM_DOWN_LIKE,
    DIALOG_ID_JUANITA_ME_TOO_DALLAS_BUT_THIS_ISNT_SOME_PANSY,
    DIALOG_ID_DALLAS_HO_MM_I_LIKE_THE_SOUND_OF_THAT
  } },
  { ANNOUNCER_STREAK, 1, 0, { DIALOG_ID_DALLAS_TEAM_DARKSTAR_IS_IN_RARE_FORM_TONIGHT } },
  { ANNOUNCER_STREAK, 1, 0, { DIALOG_ID_DALLAS_OH_MAN_THESE_GUYS_ARE_HOT_DID_YOU } },
  { ANNOUNCER_STREAK, 1, 0, { DIALOG_ID_DALLAS_YOU_DONT_SELL_THE_STEAK_FOLKS_YOU_SELL } },
  { ANNOUNCER_STREAK, 1, 0, { DIALOG_ID_DALLAS_TEAM_DARKSTAR_IS_UNSTOPPABLE } },
  { ANNOUNCER_STREAK, 1, 0, { DIALOG_ID_DALLAS_AND_THAT_LOMBAX_IS_TERMINATING_WITH_EXTREME_PREJUDICE } },
  { ANNOUNCER_STREAK, 1, 0, { DIALOG_ID_DALLAS_ONE_THING_ABOUT_RATCHET_YOU_GIVE_HIM_ANY } },
  { ANNOUNCER_STREAK, 1, 1, { DIALOG_ID_DALLAS_RATCHET_IS_ON_A_RAMPAGE_WITH_THE_LANDSTALKER } },

  // low health
  { ANNOUNCER_LOW_HEALTH, 1, 0, { DIALOG_ID_DALLAS_UH_OH_RATCHET_IS_LOOKING_WEAK } },
  { ANNOUNCER_LOW_HEALTH, 1, 0, { DIALOG_ID_DALLAS_RATCHET_CAN_TAKE_A_LICKING_BUT_HE_WONT } },
  { ANNOUNCER_LOW_HEALTH, 1, 0, { DIALOG_ID_DALLAS_I_THINK_RATCHET_IS_SLOWING_DOWN_A_LITTLE } },
  { ANNOUNCER_LOW_HEALTH, 1, 0, { DIALOG_ID_DALLAS_LOOKS_LIKE_TEAM_DARKSTAR_IS_GONNA_BE_TEAM } },
  { ANNOUNCER_LOW_HEALTH, 1, 0, { DIALOG_ID_DALLAS_I_HOPE_RATCHET_HAS_A_WILL_BECAUSE_HES } },
  { ANNOUNCER_LOW_HEALTH, 1, 0, { DIALOG_ID_DALLAS_RATCHETS_ABOUT_TO_BITE_THE_BAG_AND_STEP } },
  { ANNOUNCER_LOW_HEALTH, 1, 0, { DIALOG_ID_JUANITA_OH_HES_GOING_TO_DIE_HES_GOING } },
  { ANNOUNCER_LOW_HEALTH, 1, 0, { DIALOG_ID_JUANITA_HES_ALMOST_DEAD_SHOW_HIM_SHOW_HIM } },

  // deaths
  { ANNOUNCER_DEATH, 1, 0, { DIALOG_ID_DALLAS_MAYDAY_MAYDAY_LOMBAX_GOING_DOWN } },
  { ANNOUNCER_DEATH, 1, 0, { DIALOG_ID_DALLAS_DING_DONG_THE_BELLS_ARE_RINGING_IN_RATCHETLAND } },
  { ANNOUNCER_DEATH, 1, 0, { DIALOG_ID_DALLAS_YOU_KNOW_I_BET_AGAINST_RATCHET_AT_10 } },
  { ANNOUNCER_DEATH, 1, 0, { DIALOG_ID_DALLAS_RATCHET_NOW_GOING_OUT_IN_THE_PROVERBIAL_BLAZE } },
  { ANNOUNCER_DEATH, 1, 0, { DIALOG_ID_DALLAS_AND_HES_DOWN_NOW_STAY_TUNED } },
  { ANNOUNCER_DEATH, 1, 0, { DIALOG_ID_JUANITA_HA_HA_HA_HA_TAKE_THAT_LOMBAX } },

  // checkpoints
  { ANNOUNCER_CHECKPOINT, 2, 0, {
    DIALOG_ID_DALLAS_FRANKLY_IM_AMAZED_THE_LITTLE_SUCKER_IS_STILL,
    DIALOG_ID_JUANITA_THE_LOMBAX_DOES_DISPLAY_AN_AMAZING_ABILITY
  } },
  { ANNOUNCER_CHECKPOINT, 2, 0, {
    DIALOG_ID_DALLAS_AMAZING_HOW_HE_CAN_DO_SO_MUCH,
    DIALOG_ID_JUANITA_YOU_SHOULD_BE_TAKING_NOTES_DALLAS
  } },
  { ANNOUNCER_CHECKPOINT, 1, 0, { DIALOG_ID_DALLAS_TEAM_DARKSTAR_IS_MAKING_STEADY_PROGRESS_THIS_IS } },
  { ANNOUNCER_CHECKPOINT, 1, 0, { DIALOG_ID_DALLAS_IM_AMAZED_TEAM_DARKSTAR_SHOULD_HAVE_BEEN_GONE } },
  { ANNOUNCER_CHECKPOINT, 1, 0, { DIALOG_ID_DALLAS_LADIES_AND_GENTLEMEN_THAT_WAS_A_CLOSE_ONE } },

  // idle banter
  { ANNOUNCER_BANTER, 2, 0, {
    DIALOG_ID_DALLAS_PARENTS_WITH_IMPRESSIONABLE_CHILDREN_MAY_WANT_TO_TURN,
    DIALOG_ID_JUANITA_CHILDREN_WITH_IMPRESSIONABLE_PARENTS_MAY_WANT_TO_PRETEND
  }, ANNOUNCERS_BANTER_FOLLOWUP_MS },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_YOU_KNOW_SOMETIMES_I_THINK_I_SHOULD_HAVE } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_REMEMBER_DONT_TRY_ANY_OF_THIS_AT_HOME } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_DONT_FORGET_TO_ORDER_THE_DREADZONE_HOME_GAME } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_WHO_WANTS_TO_BE_AN_EXTERMINATOR_NOT_ME } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_HAVE_YOU_EVER_WONDERED_WHATS_IN_THE_SPECIAL } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_INTERESTING_FACT_FOLKS_DREADZONE_STARTED_OUT_WITH_TWO } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_FOLKS_JUST_A_REMINDER_TOMORROW_IS_KICK_YOUR } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_WILL_THE_PERSON_DRIVING_A_MINT_GREEN_MAN } },
  { ANNOUNCER_BANTER, 2, 0, {
    DIALOG_ID_DALLAS_I_GOTTA_TELL_YOU_JUANITA_I_DONT_THINK,
    DIALOG_ID_DALLAS_ON_SECOND_THOUGHT_THIS_PLACE_WOULDNT_BE_HALF
  }, ANNOUNCERS_BANTER_FOLLOWUP_MS },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_JUANITA_WHATS_THAT_SMELL_ARE_YOU_POURING_ACID } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_THEY_SAY_WAR_IS_HELL_JUANITA_BUT_WHERE } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_THIS_GUY_NEEDS_A_CATCHY_LITTLE_KIND } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_THIS_GUY_IS_GOING_TO_SELL_A_LOT } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_THIS_IS_WHAT_THEY_MEAN_BY_GRATUITOUS_VIOLENCE } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_WHAT_I_WANT_TO_KNOW_IS_HOW_RATCHET } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_IF_RATCHET_WAS_A_TOUGH_COOKIE_WHAT_KIND } },
  { ANNOUNCER_BANTER, 1, 0, { DIALOG_ID_DALLAS_FOLKS_I_HOPE_EVERYBODYS_PEE_PEED_BECAUSE_WERE } },

  // mission complete
  { ANNOUNCER_VICTORY, 1, 0, { DIALOG_ID_JUANITA_OH_WHAT_HE_SURVIVED_HE_MUST_HAVE_CHEATED } },
  { ANNOUNCER_VICTORY, 3, 0, {
    DIALOG_ID_DALLAS_OH_HOHO_HE_DID_IT_PAY_UP_JUANITA,
    DIALOG_ID_JUANITA_DOUBLE_OR_NOTHING,
    DIALOG_ID_DALLAS_OH_THIS_IS_GETTING_INTERESTING
  } },
  { ANNOUNCER_VICTORY, 1, 0, { DIALOG_ID_DALLAS_BECAUSE_ITS_IN_MY_CONTRACT_TO_SAY_CONGRATULATIONS } },
  { ANNOUNCER_VICTORY, 1, 0, { DIALOG_ID_DALLAS_RATCHETS_GOT_THIS_MATCH_ON_ICE_LADIES } },
  { ANNOUNCER_VICTORY, 1, 0, { DIALOG_ID_DALLAS_CONGRATULATIONS } },
  { ANNOUNCER_VICTORY, 1, 0, { DIALOG_ID_JUANITA_OH_WHAT_HE_SURVIVED_HE_MUST_HAVE_CHEATED } },
  { ANNOUNCER_VICTORY, 1, 0, { DIALOG_ID_DALLAS_STAGE_COMPLETED } },
  { ANNOUNCER_VICTORY, 1, 0, { DIALOG_ID_DALLAS_AMAZING_I_DIDNT_KNOW_IT_WAS_POSSIBLE } },
  { ANNOUNCER_VICTORY, 3, 0, {
    DIALOG_ID_DALLAS_WOW_THE_LITTLE_GUY_PULLED_IT_OFF_AGAIN,
    DIALOG_ID_JUANITA_ITS_TOO_BAD_MANY_OF_THE_FANS_IVE,
    DIALOG_ID_DALLAS_AND_TO_HEAR_THE_SOUND_OF_YOUR_SEXY
  } },
  { ANNOUNCER_VICTORY, 2, 0, {
    DIALOG_ID_DALLAS_HE_SURVIVED_SIMPLY_UNBELIEVABLE_ILL_TELL_YOU_JUANITA,
    DIALOG_ID_JUANITA_DONT_FORGET_DALLAS_THE_AVERAGE_LIFE_EXPECTANCY
  } },

  // mission failed
  { ANNOUNCER_DEFEAT, 1, 0, { DIALOG_ID_DALLAS_OH_MISSION_FAILED } },
};

#define ANNOUNCERS_EXCHANGE_COUNT ((int)(sizeof(announcerExchanges) / sizeof(announcerExchanges[0])))

struct AnnouncerReaction
{
  int Pending;
  int Time;
  int PlayerId;
  int Landstalker;
};

struct AnnouncerPlayer
{
  Player* Player;
  int ClientId;
  int AccountId;
  float LastHealth;
  int WasDead;
  int LowHealthEpisode;
  int KillTimes[ANNOUNCERS_STREAK_KILLS];
  int KillHead;
  int KillCount;
};

struct AnnouncerMessage
{
  int HostId;
  int MapLoadTime;
  u32 Sequence;
  int Exchange;
};

typedef char AnnouncerMessageSizeCheck[sizeof(struct AnnouncerMessage) == 16 ? 1 : -1];

struct AnnouncerState
{
  int Initialized;
  int HostId;
  int MapLoadTime;
  int LastMissionStatus;
  int NextAt[ANNOUNCER_COOLDOWN_COUNT];
  int NextHealthAt;
  int NextCheckpointAt;
  int NextFlavorAt;
  int LastTickTime;
  int DialogQuietUntil;
  int LastCombatTime;
  int ActiveExchange;
  int DialogIndex;
  int DialogHandle;
  int WaitingSince;
  int StartingPlayback;
  int QueuedExchange;
  int QueuedAt;
  u32 Sequence;
  u32 VisitedCheckpoints;
  int LastExchange[ANNOUNCER_CATEGORY_COUNT];
  struct AnnouncerReaction Reactions[ANNOUNCER_CATEGORY_COUNT];
  struct AnnouncerPlayer Players[GAME_MAX_PLAYERS];
} announcerState;

//--------------------------------------------------------------------------
int announcersTimeReached(int now, int deadline)
{
  return (s32)((u32)now - (u32)deadline) >= 0;
}

//--------------------------------------------------------------------------
int announcersCooldownForCategory(int category)
{
  switch (category) {
    case ANNOUNCER_KILL:
    case ANNOUNCER_STREAK: return ANNOUNCER_COOLDOWN_COMBAT;
    case ANNOUNCER_LOW_HEALTH:
    case ANNOUNCER_DEATH: return ANNOUNCER_COOLDOWN_HEALTH;
    case ANNOUNCER_CHECKPOINT: return ANNOUNCER_COOLDOWN_CHECKPOINT;
    case ANNOUNCER_BANTER: return ANNOUNCER_COOLDOWN_BANTER;
    default: return ANNOUNCER_COOLDOWN_VICTORY;
  }
}

//--------------------------------------------------------------------------
int announcersAvailable(void)
{
  return announcerState.Initialized && MapConfig.State && MapConfig.ClientsReady
    && isInGame() && !gameHasEnded() && !isOnHubWorld() && !hasPendingWorldHop()
    && (missionIsOpenWorld() || missionIsBossRaid());
}

//--------------------------------------------------------------------------
int announcersEnabled(void)
{
  return MapConfig.State && MapConfig.State->Settings
    && !(MapConfig.State->Settings->Flags & RAIDS_USER_SETTINGS_ANNOUNCER_COMMENTARY_DISABLED);
}

//--------------------------------------------------------------------------
int announcersIsMissionResult(int category)
{
  return category == ANNOUNCER_VICTORY || category == ANNOUNCER_DEFEAT;
}

//--------------------------------------------------------------------------
int announcersPacingReady(int category, int now)
{
  if (announcersIsMissionResult(category)) return 1;
  if (category == ANNOUNCER_DEATH || category == ANNOUNCER_LOW_HEALTH)
    return announcersTimeReached(now, announcerState.NextHealthAt);
  if (category == ANNOUNCER_CHECKPOINT)
    return announcersTimeReached(now, announcerState.NextCheckpointAt);
  return announcersTimeReached(now, announcerState.NextFlavorAt);
}

//--------------------------------------------------------------------------
void announcersDelayCategory(int category)
{
  int cooldown = announcersCooldownForCategory(category);
  announcerState.NextAt[cooldown] = gameGetTime()
    + randRangeInt(ANNOUNCERS_MIN_SILENCE_MS, ANNOUNCERS_MAX_SILENCE_MS);

  // every exchange leaves silence before another category can speak
  int now = gameGetTime();
  announcerState.NextHealthAt = now + ANNOUNCERS_HEALTH_GAP_MS;
  announcerState.NextCheckpointAt = now
    + randRangeInt(ANNOUNCERS_CHECKPOINT_MIN_GAP_MS, ANNOUNCERS_CHECKPOINT_MAX_GAP_MS);
  announcerState.NextFlavorAt = now
    + randRangeInt(ANNOUNCERS_FLAVOR_MIN_GAP_MS, ANNOUNCERS_FLAVOR_MAX_GAP_MS);
}

//--------------------------------------------------------------------------
void announcersFinish(void)
{
  // only played exchanges spend their category's cooldown
  if (announcerState.ActiveExchange >= 0
      && (announcerState.DialogIndex > 0 || announcerState.DialogHandle >= 0)) {
    int category = announcerExchanges[announcerState.ActiveExchange].Category;
    announcersDelayCategory(category);
  }

  // reset playback
  announcerState.ActiveExchange = -1;
  announcerState.DialogHandle = -1;
}

//--------------------------------------------------------------------------
void announcersCancel(void)
{
  // stop only our current stream
  if (announcerState.ActiveExchange >= 0 || announcerState.QueuedExchange >= 0) {
    dialogStop(announcerState.DialogHandle, 0);
    announcersFinish();
    announcerState.QueuedExchange = -1;
  }
}

//--------------------------------------------------------------------------
void announcersBeforeDialog(void)
{
  // give map dialog priority unless this is our own playback call
  if (announcerState.Initialized && !announcerState.StartingPlayback) {
    if (announcersEnabled() && announcerState.ActiveExchange >= 0
        && (announcersIsMissionResult(announcerExchanges[announcerState.ActiveExchange].Category)
          || announcerExchanges[announcerState.ActiveExchange].FollowupDelayMs > 0)) {
      // preserve linked follow-ups and mission results through map dialog
      if (announcerState.DialogHandle >= 0 && !dialogIsPlaying(announcerState.DialogHandle)) {
        ++announcerState.DialogIndex;
        announcerState.WaitingSince = gameGetTime()
          + announcerExchanges[announcerState.ActiveExchange].FollowupDelayMs;
      }
      dialogStop(announcerState.DialogHandle, 0);
      announcerState.DialogHandle = -1;
    } else {
      announcersCancel();
    }
    announcerState.DialogQuietUntil = gameGetTime() + ANNOUNCERS_DIALOG_QUIET_MS;
  }
}

//--------------------------------------------------------------------------
void announcersClearPlayerReactions(int playerId)
{
  int i;
  for (i = 0; i < ANNOUNCER_CATEGORY_COUNT; ++i) {
    if (announcerState.Reactions[i].PlayerId == playerId)
      announcerState.Reactions[i].Pending = 0;
  }
}

//--------------------------------------------------------------------------
struct AnnouncerPlayer* announcersObservePlayer(int playerId)
{
  GameSettings* gs = gameGetSettings();
  Player* player = playerGetFromIndex(playerId);
  struct AnnouncerPlayer* state = &announcerState.Players[playerId];

  // clear disconnected players
  if (!gs || !playerIsValid(player)) {
    announcersClearPlayerReactions(playerId);
    memset(state, 0, sizeof(*state));
    return NULL;
  }

  // reset progress when the player slot changes
  int clientId = (s8)gs->PlayerClients[playerId];
  int accountId = gs->PlayerAccountIds[playerId];
  if (state->Player != player || state->ClientId != clientId || state->AccountId != accountId) {
    announcersClearPlayerReactions(playerId);
    memset(state, 0, sizeof(*state));
    state->Player = player;
    state->ClientId = clientId;
    state->AccountId = accountId;
    state->LastHealth = player->Health;
    state->WasDead = playerIsDead(player);
    state->LowHealthEpisode = player->Health <= player->MaxHealth * ANNOUNCERS_LOW_HEALTH_RATIO;
  }

  return state;
}

//--------------------------------------------------------------------------
int announcersUpdateContext(void)
{
  GameSettings* gs = gameGetSettings();
  if (!gs || !announcersAvailable()) return 0;

  // discard pending reactions when the host or map changes
  int hostId = gameGetHostId();
  if (announcerState.HostId != hostId || announcerState.MapLoadTime != gs->GameLoadStartTime) {
    int initial = announcerState.HostId < 0 || announcerState.MapLoadTime != gs->GameLoadStartTime;
    announcersCancel();
    memset(announcerState.Reactions, 0, sizeof(announcerState.Reactions));
    memset(announcerState.Players, 0, sizeof(announcerState.Players));

    // keep checkpoint history through host migration
    if (announcerState.MapLoadTime != gs->GameLoadStartTime) {
      announcerState.Sequence = 0;
      announcerState.VisitedCheckpoints = 0;
    }

    announcerState.HostId = hostId;
    announcerState.MapLoadTime = gs->GameLoadStartTime;
    announcerState.LastMissionStatus = MapConfig.State->MissionStatus;
    announcerState.LastCombatTime = gameGetTime();
    announcerState.LastTickTime = gameGetTime();
    announcerState.DialogQuietUntil = gameGetTime();
    int i;
    for (i = 0; i < ANNOUNCER_COOLDOWN_COUNT; ++i)
      announcerState.NextAt[i] = gameGetTime() + (initial ? ANNOUNCERS_INITIAL_DELAY_MS
        : randRangeInt(ANNOUNCERS_MIN_SILENCE_MS, ANNOUNCERS_MAX_SILENCE_MS));

    announcerState.NextHealthAt = announcerState.NextCheckpointAt = announcerState.NextFlavorAt
      = gameGetTime() + ANNOUNCERS_INITIAL_DELAY_MS;

    // take fresh player baselines
    for (i = 0; i < GAME_MAX_PLAYERS; ++i)
      announcersObservePlayer(i);
  }

  return 1;
}

//--------------------------------------------------------------------------
void announcersUpdateTiming(void)
{
  int now = gameGetTime();
  int previous = announcerState.LastTickTime;
  u32 elapsed = (u32)now - (u32)previous;
  announcerState.LastTickTime = now;

  // wait for other speech to finish, then leave a quiet period
  int otherDialog = dialogIsBusy() && !dialogIsPlaying(announcerState.DialogHandle);
  if (otherDialog)
    announcerState.DialogQuietUntil = now + ANNOUNCERS_DIALOG_QUIET_MS;

  if (!otherDialog && !shouldCloseMenu()) {
    if (announcersTimeReached(previous, announcerState.DialogQuietUntil)) return;
    if (announcersTimeReached(now, announcerState.DialogQuietUntil))
      elapsed = (u32)announcerState.DialogQuietUntil - (u32)previous;
  }

  // pause shared pacing while speech or menus block commentary
  if (!announcersTimeReached(previous, announcerState.NextHealthAt))
    announcerState.NextHealthAt = (u32)announcerState.NextHealthAt + elapsed;
  if (!announcersTimeReached(previous, announcerState.NextCheckpointAt))
    announcerState.NextCheckpointAt = (u32)announcerState.NextCheckpointAt + elapsed;
  if (!announcersTimeReached(previous, announcerState.NextFlavorAt))
    announcerState.NextFlavorAt = (u32)announcerState.NextFlavorAt + elapsed;

  // pause unexpired cooldowns while speech or menus block commentary
  int i;
  for (i = 0; i < ANNOUNCER_COOLDOWN_COUNT; ++i) {
    if (!announcersTimeReached(previous, announcerState.NextAt[i]))
      announcerState.NextAt[i] = (u32)announcerState.NextAt[i] + elapsed;
  }
}

//--------------------------------------------------------------------------
void announcersQueue(int category, int playerId, int landstalker)
{
  struct AnnouncerReaction* reaction = &announcerState.Reactions[category];
  reaction->Pending = 1;
  reaction->Time = gameGetTime();
  reaction->PlayerId = playerId;
  reaction->Landstalker = landstalker;
}

//--------------------------------------------------------------------------
void announcersOnMobKilled(int playerId, int source)
{
  if (!announcersUpdateContext() || !gameAmIHost() || !missionIsActive()
      || playerId < 0 || playerId >= GAME_MAX_PLAYERS) return;

  struct AnnouncerPlayer* state = announcersObservePlayer(playerId);
  if (!state || playerIsDead(state->Player)) return;

  // record the most recent kills
  int now = gameGetTime();
  announcerState.LastCombatTime = now;
  state->KillTimes[state->KillHead] = now;
  state->KillHead = (state->KillHead + 1) % ANNOUNCERS_STREAK_KILLS;
  if (state->KillCount < ANNOUNCERS_STREAK_KILLS) ++state->KillCount;

  // prefer streak reactions over single kills
  if (state->KillCount == ANNOUNCERS_STREAK_KILLS
      && (u32)now - (u32)state->KillTimes[state->KillHead] <= ANNOUNCERS_COMBAT_WINDOW_MS) {
    announcersQueue(ANNOUNCER_STREAK, playerId, source == MOB_DAMAGE_SOURCE_LANDSTALKER);
    announcerState.Reactions[ANNOUNCER_KILL].Pending = 0;
  } else if (announcerState.ActiveExchange < 0
      && announcersTimeReached(now, announcerState.NextAt[ANNOUNCER_COOLDOWN_COMBAT])
      && !announcerState.Reactions[ANNOUNCER_KILL].Pending && rollChance(1.0f / ANNOUNCERS_KILL_CHANCE)) {
    announcersQueue(ANNOUNCER_KILL, playerId, 0);
  }
}

//--------------------------------------------------------------------------
void announcersOnPlayerDied(Player* player)
{
  if (!announcersUpdateContext() || !gameAmIHost() || !missionIsActive() || !player
      || player->PlayerId < 0 || player->PlayerId >= GAME_MAX_PLAYERS) return;

  int playerId = player->PlayerId;
  struct AnnouncerPlayer* state = announcersObservePlayer(playerId);
  if (!state || state->WasDead) return;

  // replace this hero's pending reactions with a death reaction
  announcersClearPlayerReactions(playerId);
  state->WasDead = 1;
  state->LowHealthEpisode = state->KillCount = 0;
  announcerState.LastCombatTime = gameGetTime();
  announcersQueue(ANNOUNCER_DEATH, playerId, 0);
}

//--------------------------------------------------------------------------
void announcersOnCheckpoint(int index, int initial)
{
  if (!announcerState.Initialized || index < 0 || index >= CHECKPOINT_MAX_CHECKPOINTS) return;

  // remember checkpoints on every client for host migration
  int available = announcersUpdateContext();
  u32 bit = 1u << index;
  int visited = (announcerState.VisitedCheckpoints & bit) != 0;
  announcerState.VisitedCheckpoints |= bit;
  if (available && gameAmIHost() && missionIsActive() && !initial && !visited)
    announcersQueue(ANNOUNCER_CHECKPOINT, -1, 0);
}

//--------------------------------------------------------------------------
void announcersUpdatePlayers(void)
{
  int i;
  int now = gameGetTime();
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    struct AnnouncerPlayer* state = announcersObservePlayer(i);
    if (!state) continue;

    Player* player = state->Player;

    // track recent damage
    if (player->Health < state->LastHealth)
      announcerState.LastCombatTime = now;
    state->LastHealth = player->Health;

    // detect death and revival
    if (playerIsDead(player)) {
      announcersOnPlayerDied(player);
      continue;
    }

    state->WasDead = 0;
    if (player->MaxHealth <= 0) continue;

    // trigger low health once until the hero recovers
    if (player->Health >= player->MaxHealth * ANNOUNCERS_RECOVERY_RATIO) {
      state->LowHealthEpisode = 0;
    } else if (!state->LowHealthEpisode && player->Health <= player->MaxHealth * ANNOUNCERS_LOW_HEALTH_RATIO) {
      state->LowHealthEpisode = 1;
      announcersQueue(ANNOUNCER_LOW_HEALTH, i, 0);
    }
  }
}

//--------------------------------------------------------------------------
int announcersReactionValid(int category)
{
  struct AnnouncerReaction* reaction = &announcerState.Reactions[category];
  if (!reaction->Pending) return 0;
  if (category == ANNOUNCER_VICTORY) return missionIsComplete();
  if (category == ANNOUNCER_DEFEAT) return missionIsFailed();
  if (!missionIsActive()) return 0;

  // expire reactions before they become stale
  u32 age = (u32)gameGetTime() - (u32)reaction->Time;
  if ((category == ANNOUNCER_KILL || category == ANNOUNCER_STREAK) && age > ANNOUNCERS_COMBAT_WINDOW_MS)
    return 0;
  if (category == ANNOUNCER_DEATH && age > ANNOUNCERS_EVENT_LIFETIME_MS)
    return 0;
  if (category == ANNOUNCER_CHECKPOINT && age > ANNOUNCERS_CHECKPOINT_LIFETIME_MS)
    return 0;
  if (category == ANNOUNCER_BANTER
      && (u32)gameGetTime() - (u32)announcerState.LastCombatTime < ANNOUNCERS_COMBAT_WINDOW_MS)
    return 0;

  // check the hero still matches the reaction
  if (reaction->PlayerId >= 0) {
    Player* player = playerGetFromIndex(reaction->PlayerId);
    if (!playerIsValid(player)) return 0;
    if (category == ANNOUNCER_DEATH) return playerIsDead(player);
    if (playerIsDead(player)) return 0;
    if (category == ANNOUNCER_LOW_HEALTH)
      return player->MaxHealth > 0 && player->Health < player->MaxHealth * ANNOUNCERS_RECOVERY_RATIO;
  }

  return 1;
}

//--------------------------------------------------------------------------
int announcersSelectExchange(int category, int landstalker)
{
  // collect eligible exchanges without repeating the previous one
  int candidates[ANNOUNCERS_EXCHANGE_COUNT];
  int count = 0;
  int fallback = -1;
  int i;
  for (i = 0; i < ANNOUNCERS_EXCHANGE_COUNT; ++i) {
    const struct AnnouncerExchange* exchange = &announcerExchanges[i];
    if (exchange->Category != category || (exchange->LandstalkerOnly && !landstalker)) continue;
    fallback = i;
    if (i != announcerState.LastExchange[category]) candidates[count++] = i;
  }

  return count ? candidates[rand(count)] : fallback;
}

//--------------------------------------------------------------------------
void announcersBeginExchange(int exchange)
{
  if (!announcersEnabled()) return;

  announcerState.ActiveExchange = exchange;
  announcerState.DialogIndex = 0;
  announcerState.DialogHandle = -1;
  announcerState.WaitingSince = gameGetTime();
}

//--------------------------------------------------------------------------
void announcersAcceptExchange(int exchange)
{
  // apply the local setting to host and remote exchanges alike
  if (!announcersEnabled()) {
    announcersCancel();
    return;
  }

  // mission results replace incidental commentary immediately
  if (announcersIsMissionResult(announcerExchanges[exchange].Category))
    announcersCancel();

  if (announcerState.ActiveExchange < 0) {
    announcersBeginExchange(exchange);
  } else {
    // finish the current exchange before a higher priority reaction
    int queued = announcerState.QueuedExchange;
    if (queued < 0 || announcerExchanges[exchange].Category <= announcerExchanges[queued].Category) {
      announcerState.QueuedExchange = exchange;
      announcerState.QueuedAt = gameGetTime();
    }
  }
}

//--------------------------------------------------------------------------
int announcersOnExchangeRemote(void* connection, void* data)
{
  // read exchange
  struct AnnouncerMessage msg;
  memcpy(&msg, data, sizeof(msg));

  // validate host, map, and exchange
  GameSettings* gs = gameGetSettings();
  if (!gs || !announcersAvailable() || gameAmIHost()
      || msg.HostId != gameGetHostId() || msg.MapLoadTime != gs->GameLoadStartTime
      || msg.Exchange < 0 || msg.Exchange >= ANNOUNCERS_EXCHANGE_COUNT)
    return sizeof(msg);

  // ignore duplicate and older messages
  if (!announcersUpdateContext() || (s32)(msg.Sequence - announcerState.Sequence) <= 0)
    return sizeof(msg);

  // discard late incidental commentary after the mission ends
  announcerState.Sequence = msg.Sequence;
  if ((missionIsComplete() || missionIsFailed())
      && !announcersIsMissionResult(announcerExchanges[msg.Exchange].Category))
    return sizeof(msg);

  // apply the host's selection
  announcerState.LastExchange[announcerExchanges[msg.Exchange].Category] = msg.Exchange;
  announcersAcceptExchange(msg.Exchange);
  return sizeof(msg);
}

//--------------------------------------------------------------------------
void announcersPlaybackTick(void)
{
  // muting commentary stops only our stream and discards the rest of the exchange
  if (!announcersEnabled()) {
    announcersCancel();
    return;
  }

  int now = gameGetTime();

  // resume a queued exchange while it is still relevant
  if (announcerState.ActiveExchange < 0 && announcerState.QueuedExchange >= 0) {
    int exchange = announcerState.QueuedExchange;
    announcerState.QueuedExchange = -1;
    if ((u32)now - (u32)announcerState.QueuedAt <= ANNOUNCERS_BUSY_RETRY_MS
        && (missionIsActive() || announcersIsMissionResult(announcerExchanges[exchange].Category)))
      announcersBeginExchange(exchange);
  }
  if (announcerState.ActiveExchange < 0) return;

  // wait for the current clip to finish
  const struct AnnouncerExchange* exchange = &announcerExchanges[announcerState.ActiveExchange];
  if (announcerState.DialogHandle != -1) {
    if (dialogIsPlaying(announcerState.DialogHandle)) return;

    announcerState.DialogHandle = -1;
    ++announcerState.DialogIndex;
    announcerState.WaitingSince = now + exchange->FollowupDelayMs;
  }

  // finish after the last clip or a busy timeout
  if (announcerState.DialogIndex >= exchange->Count) {
    announcersFinish();
    return;
  }
  // intentional pauses do not spend the busy retry window
  if (!announcersTimeReached(now, announcerState.WaitingSince)) return;
  if (!announcersIsMissionResult(exchange->Category) && exchange->FollowupDelayMs == 0
      && (u32)now - (u32)announcerState.WaitingSince > ANNOUNCERS_BUSY_RETRY_MS) {
    announcersFinish();
    return;
  }

  // wait for map dialog and menus
  if (shouldCloseMenu() || dialogIsBusy() || !announcersTimeReached(now, announcerState.DialogQuietUntil)) return;

  // play the next clip without cancelling our exchange
  announcerState.StartingPlayback = 1;
  int played = playDialog(exchange->DialogIds[announcerState.DialogIndex], 1);
  announcerState.StartingPlayback = 0;
  if (played)
    announcerState.DialogHandle = dialogGetPlaybackHandle();
}

//--------------------------------------------------------------------------
void announcersSchedule(void)
{
  int now = gameGetTime();
  int selected = -1;
  int i;
  int banterReady = announcersTimeReached(now, announcerState.NextAt[ANNOUNCER_COOLDOWN_BANTER]);

  // expire old reactions and select by priority
  for (i = 0; i < ANNOUNCER_CATEGORY_COUNT; ++i) {
    struct AnnouncerReaction* reaction = &announcerState.Reactions[i];
    if (!announcersReactionValid(i)) {
      reaction->Pending = 0;
      continue;
    }
    int cooldown = announcersCooldownForCategory(i);
    int ready = announcersTimeReached(now, announcerState.NextAt[cooldown]);
    if (selected < 0 && (ready || announcersIsMissionResult(i)) && announcersPacingReady(i, now))
      selected = i;
  }

  if (announcerState.ActiveExchange >= 0 || shouldCloseMenu() || dialogIsBusy()
      || !announcersTimeReached(now, announcerState.DialogQuietUntil)) return;

  // fill quiet stretches with banter
  if (selected < 0 && banterReady && announcersPacingReady(ANNOUNCER_BANTER, now) && missionIsActive()
      && (u32)now - (u32)announcerState.LastCombatTime >= ANNOUNCERS_COMBAT_WINDOW_MS) {
    announcersQueue(ANNOUNCER_BANTER, -1, 0);
    selected = ANNOUNCER_BANTER;
  }
  if (selected < 0) return;

  // select an exchange once it can reach the party
  void* connection = netGetDmeServerConnection();
  if (!connection && MapConfig.State->ActivePlayerCount > 1) return;

  int exchange = announcersSelectExchange(selected, announcerState.Reactions[selected].Landstalker);
  if (exchange < 0) return;

  // sync playback
  struct AnnouncerMessage msg = {
    .HostId = announcerState.HostId,
    .MapLoadTime = announcerState.MapLoadTime,
    .Sequence = ++announcerState.Sequence,
    .Exchange = exchange
  };
  if (connection)
    netBroadcastCustomAppMessage(NET_DELIVERY_CRITICAL | NET_ORDER_CRITICAL, connection,
      CUSTOM_MSG_ANNOUNCER_EXCHANGE, sizeof(msg), &msg);

  announcerState.Reactions[selected].Pending = 0;
  announcerState.LastExchange[selected] = exchange;
  if (announcersEnabled())
    announcersAcceptExchange(exchange);
  else
    // a muted host still schedules commentary for the party
    announcersDelayCategory(selected);
}

//--------------------------------------------------------------------------
void announcersTick(void)
{
  // stop during loading or outside missions
  if (!announcersUpdateContext()) {
    announcersCancel();
    memset(announcerState.Reactions, 0, sizeof(announcerState.Reactions));
    return;
  }

  announcersUpdateTiming();

  // track hero events and mission completion
  if (gameAmIHost()) {
    if (missionIsActive()) announcersUpdatePlayers();

    if (MapConfig.State->MissionStatus != announcerState.LastMissionStatus) {
      memset(announcerState.Reactions, 0, sizeof(announcerState.Reactions));
      if (missionIsComplete() || missionIsFailed()) announcersCancel();
      if (missionIsComplete()) announcersQueue(ANNOUNCER_VICTORY, -1, 0);
      if (missionIsFailed()) announcersQueue(ANNOUNCER_DEFEAT, -1, 0);
      announcerState.LastMissionStatus = MapConfig.State->MissionStatus;
    }
  }

  // advance playback before selecting another exchange
  announcersPlaybackTick();
  if (gameAmIHost()) {
    announcersSchedule();

    // start the selected exchange in the same tick on the host
    if (announcerState.ActiveExchange >= 0 && announcerState.DialogHandle == -1)
      announcersPlaybackTick();
  }
}

//--------------------------------------------------------------------------
void announcersInit(void)
{
  // clear state
  GameSettings* gs = gameGetSettings();
  memset(&announcerState, 0, sizeof(announcerState));
  announcerState.HostId = -1;
  announcerState.MapLoadTime = gs ? gs->GameLoadStartTime : -1;
  announcerState.ActiveExchange = announcerState.QueuedExchange = announcerState.DialogHandle = -1;

  int i;
  for (i = 0; i < ANNOUNCER_CATEGORY_COUNT; ++i)
    announcerState.LastExchange[i] = -1;

  // register network handler
  announcerState.Initialized = 1;
  netInstallCustomMsgHandler(CUSTOM_MSG_ANNOUNCER_EXCHANGE, &announcersOnExchangeRemote);
}

//--------------------------------------------------------------------------
void announcersCleanup(void)
{
  netUninstallCustomMsgHandler(CUSTOM_MSG_ANNOUNCER_EXCHANGE, &announcersOnExchangeRemote);
  dialogStop(announcerState.DialogHandle, 0);
}
