/***************************************************
 * FILENAME :    shield.c
 *
 * DESCRIPTION :
 *      Personal shield capacity, damage hooks and electrical feedback.
 */

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <float.h>
#include <tamtypes.h>

#include <libdl/camera.h>
#include <libdl/game.h>
#include <libdl/gamesettings.h>
#include <libdl/graphics.h>
#include <libdl/math.h>
#include <libdl/math3d.h>
#include <libdl/moby.h>
#include <libdl/net.h>
#include <libdl/player.h>
#include <libdl/sound.h>
#include <libdl/string.h>
#include <libdl/time.h>
#include <libdl/utils.h>

#include "bank/bank.h"
#include "common.h"
#include "game.h"
#include "mobys/skillfield.h"
#include "classes/internal.h"
#include "classes/skills.h"
#include "utils.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define SKILLS_SHIELD_RECOVERY_MS           (6 * TIME_SECOND)
#define SKILLS_SHIELD_REFILL_MS             (10 * TIME_SECOND)
#define SKILLS_SHIELD_COLOR                 (0x80000000 | SKILLFIELD_SHIELD_COLOR)

#define SKILLS_SHIELD_FX_REFRESH_MS         (TIME_SECOND)
#define SKILLS_SHIELD_FX_TIMEOUT_MS         (3 * TIME_SECOND)
#define SKILLS_SHIELD_FX_HIT_SYNC_MS        (TIME_SECOND / 4)
#define SKILLS_SHIELD_FX_EVENT_MAX_AGE_MS   (TIME_SECOND / 4)
#define SKILLS_SHIELD_FX_HIT_MS             (TIME_SECOND)
#define SKILLS_SHIELD_FX_RECHARGE_MS        (TIME_SECOND / 2)
#define SKILLS_SHIELD_FX_HIT_SOUND_MS       (120)

#define SKILLS_SHIELD_FX_ARC_STEP_MS        (TIME_SECOND / 10)
#define SKILLS_SHIELD_FX_ARC_COUNT          (2)
#define SKILLS_SHIELD_FX_ARC_SEGMENTS       (4)
// each segment draws a glow and a core; this caps all players at 80 quads per frame
#define SKILLS_SHIELD_FX_SEGMENT_BUDGET     (40)
#define SKILLS_SHIELD_FX_MIN_LENGTH_SQR     (0.000001f)
#define SKILLS_SHIELD_FX_TORSO_LENGTH       (0.6f)
#define SKILLS_SHIELD_FX_SUBSKELETON_OFFSET (0x1C)
#define SKILLS_SHIELD_FX_CORE_WIDTH         (0.012f)
#define SKILLS_SHIELD_FX_GLOW_WIDTH         (0.045f)
#define SKILLS_SHIELD_FX_DRAW_DISTANCE_SQR  (40.0f * 40.0f)
#define SKILLS_SHIELD_FX_HEIGHT             (1.0f)
#define SKILLS_SHIELD_FX_BREAK_SIZE         (2.0f)

#define SKILLS_SHIELD_FX_SOUND_BANK         (3)
#define SKILLS_SHIELD_FX_HIT_SOUND          (38)
#define SKILLS_SHIELD_FX_RECHARGE_SOUND     (39)
#define SKILLS_SHIELD_FX_SOUND_RANGE        (25)
#define SKILLS_SHIELD_FX_MIN_VOLUME         (100)
#define SKILLS_SHIELD_FX_MAX_VOLUME         (2000)

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
enum SkillsShieldFxFlags
{
  SKILLS_SHIELD_FX_ACTIVE = (1 << 0),
  SKILLS_SHIELD_FX_CHARGING = (1 << 1),
  SKILLS_SHIELD_FX_ALL = SKILLS_SHIELD_FX_ACTIVE | SKILLS_SHIELD_FX_CHARGING,
};

enum SkillsShieldFxEvent
{
  SKILLS_SHIELD_FX_NONE,
  SKILLS_SHIELD_FX_HIT,
  SKILLS_SHIELD_FX_BREAK,
  SKILLS_SHIELD_FX_RECHARGE,
  SKILLS_SHIELD_FX_EVENT_COUNT,
};

enum SkillsShieldFxJoint
{
  SKILLS_SHIELD_FX_HIPS,
  SKILLS_SHIELD_FX_WAIST,
  SKILLS_SHIELD_FX_NECK,
  SKILLS_SHIELD_FX_HEAD,
  SKILLS_SHIELD_FX_LEFT_SHOULDER,
  SKILLS_SHIELD_FX_LEFT_ELBOW,
  SKILLS_SHIELD_FX_LEFT_HAND,
  SKILLS_SHIELD_FX_RIGHT_SHOULDER,
  SKILLS_SHIELD_FX_RIGHT_ELBOW,
  SKILLS_SHIELD_FX_RIGHT_WRIST,
  SKILLS_SHIELD_FX_RIGHT_HAND,
  SKILLS_SHIELD_FX_LEFT_THIGH,
  SKILLS_SHIELD_FX_LEFT_KNEE,
  SKILLS_SHIELD_FX_LEFT_FOOT,
  SKILLS_SHIELD_FX_RIGHT_THIGH,
  SKILLS_SHIELD_FX_RIGHT_KNEE,
  SKILLS_SHIELD_FX_RIGHT_FOOT,
  SKILLS_SHIELD_FX_JOINT_COUNT,
};

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
// only the owner tracks capacity; partial recharge is immediately usable
struct SkillsShieldState
{
  Player* Player;
  int ClassType;
  int LastUpdateTime;
  int LastHitTime;
  float Capacity;
  float Maximum;
  u8 HasHit;
};

// cosmetic snapshots never control damage or capacity on another client
struct SkillsShieldFxMessage
{
  int ClientId;
  int AccountId;
  int MapLoadTime;
  int Time;
  u32 Sequence;
  u8 PlayerId;
  u8 ClassType;
  u8 Flags;
  u8 Event;
};

struct SkillsShieldFxState
{
  Player* Player;
  int AccountId;
  int ClassType;
  int HitTime;
  int RechargeTime;
  int LastHitSoundTime;
  int LastHitSendTime;
  int LastSendTime;
  int LastReceiveTime;
  u32 Sequence;
  short HitSoundHandle;
  short RechargeSoundHandle;
  u8 Flags;
  u8 LastSentFlags;
  u8 HasSequence;
  u8 HasSent;
  u8 HasHit;
  u8 HasRecharge;
  u8 HasHitSound;
  u8 HasHitSent;
};

struct SkillsShieldFxBody
{
  VECTOR Joints[SKILLS_SHIELD_FX_JOINT_COUNT];
  float Scale;
  u32 ValidMask;
};

struct SkillsShieldFxBone
{
  float Radius;
  u8 From;
  u8 To;
};

//--------------------------------------------------------------------------
// layout checks
//--------------------------------------------------------------------------
typedef char SkillsShieldFxMessageSizeCheck[sizeof(struct SkillsShieldFxMessage) == 24 ? 1 : -1];

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
struct SkillsShieldState skillsShieldStates[GAME_MAX_PLAYERS];
struct SkillsShieldFxState skillsShieldFxStates[GAME_MAX_PLAYERS];
u32 skillsShieldFxSequence;

//--------------------------------------------------------------------------
// hero joint bounds
//--------------------------------------------------------------------------
// native hero subskeleton slots; these map to each skin's animated model joints
static const u8 skillsShieldFxJointSlots[SKILLS_SHIELD_FX_JOINT_COUNT] = {
  [SKILLS_SHIELD_FX_HIPS] = 10,
  [SKILLS_SHIELD_FX_WAIST] = 20,
  [SKILLS_SHIELD_FX_NECK] = 4,
  [SKILLS_SHIELD_FX_HEAD] = 17,
  [SKILLS_SHIELD_FX_LEFT_SHOULDER] = 13,
  [SKILLS_SHIELD_FX_LEFT_ELBOW] = 19,
  [SKILLS_SHIELD_FX_LEFT_HAND] = 14,
  [SKILLS_SHIELD_FX_RIGHT_SHOULDER] = 12,
  [SKILLS_SHIELD_FX_RIGHT_ELBOW] = 6,
  [SKILLS_SHIELD_FX_RIGHT_WRIST] = 0,
  [SKILLS_SHIELD_FX_RIGHT_HAND] = 18,
  [SKILLS_SHIELD_FX_LEFT_THIGH] = 7,
  [SKILLS_SHIELD_FX_LEFT_KNEE] = 2,
  [SKILLS_SHIELD_FX_LEFT_FOOT] = 15,
  [SKILLS_SHIELD_FX_RIGHT_THIGH] = 8,
  [SKILLS_SHIELD_FX_RIGHT_KNEE] = 3,
  [SKILLS_SHIELD_FX_RIGHT_FOOT] = 16,
};

static const struct SkillsShieldFxBone skillsShieldFxBones[SKILLS_SHIELD_FX_JOINT_COUNT] = {
  [SKILLS_SHIELD_FX_WAIST] = {
    .Radius = 0.15f,
    .From = SKILLS_SHIELD_FX_HIPS,
    .To = SKILLS_SHIELD_FX_WAIST,
  },
  [SKILLS_SHIELD_FX_NECK] = {
    .Radius = 0.17f,
    .From = SKILLS_SHIELD_FX_WAIST,
    .To = SKILLS_SHIELD_FX_NECK,
  },
  [SKILLS_SHIELD_FX_HEAD] = {
    .Radius = 0.13f,
    .From = SKILLS_SHIELD_FX_NECK,
    .To = SKILLS_SHIELD_FX_HEAD,
  },
  [SKILLS_SHIELD_FX_LEFT_SHOULDER] = {
    .Radius = 0.09f,
    .From = SKILLS_SHIELD_FX_NECK,
    .To = SKILLS_SHIELD_FX_LEFT_SHOULDER,
  },
  [SKILLS_SHIELD_FX_LEFT_ELBOW] = {
    .Radius = 0.075f,
    .From = SKILLS_SHIELD_FX_LEFT_SHOULDER,
    .To = SKILLS_SHIELD_FX_LEFT_ELBOW,
  },
  [SKILLS_SHIELD_FX_LEFT_HAND] = {
    .Radius = 0.055f,
    .From = SKILLS_SHIELD_FX_LEFT_ELBOW,
    .To = SKILLS_SHIELD_FX_LEFT_HAND,
  },
  [SKILLS_SHIELD_FX_RIGHT_SHOULDER] = {
    .Radius = 0.09f,
    .From = SKILLS_SHIELD_FX_NECK,
    .To = SKILLS_SHIELD_FX_RIGHT_SHOULDER,
  },
  [SKILLS_SHIELD_FX_RIGHT_ELBOW] = {
    .Radius = 0.075f,
    .From = SKILLS_SHIELD_FX_RIGHT_SHOULDER,
    .To = SKILLS_SHIELD_FX_RIGHT_ELBOW,
  },
  [SKILLS_SHIELD_FX_RIGHT_WRIST] = {
    .Radius = 0.06f,
    .From = SKILLS_SHIELD_FX_RIGHT_ELBOW,
    .To = SKILLS_SHIELD_FX_RIGHT_WRIST,
  },
  [SKILLS_SHIELD_FX_RIGHT_HAND] = {
    .Radius = 0.05f,
    .From = SKILLS_SHIELD_FX_RIGHT_WRIST,
    .To = SKILLS_SHIELD_FX_RIGHT_HAND,
  },
  [SKILLS_SHIELD_FX_LEFT_THIGH] = {
    .Radius = 0.11f,
    .From = SKILLS_SHIELD_FX_HIPS,
    .To = SKILLS_SHIELD_FX_LEFT_THIGH,
  },
  [SKILLS_SHIELD_FX_LEFT_KNEE] = {
    .Radius = 0.09f,
    .From = SKILLS_SHIELD_FX_LEFT_THIGH,
    .To = SKILLS_SHIELD_FX_LEFT_KNEE,
  },
  [SKILLS_SHIELD_FX_LEFT_FOOT] = {
    .Radius = 0.07f,
    .From = SKILLS_SHIELD_FX_LEFT_KNEE,
    .To = SKILLS_SHIELD_FX_LEFT_FOOT,
  },
  [SKILLS_SHIELD_FX_RIGHT_THIGH] = {
    .Radius = 0.11f,
    .From = SKILLS_SHIELD_FX_HIPS,
    .To = SKILLS_SHIELD_FX_RIGHT_THIGH,
  },
  [SKILLS_SHIELD_FX_RIGHT_KNEE] = {
    .Radius = 0.09f,
    .From = SKILLS_SHIELD_FX_RIGHT_THIGH,
    .To = SKILLS_SHIELD_FX_RIGHT_KNEE,
  },
  [SKILLS_SHIELD_FX_RIGHT_FOOT] = {
    .Radius = 0.07f,
    .From = SKILLS_SHIELD_FX_RIGHT_KNEE,
    .To = SKILLS_SHIELD_FX_RIGHT_FOOT,
  },
};

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
void skillsShieldFxEvent(Player* player, enum SkillsShieldFxEvent event);

//--------------------------------------------------------------------------
// capacity and recharge
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
float skillsGetShieldRecoveryMs(Player* player)
{
  return maxf(TIME_SECOND, SKILLS_SHIELD_RECOVERY_MS
    - TIME_SECOND * skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_SHIELD_RECOVERY));
}

//--------------------------------------------------------------------------
struct SkillsShieldState* skillsUpdateShield(Player* player)
{
  if (!skillsPlayerIsReady(player)) return NULL;
  if (!player->IsLocal) return NULL;
  if (playerIsDead(player)) return NULL;
  if (player->Health <= 0) return NULL;

  struct SkillsShieldState* state = &skillsShieldStates[player->PlayerId];
  float maximum = player->MaxHealth
    * skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_ENERGY_SHIELD) / 100.0f;
  if (!(maximum > 0 && maximum <= FLT_MAX)) {
    memset(state, 0, sizeof(*state));
    return NULL;
  }

  int now = gameGetTime();
  int classType = bankGetPlayerEquippedClass(player->PlayerId)->ClassType;
  if (state->Player != player || state->ClassType != classType) {
    memset(state, 0, sizeof(*state));
    state->Player = player;
    state->ClassType = classType;
    state->Capacity = maximum;
    state->LastUpdateTime = now;
  }

  state->Maximum = maximum;
  state->Capacity = minf(state->Capacity, maximum);

  // only credit time after the delay, including a frame that crosses its end
  float elapsed = maxf(0, (int)((u32)now - (u32)state->LastUpdateTime));
  if (state->HasHit) {
    float sinceHit = (int)((u32)now - (u32)state->LastHitTime);
    elapsed = minf(elapsed, maxf(0, sinceHit - skillsGetShieldRecoveryMs(player)));
  }

  float rate = 1.0f + skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_SHIELD_RECHARGE) / 100.0f;
  state->Capacity = minf(maximum, state->Capacity + maximum * rate * elapsed / SKILLS_SHIELD_REFILL_MS);
  state->LastUpdateTime = now;
  return state;
}

//--------------------------------------------------------------------------
void skillsRechargeShield(Player* player, float fraction)
{
  if (!(fraction > 0 && fraction <= FLT_MAX)) return;

  struct SkillsShieldState* state = skillsUpdateShield(player);
  if (!state) return;

  // field pulses bypass the passive delay without restarting it
  // any restored capacity can absorb the next hit
  int wasEmpty = state->Capacity <= 0;
  state->Capacity = minf(state->Maximum, state->Capacity + state->Maximum * minf(1, fraction));
  if (wasEmpty && state->Capacity > 0)
    skillsShieldFxEvent(player, SKILLS_SHIELD_FX_RECHARGE);
}

//--------------------------------------------------------------------------
// damage interception
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
float skillsGetShieldHitDamage(float damage)
{
  // match native multiplayer DecHitPoints scaling and its one-hp minimum
  int rulesIndex = *(int*)0x0021DF64;
  float factor = *(float*)(0x0039788C + rulesIndex * 0x24);
  return maxf(1, floorf(damage * factor + 0.5f));
}

//--------------------------------------------------------------------------
int skillsShieldOnDamage(Player* player, float damage)
{
  if (!player) return 0;
  if (!player->IsLocal) return 0;
  if (playerIsDead(player)) return 0;
  if (player->Health <= 0) return 0;
  if (player->timers.noDeathTimer) return 0;
  if (!(damage > 0 && damage <= FLT_MAX)) return 0;

  struct SkillsShieldState* state = skillsUpdateShield(player);
  if (!state) return 0;

  // hits restart the passive delay even when there is no capacity left
  state->LastHitTime = gameGetTime();
  state->HasHit = 1;
  if (state->Capacity <= 0) return 0;

  // the hit that breaks the shield cannot spill into hp
  state->Capacity = maxf(0, state->Capacity - skillsGetShieldHitDamage(damage));
  skillsShieldFxEvent(player, state->Capacity > 0 ? SKILLS_SHIELD_FX_HIT : SKILLS_SHIELD_FX_BREAK);
  return 1;
}

//--------------------------------------------------------------------------
void skillsOnPlayerDecHealth(Player* player, float damage)
{
  if (skillsShieldOnDamage(player, damage)) return;

  playerDecHealth(player, damage);
}

//--------------------------------------------------------------------------
// shield hud
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillsShieldRegisterHud(Player* player)
{
  struct SkillsShieldState* state = skillsUpdateShield(player);
  if (!state) return;

  // an empty shield shows the delay; any restored capacity shows charge instead
  float wait = 0;
  if (state->HasHit && state->Capacity <= 0) {
    float delay = skillsGetShieldRecoveryMs(player);
    wait = clamp(1 - (int)((u32)gameGetTime() - (u32)state->LastHitTime)
      / delay, 0, 1);
  }
  // preserve the sprite palette; ps2 texture modulation is neutral at 0x80
  skillsRegisterProgressCooldown(RAIDS_CLASS_SKILL_ENERGY_SHIELD, skillsEnergyShieldIconTexId,
    0x80808080, SKILLS_SHIELD_COLOR, wait, state->Capacity / state->Maximum);
}

//--------------------------------------------------------------------------
// shield feedback
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillsShieldFxStopSounds(struct SkillsShieldFxState* state)
{
  if (!state->Player) return;

  if (state->HitSoundHandle != -1)
    soundKillByHandle(state->HitSoundHandle);
  if (state->RechargeSoundHandle != -1)
    soundKillByHandle(state->RechargeSoundHandle);
  state->HitSoundHandle = -1;
  state->RechargeSoundHandle = -1;
}

//--------------------------------------------------------------------------
struct SkillsShieldFxState* skillsShieldFxSync(Player* player)
{
  if (!skillsPlayerIsReady(player)) return NULL;

  GameSettings* gs = gameGetSettings();
  if (!gs) return NULL;

  struct SkillsShieldFxState* state = &skillsShieldFxStates[player->PlayerId];
  int accountId = gs->PlayerAccountIds[player->PlayerId];
  int classType = bankGetPlayerEquippedClass(player->PlayerId)->ClassType;
  if (state->Player != player || state->AccountId != accountId || state->ClassType != classType) {
    // stop channels before clearing handles for a new occupant or class
    skillsShieldFxStopSounds(state);
    memset(state, 0, sizeof(*state));
    state->Player = player;
    state->AccountId = accountId;
    state->ClassType = classType;
    state->HitSoundHandle = -1;
    state->RechargeSoundHandle = -1;
  }
  return state;
}

//--------------------------------------------------------------------------
u8 skillsShieldFxGetFlags(Player* player)
{
  struct SkillsShieldState* state = &skillsShieldStates[player->PlayerId];
  if (state->Player != player || state->Capacity <= 0) return 0;
  if (playerIsDead(player) || player->Health <= 0) return 0;

  u8 flags = SKILLS_SHIELD_FX_ACTIVE;
  int sinceHit = (int)((u32)gameGetTime() - (u32)state->LastHitTime);
  if (state->Capacity < state->Maximum
      && (!state->HasHit || sinceHit > skillsGetShieldRecoveryMs(player)))
    flags |= SKILLS_SHIELD_FX_CHARGING;
  return flags;
}

//--------------------------------------------------------------------------
void skillsShieldFxBreak(Player* player)
{
  VECTOR position;
  VECTOR velocity = {0, 0, 0, 0};
  vector_copy(position, player->PlayerPosition);
  position[2] += SKILLS_SHIELD_FX_HEIGHT;

  // shell, sparks and rings only; no camera shake, screen flash, damage or knockback
  Moby* burst = mobySpawnExplosion(vector_read(position),
    0, 0, 0, 0, 0, 12, 0, 0, 1, 0, 0, 1, 1, 0, NULL,
    SKILLS_SHIELD_COLOR, SKILLS_SHIELD_COLOR, 0, 0, 0, 0, 0,
    SKILLS_SHIELD_COLOR, SKILLS_SHIELD_COLOR, 0, NULL, NULL, vector_read(velocity),
    SKILLS_SHIELD_FX_BREAK_SIZE / 2.5f, 0, 0, 0);
  if (burst)
    mobyPlaySoundByClass(0, 0, burst, MOBY_ID_ARBITER_ROCKET0);
}

//--------------------------------------------------------------------------
SoundDef* skillsShieldFxGetSound(enum SkillsShieldFxEvent event)
{
  // soundPlay retains these pointers and reads them on later audio updates
  static SoundDef sounds[SKILLS_SHIELD_FX_EVENT_COUNT] = {
    [SKILLS_SHIELD_FX_HIT] = {
      .MinRange = 0,
      .MaxRange = SKILLS_SHIELD_FX_SOUND_RANGE,
      .MinVolume = SKILLS_SHIELD_FX_MIN_VOLUME,
      .MaxVolume = SKILLS_SHIELD_FX_MAX_VOLUME,
      .MinPitch = 0,
      .MaxPitch = 0,
      .Loop = 0,
      .Flags = 0x10,
      .Index = SKILLS_SHIELD_FX_HIT_SOUND,
      .BankIndex = SKILLS_SHIELD_FX_SOUND_BANK,
    },
    [SKILLS_SHIELD_FX_RECHARGE] = {
      .MinRange = 0,
      .MaxRange = SKILLS_SHIELD_FX_SOUND_RANGE,
      .MinVolume = SKILLS_SHIELD_FX_MIN_VOLUME,
      .MaxVolume = SKILLS_SHIELD_FX_MAX_VOLUME,
      .MinPitch = 0,
      .MaxPitch = 0,
      .Loop = 0,
      .Flags = 0x10,
      .Index = SKILLS_SHIELD_FX_RECHARGE_SOUND,
      .BankIndex = SKILLS_SHIELD_FX_SOUND_BANK,
    },
  };
  if (event != SKILLS_SHIELD_FX_HIT && event != SKILLS_SHIELD_FX_RECHARGE) return NULL;

  return &sounds[event];
}

//--------------------------------------------------------------------------
void skillsShieldFxApply(Player* player, struct SkillsShieldFxState* state, enum SkillsShieldFxEvent event)
{
  if (event == SKILLS_SHIELD_FX_NONE) return;

  int now = gameGetTime();
  if (event == SKILLS_SHIELD_FX_RECHARGE) {
    state->RechargeTime = now;
    state->HasRecharge = 1;
  } else {
    state->HitTime = now;
    state->HasHit = 1;
  }
  if (!player->PlayerMoby) return;

  if (event == SKILLS_SHIELD_FX_BREAK) {
    skillsShieldFxBreak(player);
    return;
  }
  if (event == SKILLS_SHIELD_FX_HIT && state->HasHitSound
      && (u32)now - (u32)state->LastHitSoundTime < SKILLS_SHIELD_FX_HIT_SOUND_MS)
    return;

  SoundDef* sound = skillsShieldFxGetSound(event);
  if (!sound) return;

  short* handle = event == SKILLS_SHIELD_FX_HIT
    ? &state->HitSoundHandle : &state->RechargeSoundHandle;
  if (*handle != -1)
    soundKillByHandle(*handle);
  *handle = -1;
  short channel = soundPlay(sound, 0, player->PlayerMoby, NULL, 0x400);
  if (channel < 0) return;

  // handles prevent cleanup from killing a channel reused by another sound
  *handle = soundCreateHandle(channel);
  if (event == SKILLS_SHIELD_FX_HIT) {
    state->LastHitSoundTime = now;
    state->HasHitSound = 1;
  }
}

//--------------------------------------------------------------------------
// feedback synchronization
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillsShieldFxSend(Player* player, struct SkillsShieldFxState* state, enum SkillsShieldFxEvent event)
{
  GameSettings* gs = gameGetSettings();
  void* connection = netGetDmeServerConnection();
  if (!gs) return;
  if (!connection) return;
  if (!player->IsLocal) return;

  struct SkillsShieldFxMessage msg = {
    .ClientId = gameGetMyClientId(),
    .AccountId = state->AccountId,
    .MapLoadTime = gs->GameLoadStartTime,
    .Time = gameGetTime(),
    .Sequence = ++skillsShieldFxSequence,
    .PlayerId = player->PlayerId,
    .ClassType = state->ClassType,
    .Flags = state->Flags,
    .Event = event,
  };
  // cosmetic loss is harmless; keep reliable traffic available for gameplay
  netBroadcastCustomAppMessage(0, connection,
    CUSTOM_MSG_SKILL_SHIELD_FX, sizeof(msg), &msg);
  state->LastSendTime = msg.Time;
  state->LastSentFlags = state->Flags;
  state->HasSent = 1;
  if (event == SKILLS_SHIELD_FX_HIT) {
    state->LastHitSendTime = msg.Time;
    state->HasHitSent = 1;
  }
}

//--------------------------------------------------------------------------
void skillsShieldFxEvent(Player* player, enum SkillsShieldFxEvent event)
{
  struct SkillsShieldFxState* state = skillsShieldFxSync(player);
  if (!state) return;
  if (!player->IsLocal) return;

  state->Flags = skillsShieldFxGetFlags(player);
  skillsShieldFxApply(player, state, event);

  // limit repeated network hit cues without delaying local feedback or transitions
  if (event == SKILLS_SHIELD_FX_HIT && state->HasHitSent
      && state->Flags == state->LastSentFlags
      && (u32)gameGetTime() - (u32)state->LastHitSendTime < SKILLS_SHIELD_FX_HIT_SYNC_MS)
    return;

  skillsShieldFxSend(player, state, event);
}

//--------------------------------------------------------------------------
int skillsShieldFxOnRemote(void* connection, void* data)
{
  (void)connection;
  struct SkillsShieldFxMessage msg;
  memcpy(&msg, data, sizeof(msg));

  // accept snapshots only for the current owner, account and map session
  GameSettings* gs = gameGetSettings();
  if (!gs) return sizeof(msg);
  if (msg.PlayerId >= GAME_MAX_PLAYERS) return sizeof(msg);
  if (msg.ClassType >= BANK_MAX_CLASSES) return sizeof(msg);
  if (msg.AccountId <= 0) return sizeof(msg);
  if (msg.AccountId != gs->PlayerAccountIds[msg.PlayerId]) return sizeof(msg);
  if (msg.ClientId == gameGetMyClientId()) return sizeof(msg);
  if ((s8)gs->PlayerClients[msg.PlayerId] != msg.ClientId) return sizeof(msg);
  if (msg.MapLoadTime != gs->GameLoadStartTime) return sizeof(msg);

  // reject event and flag combinations the owner cannot produce
  if (msg.Flags & ~SKILLS_SHIELD_FX_ALL) return sizeof(msg);
  if (msg.Event >= SKILLS_SHIELD_FX_EVENT_COUNT) return sizeof(msg);
  if ((msg.Flags & SKILLS_SHIELD_FX_CHARGING) && !(msg.Flags & SKILLS_SHIELD_FX_ACTIVE)) return sizeof(msg);
  if (msg.Event == SKILLS_SHIELD_FX_BREAK && (msg.Flags & SKILLS_SHIELD_FX_ACTIVE)) return sizeof(msg);
  if ((msg.Event == SKILLS_SHIELD_FX_HIT || msg.Event == SKILLS_SHIELD_FX_RECHARGE)
      && !(msg.Flags & SKILLS_SHIELD_FX_ACTIVE)) return sizeof(msg);

  int now = gameGetTime();
  int age = (int)((u32)now - (u32)msg.Time);
  if (age < -SKILLS_SHIELD_FX_TIMEOUT_MS || age > SKILLS_SHIELD_FX_TIMEOUT_MS) return sizeof(msg);

  Player* player = playerGetFromIndex(msg.PlayerId);
  if (!skillsPlayerIsReady(player)) return sizeof(msg);
  if (player->IsLocal) return sizeof(msg);
  if (playerIsDead(player)) return sizeof(msg);
  if (player->Health <= 0) return sizeof(msg);
  if (bankGetPlayerEquippedClass(msg.PlayerId)->ClassType != msg.ClassType) return sizeof(msg);
  if (skillsGetPlayerBonus(player, RAIDS_CLASS_SKILL_ENERGY_SHIELD) <= 0) return sizeof(msg);

  struct SkillsShieldFxState* state = skillsShieldFxSync(player);
  if (!state) return sizeof(msg);
  if (state->HasSequence && (s32)(msg.Sequence - state->Sequence) <= 0) return sizeof(msg);

  state->Sequence = msg.Sequence;
  state->HasSequence = 1;
  state->Flags = msg.Flags;
  state->LastReceiveTime = now;

  // snapshots recover persistent visuals without replaying old impact sounds or bursts
  if (age <= SKILLS_SHIELD_FX_EVENT_MAX_AGE_MS)
    skillsShieldFxApply(player, state, msg.Event);
  return sizeof(msg);
}

//--------------------------------------------------------------------------
void skillsShieldFxTick(void)
{
  int i, now = gameGetTime();
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    Player* player = playerGetFromIndex(i);
    struct SkillsShieldFxState* state = &skillsShieldFxStates[i];
    if (!skillsPlayerIsReady(player)) {
      skillsShieldFxStopSounds(state);
      state->Flags = 0;
      state->HasHit = 0;
      state->HasRecharge = 0;
      continue;
    }
    state = skillsShieldFxSync(player);
    if (!state) continue;

    if (playerIsDead(player) || player->Health <= 0) {
      skillsShieldFxStopSounds(state);
      state->Flags = 0;
      state->HasHit = 0;
      state->HasRecharge = 0;
      if (player->IsLocal && state->LastSentFlags)
        skillsShieldFxSend(player, state, SKILLS_SHIELD_FX_NONE);
      continue;
    }

    if (player->IsLocal) {
      u8 flags = skillsShieldFxGetFlags(player);
      int startedRecharge = (flags & SKILLS_SHIELD_FX_CHARGING)
        && !(state->Flags & SKILLS_SHIELD_FX_CHARGING);
      state->Flags = flags;

      // announce transitions immediately and refresh active shields periodically
      if (startedRecharge) {
        skillsShieldFxApply(player, state, SKILLS_SHIELD_FX_RECHARGE);
        skillsShieldFxSend(player, state, SKILLS_SHIELD_FX_RECHARGE);
      } else if (flags != state->LastSentFlags || (!state->HasSent && flags)
          || (flags && (u32)now - (u32)state->LastSendTime >= SKILLS_SHIELD_FX_REFRESH_MS)) {
        skillsShieldFxSend(player, state, SKILLS_SHIELD_FX_NONE);
      }
    } else if ((u32)now - (u32)state->LastReceiveTime > SKILLS_SHIELD_FX_TIMEOUT_MS) {
      // hide remote effects when the owner stops supplying fresh state
      state->Flags = 0;
      state->HasHit = 0;
      state->HasRecharge = 0;
    }
  }
}

//--------------------------------------------------------------------------
// electric arcs
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
// hash cosmetic paths without advancing the shared gameplay rng
float skillsShieldFxNoise(u32 seed)
{
  seed ^= seed >> 16;
  seed *= 0x7FEB352D;
  seed ^= seed >> 15;
  seed *= 0x846CA68B;
  seed ^= seed >> 16;
  return (seed & 0xFFFF) / 32767.5f - 1.0f;
}

//--------------------------------------------------------------------------
int skillsShieldFxReadBody(Player* player, struct SkillsShieldFxBody* body)
{
  Moby* moby = player->PlayerMoby;
  body->ValidMask = 0;
  body->Scale = 1;
  if (!moby || !moby->PClass) return 0;
  if (!moby->JointCache || (u8)moby->JointCnt == 0) return 0;

  // the native getter resolves subskeleton slots; JointCache uses different indices
  const u32* subskeletons;
  memcpy(&subskeletons, (u8*)moby->PClass + SKILLS_SHIELD_FX_SUBSKELETON_OFFSET, sizeof(subskeletons));
  if (!subskeletons) return 0;

  int i, j;
  for (i = 0; i < SKILLS_SHIELD_FX_JOINT_COUNT; ++i) {
    if (skillsShieldFxJointSlots[i] >= subskeletons[0]) continue;

    MATRIX joint;
    mobyGetJointMatrix(moby, skillsShieldFxJointSlots[i], joint);
    int valid = 1;
    for (j = 0; j < 3; ++j) {
      float value = joint[12 + j];
      if (!(value >= -FLT_MAX && value <= FLT_MAX)) valid = 0;
      body->Joints[i][j] = value;
    }
    body->Joints[i][3] = 1;
    if (valid)
      body->ValidMask |= 1U << i;
  }

  // measure the spine so thickness follows character size and the current pose
  const int spine[] = {
    SKILLS_SHIELD_FX_HIPS,
    SKILLS_SHIELD_FX_WAIST,
    SKILLS_SHIELD_FX_NECK,
    SKILLS_SHIELD_FX_HEAD,
  };
  float length = 0;
  for (i = 1; i < COUNT_OF(spine); ++i) {
    u32 mask = (1U << spine[i - 1]) | (1U << spine[i]);
    if ((body->ValidMask & mask) != mask) continue;
    length += sqrtf(vector_sqrdistance(body->Joints[spine[i - 1]], body->Joints[spine[i]]));
  }
  if (length > 0.0001f)
    body->Scale = clamp(length / SKILLS_SHIELD_FX_TORSO_LENGTH, 0.25f, 4.0f);
  return body->ValidMask != 0;
}

//--------------------------------------------------------------------------
const struct SkillsShieldFxBone* skillsShieldFxChooseBone(struct SkillsShieldFxBody* body, u32 seed)
{
  int first = (int)((skillsShieldFxNoise(seed) + 1.0f) * 32767.5f)
    % SKILLS_SHIELD_FX_JOINT_COUNT;
  int i;
  for (i = 0; i < SKILLS_SHIELD_FX_JOINT_COUNT; ++i) {
    const struct SkillsShieldFxBone* bone = &skillsShieldFxBones[(first + i) % SKILLS_SHIELD_FX_JOINT_COUNT];
    if (bone->Radius <= 0) continue;

    u32 mask = (1U << bone->From) | (1U << bone->To);
    if ((body->ValidMask & mask) != mask) continue;
    if (vector_sqrdistance(body->Joints[bone->From], body->Joints[bone->To]) > SKILLS_SHIELD_FX_MIN_LENGTH_SQR)
      return bone;
  }
  return NULL;
}

//--------------------------------------------------------------------------
void skillsShieldFxArcPoint(struct SkillsShieldFxBody* body, const struct SkillsShieldFxBone* bone,
  u32 seed, int point, VECTOR position)
{
  // build a perpendicular plane around the posed bone
  VECTOR axis, side, up;
  vector_subtract(axis, body->Joints[bone->To], body->Joints[bone->From]);
  axis[3] = 0;
  vector_scale(axis, axis, 1.0f / sqrtf(vector_sqrmag(axis)));

  VECTOR reference = {0, 0, 1, 0};
  if (fabsf(axis[2]) > 0.9f) {
    reference[0] = 1;
    reference[2] = 0;
  }
  vector_outerproduct(side, axis, reference);
  vector_scale(side, side, 1.0f / sqrtf(vector_sqrmag(side)));
  vector_outerproduct(up, axis, side);

  float t = point / (float)SKILLS_SHIELD_FX_ARC_SEGMENTS;
  float start = 0.1f + 0.2f * fabsf(skillsShieldFxNoise(seed + 3));
  float end = 0.7f + 0.3f * fabsf(skillsShieldFxNoise(seed + 4));
  float along = clamp(start + (end - start) * t
    + 0.025f * skillsShieldFxNoise(seed + 20 + point), 0, 1);
  float sweep = 0.6f + fabsf(skillsShieldFxNoise(seed + 1));
  if (skillsShieldFxNoise(seed + 2) < 0)
    sweep = -sweep;
  float angle = skillsShieldFxNoise(seed) * MATH_PI + sweep * t;
  angle += 0.15f * skillsShieldFxNoise(seed + 10 + point);
  float radius = bone->Radius * body->Scale
    * (1.0f + 0.08f * skillsShieldFxNoise(seed + 30 + point));

  // each point stays beside its animated bone, including during jumps and crouches
  int i;
  for (i = 0; i < 3; ++i) {
    float from = body->Joints[bone->From][i];
    float to = body->Joints[bone->To][i];
    position[i] = from + (to - from) * along + radius * (cosf(angle) * side[i] + sinf(angle) * up[i]);
  }
  position[3] = 1;
}


//--------------------------------------------------------------------------
void skillsShieldFxDraw(void)
{
  if (!MapConfig.State) return;
  if (!isInGame()) return;

  GameCamera* camera = cameraGetGameCamera(0);
  if (!camera) return;

  int i, j, now = gameGetTime();
  int budget = SKILLS_SHIELD_FX_SEGMENT_BUDGET;
  u32 step = (u32)now / SKILLS_SHIELD_FX_ARC_STEP_MS;
  Player* localPlayer = playerGetFromSlot(0);
  gfxSetupGifPaging(0);

  // prioritize the local hero; rotate teammates when the shared arc budget fills
  for (i = -1; i < GAME_MAX_PLAYERS && budget > 0; ++i) {
    Player* player = i < 0 ? localPlayer : playerGetFromIndex((i + step) % GAME_MAX_PLAYERS);
    if (i >= 0 && player == localPlayer) continue;
    if (!skillsPlayerIsReady(player)) continue;

    struct SkillsShieldFxState* state = &skillsShieldFxStates[player->PlayerId];
    if (state->Player != player) continue;
    if (playerIsDead(player)) continue;
    if (player->Health <= 0) continue;
    if (!player->PlayerMoby) continue;
    if (vector_sqrdistance(camera->pos, player->PlayerPosition) > SKILLS_SHIELD_FX_DRAW_DISTANCE_SQR) continue;

    float hit = 0;
    float recharge = 0;
    if (state->HasHit)
      hit = clamp(1 - ((u32)now - (u32)state->HitTime)
        / (float)SKILLS_SHIELD_FX_HIT_MS, 0, 1);
    if (state->HasRecharge)
      recharge = clamp(1 - ((u32)now - (u32)state->RechargeTime)
        / (float)SKILLS_SHIELD_FX_RECHARGE_MS, 0, 1);
    float phase = ((u32)now % (2 * TIME_SECOND)) * (MATH_PI / TIME_SECOND);
    float charging = 0;
    if (state->Flags & SKILLS_SHIELD_FX_CHARGING)
      charging = 0.6f + 0.4f * sinf(phase * 2);
    float brightness = maxf(hit, maxf(recharge, charging));
    int alpha = (state->Flags & SKILLS_SHIELD_FX_ACTIVE ? 40 : 0) + (int)(80 * brightness);
    if (alpha <= 0) continue;

    struct SkillsShieldFxBody body;
    if (!skillsShieldFxReadBody(player, &body)) continue;

    u32 color = (SKILLS_SHIELD_COLOR & 0xFFFFFF) | ((u32)alpha << 24);
    for (j = 0; j < SKILLS_SHIELD_FX_ARC_COUNT && budget > 0; ++j) {
      u32 seed = step * 0x9E3779B9 + (u32)player->PlayerId * 0x85EBCA6B
        + (u32)j * 0xC2B2AE35;
      const struct SkillsShieldFxBone* bone = skillsShieldFxChooseBone(&body, seed);
      if (!bone) continue;

      VECTOR points[SKILLS_SHIELD_FX_ARC_SEGMENTS + 1];
      int point;
      int segments = budget < SKILLS_SHIELD_FX_ARC_SEGMENTS
        ? budget : SKILLS_SHIELD_FX_ARC_SEGMENTS;
      for (point = 0; point <= segments; ++point)
        skillsShieldFxArcPoint(&body, bone, seed, point, points[point]);

      // budget arc segments even when a degenerate native ribbon is skipped
      gfxHelperDrawFxLine_WS((const VECTOR*)points, segments + 1, color,
        SKILLS_SHIELD_FX_CORE_WIDTH, SKILLS_SHIELD_FX_GLOW_WIDTH);
      budget -= segments;
    }
  }

  gfxDoGifPaging();
}

//--------------------------------------------------------------------------
// map lifecycle
//--------------------------------------------------------------------------

//--------------------------------------------------------------------------
void skillsShieldResetPlayer(int playerId)
{
  memset(&skillsShieldStates[playerId], 0, sizeof(skillsShieldStates[0]));
}

//--------------------------------------------------------------------------
void skillsShieldInit(void)
{
  memset(skillsShieldStates, 0, sizeof(skillsShieldStates));
  memset(skillsShieldFxStates, 0, sizeof(skillsShieldFxStates));
  skillsShieldFxSequence = gameGetTime();
  netInstallCustomMsgHandler(CUSTOM_MSG_SKILL_SHIELD_FX, &skillsShieldFxOnRemote);

  // damage hooks live in the hero overlay and reset when the map reloads
  HOOK_JAL(0x005E1870, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x005E1A00, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x005E1D54, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x005E1E00, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x005E1E40, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x00601C1C, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x00601CAC, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x00602DF4, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x00602E18, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x00602E30, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x00603C14, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x00605820, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x00605834, &skillsOnPlayerDecHealth);
  HOOK_JAL(0x00605A3C, &skillsOnPlayerDecHealth);
}

//--------------------------------------------------------------------------
void skillsShieldCleanup(void)
{
  netUninstallCustomMsgHandler(CUSTOM_MSG_SKILL_SHIELD_FX, &skillsShieldFxOnRemote);

  // audio channels outlive the overlay that owns their sound definitions
  int i;
  for (i = 0; i < GAME_MAX_PLAYERS; ++i)
    skillsShieldFxStopSounds(&skillsShieldFxStates[i]);
}
