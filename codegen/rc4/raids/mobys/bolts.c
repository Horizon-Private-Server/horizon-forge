/***************************************************
 * FILENAME : bolts.c
 *
 * DESCRIPTION :
 *    Handles local bolt rewards and homing visuals.
 */

#include <string.h>
#include <libdl/game.h>
#include <libdl/math.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/random.h>
#include <libdl/time.h>
#include <libdl/stdio.h>
#include "mobys/bolts.h"
#include "game.h"
#include "bank/bank.h"
#include "mobs/mob.h"
#include "utils.h"

// burst size and map economy scaling
#define BOLTS_MIN_VISUALS (4)
#define BOLTS_MAX_VISUALS (16)
#define BOLTS_DENOMINATION_MEAN_DIVISOR (20)

// reserve gameplay mobys and limit extra visuals across bursts
#define BOLTS_MIN_FREE_MOBYS (50)
#define BOLTS_EXTRAS_MIN_FREE_MOBYS (128)
#define BOLTS_EXTRAS_PER_SECOND (128)
#define BOLTS_EXTRAS_MAX_BURST (32)

// double-speed native homing movement and native spin per tick
#define BOLTS_FLIGHT_STEP (0.5f)
#define BOLTS_PICKUP_RADIUS_SQUARED (0.25f)
#define BOLTS_FLIGHT_ANGLE_MIN (0.261799395f)
#define BOLTS_FLIGHT_ANGLE_MAX (0.523598790f)
#define BOLTS_SPIN_ANGLE_MIN (0.157079637f)
#define BOLTS_SPIN_ANGLE_MAX (0.261799395f)

#define BOLTS_DENOMINATION_COUNT (10)

// singleplayer MB_SpawnBolts table, largest first
const u32 boltsNativeValues[BOLTS_DENOMINATION_COUNT] = {
  50000, 20000, 5000, 2000, 500, 200, 50, 20, 5, 1
};
const u16 boltsVisualOClasses[BOLTS_DENOMINATION_COUNT] = {
  0x1BA5, 0x1D5D, 0x1D5C, 0x0013, 0x0012, 0x0011, 0x0010, 0x000F, 0x000E, 0x000D
};

u32 boltsMeanRewards[RAIDS_DIFFICULTY_COUNT];
void* boltsVisualClasses[BOLTS_DENOMINATION_COUNT];
u8 boltsVisualMClasses[BOLTS_DENOMINATION_COUNT];
int boltsConfigReady = 0;
u32 boltsBudgetTime = 0;
int boltsExtrasBudget = 0;

//--------------------------------------------------------------------------
int boltsBankReady(void)
{
  return MapConfig.State && bankGetHasAccount();
}

//--------------------------------------------------------------------------
void boltsPrepareConfig(void)
{
  if (boltsConfigReady) return;

  // average positive non-boss bounties separately for each difficulty
  int difficulty, i, j;
  for (difficulty = 0; difficulty < RAIDS_DIFFICULTY_COUNT; ++difficulty) {
    int count = 0;
    for (i = 0; MapConfig.MobSpawnParams && i < MapConfig.MobSpawnParamsCount; ++i) {
      struct MobSpawnParams* params = &MapConfig.MobSpawnParams[i];
      int reward = params->Config.Bolts[difficulty];
      if (params->IsBoss || reward <= 0) continue;
      ++count;
    }

    // use the base bounty when no normal mob has a positive reward
    if (!count) {
      boltsMeanRewards[difficulty] = MOB_BASE_BOLTS;
      continue;
    }

    // divide each reward first to keep the rounded mean within 32 bits
    u32 mean = 0;
    u32 remainder = count / 2;
    for (i = 0; i < MapConfig.MobSpawnParamsCount; ++i) {
      struct MobSpawnParams* params = &MapConfig.MobSpawnParams[i];
      int reward = params->Config.Bolts[difficulty];
      if (params->IsBoss || reward <= 0) continue;
      mean += (u32)reward / count;
      remainder += (u32)reward % count;
      if (remainder >= (u32)count) {
        remainder -= count;
        ++mean;
      }
    }
    boltsMeanRewards[difficulty] = mean;
  }

  // cache loaded bolt models with no animation joints
  u16* classes = mobyGetLoadedMobyClassList();
  for (i = 0; i < 255 && classes[i] != 0xFFFF; ++i) {
    for (j = 0; j < BOLTS_DENOMINATION_COUNT; ++j) {
      if (classes[i] != boltsVisualOClasses[j]) continue;
      void* pclass = mobyGetClass(classes[i]);
      if (!pclass || ((u8*)pclass)[8]) continue;
      boltsVisualClasses[j] = pclass;
      boltsVisualMClasses[j] = i;
    }
  }
  boltsConfigReady = 1;
}

//--------------------------------------------------------------------------
u32 boltsGetScaledValue(u32 mean, int denomination)
{
  // split the product before dividing so the map needs no 64-bit division helper
  u32 value = boltsNativeValues[denomination];
  u32 whole = mean / BOLTS_DENOMINATION_MEAN_DIVISOR;
  u32 fraction = ((mean % BOLTS_DENOMINATION_MEAN_DIVISOR) * value
      + BOLTS_DENOMINATION_MEAN_DIVISOR / 2) / BOLTS_DENOMINATION_MEAN_DIVISOR;
  if (whole > (0xFFFFFFFFU - fraction) / value) return 0xFFFFFFFFU;

  u32 scaled = whole * value + fraction;
  return scaled ? scaled : 1;
}

//--------------------------------------------------------------------------
int boltsGetVisual(u32 amount, u32 mean)
{
  // prefer the largest affordable model, falling back to the smallest loaded
  int i, smallest = -1;
  for (i = 0; i < BOLTS_DENOMINATION_COUNT; ++i) {
    if (!boltsVisualClasses[i]) continue;
    smallest = i;
    if (boltsGetScaledValue(mean, i) <= amount) return i;
  }
  return smallest;
}

//--------------------------------------------------------------------------
int boltsBuildPayouts(u32* payouts, u32 amount, u32 mean, int limit)
{
  int count = 0;
  if (limit > BOLTS_MAX_VISUALS) limit = BOLTS_MAX_VISUALS;

  // use the largest loaded denomination until the reward or budget runs out
  u32 remaining = amount;
  while (remaining && count < limit) {
    int visual = boltsGetVisual(remaining, mean);
    if (visual < 0) break;

    u32 payout = boltsGetScaledValue(mean, visual);
    if (payout > remaining) {
      // keep small remainders on a carrier instead of spawning exact change
      if (count) break;
      payout = remaining;
    }
    payouts[count++] = payout;
    remaining -= payout;
  }
  if (!count) return 0;
  payouts[0] += remaining;

  // split large payouts into smaller denominations for a fuller normal burst
  int minimum = BOLTS_MIN_VISUALS;
  if (minimum > limit) minimum = limit;
  int i, largest;
  while (count < minimum) {
    largest = 0;
    for (i = 1; i < count; ++i) {
      if (payouts[i] > payouts[largest]) largest = i;
    }

    u32 split = 0;
    for (i = 0; i < BOLTS_DENOMINATION_COUNT; ++i) {
      if (!boltsVisualClasses[i]) continue;
      u32 value = boltsGetScaledValue(mean, i);
      if (value < payouts[largest]) {
        split = value;
        break;
      }
    }
    if (!split) break;

    payouts[largest] -= split;
    payouts[count++] = split;
  }

  // keep the largest payout first so it can carry failed allocations
  largest = 0;
  for (i = 1; i < count; ++i) {
    if (payouts[i] > payouts[largest]) largest = i;
  }
  u32 first = payouts[0];
  payouts[0] = payouts[largest];
  payouts[largest] = first;
  return count;
}

//--------------------------------------------------------------------------
void boltsSetVisual(Moby* moby, int visual)
{
  // apply the model's native half-scale appearance
  u8* pclass = boltsVisualClasses[visual];
  moby->OClass = boltsVisualOClasses[visual];
  moby->MClass = boltsVisualMClasses[visual];
  moby->PClass = pclass;
  moby->Scale = *(float*)(pclass + 0x24) * 0.5f;
  moby->AnimSeq = *(void**)(pclass + 0x48);
  moby->AnimSeqId = 0;

  // reload the static model's bounding sphere on the next transform update
  moby->LSeq = -1;

  // preserve native glow when changing denominations
  u32 glow = *(u32*)(pclass + 0x40);
  if (glow) {
    moby->ModeBits |= MOBY_MODE_BIT_HAS_GLOW;
    moby->GlowRGBA = glow;
  }
}

//--------------------------------------------------------------------------
void boltsCollect(Moby* moby, int playSound)
{
  if (mobyIsDestroyed(moby) || !boltsBankReady()) return;

  // clear the unsigned reward before crediting it so it can only pay once
  u32 amount = (u32)moby->CollActive;
  moby->CollActive = 0;
  if (amount) {
    bankAddBolts(amount);
    if (playSound)
      mobyPlaySoundByClass(0, 0x20, moby, MOBY_ID_BOLT_BOLT);
  }
  mobyDestroy(moby);
}

//--------------------------------------------------------------------------
void boltsSpin(Moby* moby)
{
  // apply the stored spin quaternion to each orientation basis vector
  int i;
  for (i = 0; i < 3; ++i) {
    VECTOR cross, twiceCross;
    float* basis = i == 0 ? moby->M0_03 : i == 1 ? moby->M1_03 : moby->M2_03;
    vector_outerproduct(cross, moby->Rotation, basis);
    vector_scale(cross, cross, 2);
    vector_outerproduct(twiceCross, moby->Rotation, cross);
    vector_scale(cross, cross, moby->Rotation[3]);
    vector_add(basis, basis, cross);
    vector_add(basis, basis, twiceCross);
  }
}

//--------------------------------------------------------------------------
void boltsUpdate(Moby* moby)
{
  if (mobyIsDestroyed(moby)) return;

  // settle before the world unloads, regardless of distance to the hero
  if (hasPendingWorldHop()) {
    boltsCollect(moby, 0);
    return;
  }

  Player* player = playerGetFromSlot(0);
  if (!player || !player->PlayerMoby || mobyIsDestroyed(player->PlayerMoby)) return;

  // target the hero's bounding sphere center, stored in 1/1024 world units
  VECTOR target, delta, step;
  vector_scale(target, player->PlayerMoby->BSphere, 1.0f / 1024);
  vector_subtract(delta, target, moby->Position);

  // use the native homing arc with the stored yaw and upward pitch biases
  float horizontal = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
  float yaw = clampAngle(atan2f(delta[1], delta[0]) + moby->AnimSpeed);
  float pitch = clampAngle(atan2f(delta[2], horizontal) + moby->AnimSeqT);
  float radius = BOLTS_FLIGHT_STEP * cosf(pitch);
  step[0] = radius * cosf(yaw);
  step[1] = radius * sinf(yaw);
  step[2] = BOLTS_FLIGHT_STEP * sinf(pitch);
  step[3] = 0;
  vector_add(moby->Position, moby->Position, step);

  // follow vehicle motion and the native grind/forced-motion displacement
  if (player->Vehicle)
    vector_add(moby->Position, moby->Position, player->Vehicle->vel);
  if (player->PlayerStateType == 15
      || (player->PlayerState >= PLAYER_STATE_GRIND && player->PlayerState <= PLAYER_STATE_GRIND_ATTACK)
      || player->PlayerState == PLAYER_STATE_GRIND_HIT || player->PlayerState == PLAYER_STATE_GRIND_JUMP_TURN)
    vector_add(moby->Position, moby->Position, (float*)((u8*)player + 0x150));

  boltsSpin(moby);

  // collect within half a unit of the hero's center
  if (vector_sqrdistance(moby->Position, target) < BOLTS_PICKUP_RADIUS_SQUARED)
    boltsCollect(moby, 1);
}

//--------------------------------------------------------------------------
Moby* boltsSpawn(VECTOR position, u32 amount, int visual)
{
  Moby* moby = mobySpawn(boltsVisualOClasses[visual], 0);
  if (!moby) return NULL;

  // retain model rendering flags and use native bolt lighting
  boltsSetVisual(moby, visual);
  moby->PUpdate = &boltsUpdate;
  moby->UpdateDist = 0xFF;
  moby->DrawDist = 0x40;
  moby->Drawn = 1;
  moby->Opacity = 0x80;
  moby->ModeBits &= ~(MOBY_MODE_BIT_DISABLED | MOBY_MODE_BIT_NO_UPDATE
      | MOBY_MODE_BIT_NO_POST_UPDATE | MOBY_MODE_BIT_HIDDEN);
  moby->ModeBits |= MOBY_MODE_BIT_LOCK_ROTATION | MOBY_MODE_BIT_UNK_40;
  moby->PrimaryColor = 0x00181010;

  // disable collision and animation processing before reusing their fields
  // store the full unsigned reward in CollActive, independent of denomination
  moby->CollData = NULL;
  moby->CollActive = (int)amount;
  moby->JointCnt = 0;
  moby->AnimLayers = NULL;

  // store yaw and pitch bias in AnimSpeed and AnimSeqT while animation is disabled
  moby->AnimSpeed = randRangeNeg(BOLTS_FLIGHT_ANGLE_MIN, BOLTS_FLIGHT_ANGLE_MAX);
  moby->AnimSeqT = randRange(BOLTS_FLIGHT_ANGLE_MIN, BOLTS_FLIGHT_ANGLE_MAX);

  // keep orientation in the basis vectors and the per-tick spin in Rotation
  memset(moby->M0_03, 0, sizeof(VECTOR) * 3);
  moby->M0_03[0] = moby->M1_03[1] = moby->M2_03[2] = 1;

  VECTOR axis, offset;
  axis[0] = randRange(0, 1);
  axis[1] = randRange(0, 1);
  axis[2] = randRange(0, 1);
  axis[3] = 0;
  if (vector_sqrmag(axis) == 0) axis[0] = 1;
  vector_normalize(axis, axis);
  quat_fromangleaxis(moby->Rotation, axis, -randRange(BOLTS_SPIN_ANGLE_MIN, BOLTS_SPIN_ANGLE_MAX));
  quat_normalize(moby->Rotation, moby->Rotation);

  // preserve the native half-unit emission offset without its bouncing phase
  float yaw = randRange(-MATH_PI, MATH_PI);
  float radius = randRange(1.0f / 60, 3.0f / 60);
  offset[0] = radius * cosf(yaw);
  offset[1] = radius * sinf(yaw);
  offset[2] = randRange(3.0f / 60, 5.0f / 60);
  offset[3] = 0;
  vector_normalize(offset, offset);
  vector_scale(offset, offset, 0.5f);
  vector_add(moby->Position, position, offset);
  mobyUpdateTransform(moby);
  return moby;
}

//--------------------------------------------------------------------------
void boltsSpawnReward(VECTOR position, u32 amount, int difficulty)
{
  if (!amount || !boltsBankReady()) return;

  // pay immediately when visuals are disabled, during a hop, or when mobys are low
  if ((MapConfig.State->Settings && (MapConfig.State->Settings->Flags & RAIDS_USER_SETTINGS_BOLT_MOBYS_DISABLED))
      || hasPendingWorldHop() || mobyGetNumSpawnableMobys() <= BOLTS_MIN_FREE_MOBYS) {
    bankAddBolts(amount);
    return;
  }

  boltsPrepareConfig();
  if (difficulty < 0 || difficulty >= RAIDS_DIFFICULTY_COUNT) difficulty = 0;
  u32 mean = boltsMeanRewards[difficulty];

  // replenish the shared extra-visual budget in millisecond units
  u32 now = (u32)gameGetTime();
  u32 elapsed = now - boltsBudgetTime;
  boltsBudgetTime = now;
  if (elapsed > TIME_SECOND) elapsed = TIME_SECOND;
  boltsExtrasBudget += elapsed * BOLTS_EXTRAS_PER_SECOND;
  if (boltsExtrasBudget > BOLTS_EXTRAS_MAX_BURST * TIME_SECOND)
    boltsExtrasBudget = BOLTS_EXTRAS_MAX_BURST * TIME_SECOND;

  // prioritize one carrier before allowing extra visuals
  int extras = mobyGetNumSpawnableMobys() - BOLTS_EXTRAS_MIN_FREE_MOBYS - 1;
  if (extras < 0) extras = 0;
  if (extras > boltsExtrasBudget / TIME_SECOND) extras = boltsExtrasBudget / TIME_SECOND;

  // plan denominations within the available moby and extra-visual budgets
  u32 payouts[BOLTS_MAX_VISUALS];
  int count = boltsBuildPayouts(payouts, amount, mean, extras + 1);

  // stop on the first failed allocation and retain a successful carrier
  Moby* carrier = NULL;
  u32 remaining = amount;
  int i;
  for (i = 0; i < count; ++i) {
    int visual = boltsGetVisual(payouts[i], mean);
    if (visual < 0) break;
    if (i && mobyGetNumSpawnableMobys() <= BOLTS_EXTRAS_MIN_FREE_MOBYS) break;
    if (i) boltsExtrasBudget -= TIME_SECOND;
    Moby* moby = boltsSpawn(position, payouts[i], visual);
    if (!moby) break;
    if (!carrier) carrier = moby;
    remaining -= payouts[i];
  }

  // fold failed allocations into the first bolt without losing any reward
  if (carrier) {
    if (remaining) {
      carrier->CollActive = (int)((u32)carrier->CollActive + remaining);
      boltsSetVisual(carrier, boltsGetVisual((u32)carrier->CollActive, mean));
      mobyUpdateTransform(carrier);
    }
  } else {
    bankAddBolts(amount);
  }
}

//--------------------------------------------------------------------------
void boltsPayoutForWorldHop(void)
{
  if (!hasPendingWorldHop() || !boltsBankReady()) return;

  // settle bolts before account saving, including those not yet updated
  Moby* moby = mobyListGetStart();
  Moby* end = mobyListGetEnd();
  for (; moby < end; ++moby) {
    if (!mobyIsDestroyed(moby) && moby->PUpdate == &boltsUpdate)
      boltsUpdate(moby);
  }
}

//--------------------------------------------------------------------------
void boltsInit(void)
{
  memset(boltsMeanRewards, 0, sizeof(boltsMeanRewards));
  memset(boltsVisualClasses, 0, sizeof(boltsVisualClasses));
  boltsConfigReady = 0;
  boltsBudgetTime = (u32)gameGetTime();
  boltsExtrasBudget = BOLTS_EXTRAS_MAX_BURST * TIME_SECOND;
}
