#include <float.h>
#include <tamtypes.h>
#include <libdl/color.h>
#include <libdl/guber.h>
#include <libdl/hud.h>
#include <libdl/moby.h>
#include <libdl/player.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include <libdl/utils.h>
#include <libdl/weapon.h>
#include "bank/bankinternal.h"
#include "game.h"
#include "utils.h"
#include "classes/skills.h"
#include "common.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define BANK_JUMP_ATTACK_MAX_STEPS (4)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct BankWeaponAmmoConfig
{
  u16 BaseAmmo;
  u16 AmmoModAmount;
};

struct BankJumpAttackState
{
  Player* Player;
  float Remainder;
  int LastStateTimer;
};

//--------------------------------------------------------------------------
// globals
//--------------------------------------------------------------------------
u32 bankPaintColors[] = {
  0x00FFFFFF,         // white
  0x00FF6000,         // blue
  0x000000FF,         // red
  0x0006FF00,         // green
  0x00008AFF,         // orange
  0x0000EAFF,         // yellow
  0x00FF00E4,         // purple
  0x00F0FF00,         // aqua
  0x00C674FF,         // pink
  0x0000FF9C,         // olive
  0x006000FF,         // maroon
};

//--------------------------------------------------------------------------
// locals
//--------------------------------------------------------------------------
static const struct BankWeaponAmmoConfig bankWeaponAmmoConfigs[] = {
  [WEAPON_ID_VIPERS] = { .BaseAmmo = 200, .AmmoModAmount = 25 },
  [WEAPON_ID_MAGMA_CANNON] = { .BaseAmmo = 30, .AmmoModAmount = 5 },
  [WEAPON_ID_ARBITER] = { .BaseAmmo = 20, .AmmoModAmount = 3 },
  [WEAPON_ID_FUSION_RIFLE] = { .BaseAmmo = 16, .AmmoModAmount = 3 },
  [WEAPON_ID_MINE_LAUNCHER] = { .BaseAmmo = 12, .AmmoModAmount = 3 },
  [WEAPON_ID_B6] = { .BaseAmmo = 16, .AmmoModAmount = 3 },
  [WEAPON_ID_OMNI_SHIELD] = { .BaseAmmo = 16, .AmmoModAmount = 4 },
  [WEAPON_ID_FLAIL] = { .BaseAmmo = 20, .AmmoModAmount = 5 },
};

struct BankJumpAttackState bankJumpAttackStates[GAME_MAX_PLAYERS];

struct {
  u64 XpBits;
  float Progress;
  char Valid;
} bankWeaponProgressCache;

struct {
  double Xp;
  int Valid;
} bankWeaponXpNotification;

//--------------------------------------------------------------------------
double bankGetWeaponXP(void)
{
  return bankHasAccount ? bankLocalBank.Account.WeaponExperience : 0;
}

//--------------------------------------------------------------------------
double bankAddWeaponXP(double amount)
{
  double xp = bankGetWeaponXP();
  if (!bankHasAccount || !(amount > 0 && amount <= DBL_MAX) || xp > DBL_MAX - amount) return xp;
  bankLocalBank.Account.WeaponExperience += amount;

  if (getProficiencyFromXp(bankLocalBank.Account.WeaponExperience) > getProficiencyFromXp(xp)) bankSendAccountToServer();

  return bankGetWeaponXP();
}

//--------------------------------------------------------------------------
int bankGetWeaponProficiency(void)
{
  return getProficiencyFromXp(bankGetWeaponXP());
}

//--------------------------------------------------------------------------
float bankGetWeaponProficiencyProgress(void)
{
  if (!bankHasAccount) return 0;

  // all weapons use the same progress cache
  union { double Value; u64 Bits; } xp = { .Value = bankGetWeaponXP() };
  if (bankWeaponProgressCache.Valid && bankWeaponProgressCache.XpBits == xp.Bits) return bankWeaponProgressCache.Progress;

  int level = getProficiencyFromXp(xp.Value);
  float progress = 1;
  if (level < LEVELUP_MAX_PROF_LEVEL) {
    double startXp = getXpForProficiency(level);
    double nextXp = getXpForProficiency(level + 1);
    progress = clamp((float)((xp.Value - startXp) / (nextXp - startXp)), 0, 1);
  }
  bankWeaponProgressCache.XpBits = xp.Bits;
  bankWeaponProgressCache.Progress = progress;
  bankWeaponProgressCache.Valid = 1;
  return progress;
}

//--------------------------------------------------------------------------
int bankGetEquipSlotFromGadgetId(int gadgetId)
{
  return weaponIdToSlot(gadgetId) - 1;
}

//--------------------------------------------------------------------------
RaidsInventoryItem_t* bankGetEquippedWeaponFromGadgetBox(GadgetBox* gbox, int gadgetId)
{
  RaidsPlayerEquippedInventory_t* inventory = bankGetEquippedFromGadgetBox(gbox);
  if (!inventory) return NULL;
  if (gadgetId <= 0) return NULL;

  int idx = weaponIdToSlot(gadgetId)-1;
  if (idx < 0 || idx >= COUNT_OF(inventory->Items)) return NULL;
  if (inventory->Items[idx].Type != RAIDS_ITEM_WEAPON || inventory->Items[idx].WeaponData.GadgetId != gadgetId) return NULL;

  return &inventory->Items[idx];
}

//--------------------------------------------------------------------------
float bankGetWeaponXpProgressFromGadgetBox(GadgetBox* gbox, int gadgetId)
{
  return bankGetWeaponProficiencyProgress();
}

//--------------------------------------------------------------------------
RaidsInventoryItem_t* bankGetLocalEquippedWeapon(int gadgetId)
{
  int slotId = bankGetEquipSlotFromGadgetId(gadgetId);
  if (slotId < 0) return NULL;

  RaidsInventoryItem_t* item = &bankLocalBank.EquippedInventory.Items[slotId];

  if (item->Type != RAIDS_ITEM_WEAPON) return NULL;
  if (item->WeaponData.GadgetId != gadgetId) return NULL;
  return item;
}

//--------------------------------------------------------------------------
u32 bankGetGadgetColor(int localPlayerIndex, int gadgetId)
{
  RaidsInventoryItem_t* bankWeapon = bankGetLocalEquippedWeapon(gadgetId);
  if (bankWeapon) {
    int rarity = bankGetRarityFromQuality(bankWeapon->Quality);
    return bankRarityColors[rarity];
  }

  return 0x80D0D0D0;
}

//--------------------------------------------------------------------------
u32 bankGetOmegaModColor(int omegaMod)
{
  switch (omegaMod)
  {
    case OMEGA_MOD_NAPALM: return hudGetTeamColor(TEAM_ORANGE, 1);
    case OMEGA_MOD_TIME_BOMB: return hudGetTeamColor(TEAM_BLUE, 0);
    case OMEGA_MOD_FREEZE: return hudGetTeamColor(TEAM_BLUE, 3);
    case OMEGA_MOD_MINI_BOMB: return hudGetTeamColor(TEAM_WHITE, 2);
    case OMEGA_MOD_MORPH: return hudGetTeamColor(TEAM_PURPLE, 0);
    case OMEGA_MOD_BRAINWASH: return hudGetTeamColor(TEAM_ORANGE, 0);
    case OMEGA_MOD_ACID: return hudGetTeamColor(TEAM_GREEN, 1);
    case OMEGA_MOD_SHOCK: return hudGetTeamColor(TEAM_AQUA, 0);
    case RAIDS_WEAPON_MOD_WILL_O_WISP: return hudGetTeamColor(TEAM_RED, 1);
    case RAIDS_WEAPON_MOD_LIGHTFOOT: return hudGetTeamColor(TEAM_WHITE, 0);
    case RAIDS_WEAPON_MOD_SLAG: return hudGetTeamColor(TEAM_PURPLE, 0);
    default: return 0;
  }
}

//--------------------------------------------------------------------------
u32 bankGetWeaponOmegaModColor(RaidsInventoryItem_t* item)
{
  if (!item) return 0;
  if (!bankItemIsWeapon(item)) return 0;

  return bankGetOmegaModColor(item->WeaponData.ModType);
}

//--------------------------------------------------------------------------
enum RaidsItemRarity bankGetEquippedWeaponModRarity(int playerId, int gadgetId, enum RaidsWeaponModType modType)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return -1;

  int slotId = bankGetEquipSlotFromGadgetId(gadgetId);
  if (slotId < 0) return -1;

  RaidsInventoryItem_t* weapon = &state->PlayerStates[playerId].Inventory.Items[slotId];
  if (!weapon || weapon->Type != RAIDS_ITEM_WEAPON) return -1;
  if (weapon->WeaponData.ModType != modType) return -1;

  return (int)bankGetRarityFromQuality(weapon->WeaponData.ModQuality);
}

//--------------------------------------------------------------------------
int bankGetAlphaModCount(GadgetBox* gadgetBox, int gadgetId, int alphaModId)
{
  int extra = 0;
  if (!gadgetBox || !gadgetBox->Initialized) return 0;
  if (alphaModId > 8) return 0;
  if (alphaModId <= 0) return 0;

  int pIdx = bankGetPlayerIdxFromGadgetBox(gadgetBox);
  RaidsInventoryItem_t* bankWeapon = bankGetEquippedWeaponFromGadgetBox(gadgetBox, gadgetId);
  if (!bankWeapon) return 0;

  if (pIdx >= 0 && pIdx < GAME_MAX_PLAYERS)
    extra += skillsGetAlphaModBonus(playerGetAll()[pIdx], alphaModId);
  return extra + bankWeapon->WeaponData.AlphaModCounts[alphaModId-1];
}

//--------------------------------------------------------------------------
float bankGetGadgetRefireRate(int gadgetId, int speedModCount)
{
  float baseDelay = ((float (*)(int))0x00627768)(gadgetId);

  // the mine launcher weapon update uses this field directly as a delay
  if (gadgetId == WEAPON_ID_MINE_LAUNCHER)
    baseDelay = weaponGetDef(gadgetId, 0)->shotsPerSec1;

  // clamp to max 15
  speedModCount = MIN(15, speedModCount);

  // add gadget cases to override speed-mod curves; delays are in seconds
  switch (gadgetId)
  {
    case WEAPON_ID_FLAIL:
      // +2.5% per speed mod
      return baseDelay / (1.0f + 0.025f * speedModCount);
    default:
      return baseDelay - (baseDelay / 20.0f) * speedModCount;
  }
}

//--------------------------------------------------------------------------
float bankGetGadgetBoxRefireRate(GadgetBox* gadgetBox, int gadgetId)
{
  int speedModCount = bankGetAlphaModCount(gadgetBox, gadgetId, ALPHA_MOD_SPEED);
  return bankGetGadgetRefireRate(gadgetId, speedModCount);
}

//--------------------------------------------------------------------------
float bankGetPlayerGadgetRefireRate(Player* player, int gadgetId)
{
  return bankGetGadgetBoxRefireRate(player ? player->GadgetBox : NULL, gadgetId);
}

//--------------------------------------------------------------------------
float bankGetEquippedGadgetRefireRate(Player* player)
{
  // the equip routine has already assigned slot 0, even when switching to the wrench
  return bankGetPlayerGadgetRefireRate(player, player->Gadgets[0].id);
}

//--------------------------------------------------------------------------
float bankGetB6RefireRate(Player* player)
{
  return bankGetPlayerGadgetRefireRate(player, WEAPON_ID_B6);
}

//--------------------------------------------------------------------------
float bankGetArbiterRefireRate(Player* player)
{
  return bankGetPlayerGadgetRefireRate(player, WEAPON_ID_ARBITER);
}

//--------------------------------------------------------------------------
float bankGetEmpRefireRate(Player* player)
{
  return bankGetPlayerGadgetRefireRate(player, WEAPON_ID_EMP);
}

//--------------------------------------------------------------------------
float bankGetFlailAnimationSpeed(GadgetBox* gadgetBox, int gadgetId)
{
  float baseDelay = ((float (*)(int))0x00627768)(gadgetId);

  // convert the shared delay curve to a multiplier for the native animation target
  return baseDelay / bankGetGadgetBoxRefireRate(gadgetBox, gadgetId);
}

//--------------------------------------------------------------------------
int bankIsFlailJumpAttack(Player* player)
{
  if (!MapConfig.State) return 0;
  if (!bankGetHasEquippedInventory()) return 0;
  if (!player->IsLocal) return 0;

  return player->PlayerState == PLAYER_STATE_JUMP_ATTACK && player->WeaponHeldId == WEAPON_ID_FLAIL;
}

//--------------------------------------------------------------------------
void bankStepFlailJumpAttack(Player* player)
{
  // sync the previous movement step before evaluating the next animation pose
  ((void (*)(Player*))0x005D6210)(player);

  // advance only attack clocks; other player timers still run once per game frame
  ++player->timers.state;
  ++player->timers.stateType;
  ++player->timers.subState;
  ++player->timers.animState;

  ((void (*)(Player*))0x005F0D20)(player); // animation
  ((void (*)(Player*))0x005E3CA0)(player); // behavior, movement and collision
  if (!bankIsFlailJumpAttack(player)) return;

  ((void (*)(Player*))0x005D9F28)(player); // surface contacts and hazard transitions
  if (!bankIsFlailJumpAttack(player)) return;

  // native ledge update takes position, rotation and ledge state at these player offsets
  ((u64 (*)(Player*, void*, void*, void*))0x005DA5F0)(player,
    (u8*)player + 0xA0, (u8*)player + 0xB0, (u8*)player + 0x768);
  if (!bankIsFlailJumpAttack(player)) return;

  // retain native landing prediction, animation holds and attack completion
  ((void (*)(Player*))0x006066B8)(player);
}

//--------------------------------------------------------------------------
void bankUpdateFlailJumpAttack(Player* player)
{
  // the normal animation and movement step has already run before this call site
  ((void (*)(Player*))0x006066B8)(player);

  int pIdx = player->PlayerId;
  if (pIdx < 0 || pIdx >= GAME_MAX_PLAYERS) return;

  struct BankJumpAttackState* state = &bankJumpAttackStates[pIdx];
  if (!bankIsFlailJumpAttack(player)) {
    memset(state, 0, sizeof(*state));
    return;
  }

  if (state->Player != player || player->timers.state <= state->LastStateTimer)
    state->Remainder = 0;
  state->Player = player;

  float speed = bankGetFlailAnimationSpeed(player->GadgetBox, WEAPON_ID_FLAIL);
  if (!(speed > 1)) {
    state->Remainder = 0;
  } else {
    // add whole native steps without scaling velocity or replaying the network update
    state->Remainder += MIN(speed, BANK_JUMP_ATTACK_MAX_STEPS) - 1;
    while (state->Remainder >= 1) {
      state->Remainder -= 1;
      bankStepFlailJumpAttack(player);
      if (!bankIsFlailJumpAttack(player)) {
        memset(state, 0, sizeof(*state));
        return;
      }
    }
  }

  state->LastStateTimer = player->timers.state;
}

//--------------------------------------------------------------------------
float bankGetArbiterNapalmDamage(Player* player)
{
  RaidsInventoryItem_t* bankWeapon = bankGetEquippedWeaponFromGadgetBox(player->GadgetBox, WEAPON_ID_ARBITER);
  if (!bankWeapon) return 0;

  int strength = bankGetEquippedWeaponModRarity(player->PlayerId, WEAPON_ID_ARBITER, RAIDS_WEAPON_MOD_NAPALM) + 1;
  return bankGetWeaponDamage(bankWeapon) * MOB_POSTFX_NAPALM_DMG_PERC * strength;
}

//--------------------------------------------------------------------------
float bankGetArbiterMinibombDamage(Player* player)
{
  RaidsInventoryItem_t* bankWeapon = bankGetEquippedWeaponFromGadgetBox(player->GadgetBox, WEAPON_ID_ARBITER);
  if (!bankWeapon) return 0;

  int strength = bankGetEquippedWeaponModRarity(player->PlayerId, WEAPON_ID_ARBITER, RAIDS_WEAPON_MOD_MINI_BOMB) + 1;
  return bankGetWeaponDamage(bankWeapon) * MOB_POSTFX_MINIBOMB_DMG_PERC * strength;
}

//--------------------------------------------------------------------------
float bankGetMineLauncherNapalmDamage(Player* player)
{
  RaidsInventoryItem_t* bankWeapon = bankGetEquippedWeaponFromGadgetBox(player->GadgetBox, WEAPON_ID_MINE_LAUNCHER);
  if (!bankWeapon) return 0;

  int strength = bankGetEquippedWeaponModRarity(player->PlayerId, WEAPON_ID_MINE_LAUNCHER, RAIDS_WEAPON_MOD_NAPALM) + 1;
  return bankGetWeaponDamage(bankWeapon) * MOB_POSTFX_NAPALM_DMG_PERC * strength;
}

//--------------------------------------------------------------------------
float bankGetMineLauncherMinibombDamage(Player* player)
{
  RaidsInventoryItem_t* bankWeapon = bankGetEquippedWeaponFromGadgetBox(player->GadgetBox, WEAPON_ID_MINE_LAUNCHER);
  if (!bankWeapon) return 0;

  int strength = bankGetEquippedWeaponModRarity(player->PlayerId, WEAPON_ID_MINE_LAUNCHER, RAIDS_WEAPON_MOD_MINI_BOMB) + 1;
  return bankGetWeaponDamage(bankWeapon) * MOB_POSTFX_MINIBOMB_DMG_PERC * strength;
}

//--------------------------------------------------------------------------
float bankGetB6NapalmDamage(Player* player)
{
  RaidsInventoryItem_t* bankWeapon = bankGetEquippedWeaponFromGadgetBox(player->GadgetBox, WEAPON_ID_B6);
  if (!bankWeapon) return 0;

  int strength = bankGetEquippedWeaponModRarity(player->PlayerId, WEAPON_ID_B6, RAIDS_WEAPON_MOD_NAPALM) + 1;
  return bankGetWeaponDamage(bankWeapon) * MOB_POSTFX_NAPALM_DMG_PERC * strength;
}

//--------------------------------------------------------------------------
float bankGetB6MinibombDamage(Player* player)
{
  RaidsInventoryItem_t* bankWeapon = bankGetEquippedWeaponFromGadgetBox(player->GadgetBox, WEAPON_ID_B6);
  if (!bankWeapon) return 0;

  int strength = bankGetEquippedWeaponModRarity(player->PlayerId, WEAPON_ID_B6, RAIDS_WEAPON_MOD_MINI_BOMB) + 1;
  return bankGetWeaponDamage(bankWeapon) * MOB_POSTFX_MINIBOMB_DMG_PERC * strength;
}

//--------------------------------------------------------------------------
float bankGetSniperBeamHitAngle(u128 a0, u128 a1, u128 a2, void* a3)
{
  float r = ((float (*)(u128,u128,u128,void*))0x003fbb10)(a0, a1, a2, a3);

  // increase area of beam per area mod
  Player* player = *(Player**)(*(void**)((u32)a3 + 0x40) + 0x64);
  if (player && player->GadgetBox) {
    r /= (1 + bankGetAlphaModCount(player->GadgetBox, WEAPON_ID_FUSION_RIFLE, ALPHA_MOD_AREA));
  }

  return r;
}

//--------------------------------------------------------------------------
void bankSpawnMinibombs(Moby* pParent, int count, VECTOR rootVel, float randSpeed, float damage, int damageFlags, int lifeTimeMin, int lifeTimeMax, int weaponSource)
{
  if (pParent) {
    Player* parent = guberMobyGetPlayerDamager(pParent);
    if (parent && !parent->IsLocal) {
      count = 1;
    }
  }

  mobySpawnMinibombs(pParent, count, rootVel, randSpeed, damage, damageFlags, lifeTimeMin, lifeTimeMax, weaponSource);
}

//--------------------------------------------------------------------------
float bankGetGadgetDamage(GadgetBox* gbox, int gadgetId, int damageType, int multiplier)
{
  float (*getNativeDamage)(int, int, int, int) = (float (*)(int, int, int, int))0x00627520;
  int level = gbox->Gadgets[gadgetId].Level;

  // add hero levels to base wrench damage before native attack multipliers
  if (gadgetId == WEAPON_ID_WRENCH) {
    float damage = getNativeDamage(gadgetId, level, damageType, multiplier);
    struct RaidsState* state = MapConfig.State;
    int playerIdx = bankGetPlayerIdxFromGadgetBox(gbox);
    if (!state || playerIdx < 0 || playerIdx >= GAME_MAX_PLAYERS) return damage;

    Player* player = playerGetFromIndex(playerIdx);
    if (!player || (player->IsLocal && !bankGetHasAccount())) return damage;

    float baseDamage = getNativeDamage(gadgetId, level, 0, 1);
    if (baseDamage > 0)
      damage *= 1 + (PLAYER_LEVEL_WRENCH_DAMAGE * state->PlayerStates[playerIdx].State.Level) / baseDamage;

    return damage;
  }

  RaidsInventoryItem_t* bankWeapon = bankGetEquippedWeaponFromGadgetBox(gbox, gadgetId);
  if (!bankWeapon) return getNativeDamage(gadgetId, level, damageType, multiplier);

  float fullDamage = bankGetWeaponDamage(bankWeapon);
  if (damageType == 0) return fullDamage * multiplier;

  // Keep native damage-type ratios while using the upgraded raid damage.
  // Raid level 9 enables V10 behavior, but its multiplayer damage entries are
  // empty. Use base-weapon ratios; the native getter maps types 0/1 to 2/3.
  float nativeFullDamage = getNativeDamage(gadgetId, 0, 0, 1);
  float damage = getNativeDamage(gadgetId, 0, damageType, 1);
  if (!(nativeFullDamage > 0)) return damage * multiplier;
  damage *= fullDamage / nativeFullDamage;

  if (damageType == 1) {
    int playerIdx = bankGetPlayerIdxFromGadgetBox(gbox);
    Player* player = playerIdx >= 0 && playerIdx < GAME_MAX_PLAYERS ? playerGetFromIndex(playerIdx) : NULL;
    damage = skillsGetExplosionMinDamage(player, gadgetId, fullDamage, damage);
  }

  return damage * multiplier;
}

//--------------------------------------------------------------------------
float bankGetWeaponDamage(RaidsInventoryItem_t* item)
{
  if (!item) return 0;
  if (!bankItemIsWeapon(item)) return 0;

  // base
  float damage = item->WeaponData.Damage;

  // upgrades
  damage *= 1 + 0.025 * item->WeaponData.Upgrades;

  return damage;
}

//--------------------------------------------------------------------------
int bankTryAddGadgetToQuickSelect(Player* player, int gadgetId)
{
  int i;

  if (!player || !player->IsLocal) return -1;

  int freeSlot = -1;
  for (i = 0; i < 3; ++i) {
    int gId = playerGetLocalEquipslot(player->LocalPlayerIndex, i);
    if (gId == gadgetId) return i;
    if (gId == 0 && freeSlot < 0) freeSlot = i;
  }

  if (freeSlot >= 0) {
    playerSetLocalEquipslot(player->LocalPlayerIndex, freeSlot, gadgetId);
    if (freeSlot == 0) playerEquipWeapon(player, gadgetId);
  }

  return freeSlot;
}

//--------------------------------------------------------------------------
void bankApplyGadgetMoby(Player* player, RaidsInventoryItem_t* item, Moby* moby)
{
  u32 glowAlpha = 0xFF000000;
  float glowOpacity = 0.5;
  if (!moby) return;

  if (item->WeaponData.Paint) {
    moby->PrimaryColor = bankPaintColors[item->WeaponData.Paint];
  } else {
    moby->PrimaryColor = player->PlayerMoby->PrimaryColor;
    glowOpacity = 1;
  }

  if (item->WeaponData.PaintSpecialMask & RAIDS_GADGET_PAINTSPECIAL_ADDITIVE) {
    moby->Opacity = 0x50;
    moby->ModeBits |= MOBY_MODE_BIT_DRAW_TRANSPARENT_WEIRD;
    glowAlpha = 0x80000000;
    glowOpacity *= 0.5;
  } else {
    moby->Opacity = 0x80;
    moby->ModeBits &= ~MOBY_MODE_BIT_DRAW_TRANSPARENT_WEIRD;
  }

  if (item->WeaponData.PaintSpecialMask & RAIDS_GADGET_PAINTSPECIAL_GLOW) {
    moby->PrimaryColor = colorLerp(0, moby->PrimaryColor, glowOpacity) | glowAlpha;
    moby->Lights = 0;
    //moby->ModeBits2 |= 8;
  } else {
    moby->Lights = player->PlayerMoby->Lights;
    //moby->ModeBits2 &= ~8;
  }
}

//--------------------------------------------------------------------------
void bankRemoveGadget(Player* player, int gadgetId)
{
  player->GadgetBox->Gadgets[gadgetId].Level = -1;

  if (player->IsLocal) {
    struct RaidsState* state = MapConfig.State;
    int slot = 0;
    int savedSlot = 0;
    int i;
    // Remove stale quickselect entries even if the gadget was already unavailable.
    for (i = 0; i < 3; ++i) {
      int id = playerGetLocalEquipslot(player->LocalPlayerIndex, i);
      if (id && id != gadgetId) playerSetLocalEquipslot(player->LocalPlayerIndex, slot++, id);
      if (state) {
        id = state->PlayerStates[player->PlayerId].LastEquipslots[i];
        if (id && id != gadgetId) state->PlayerStates[player->PlayerId].LastEquipslots[savedSlot++] = id;
      }
    }
    while (slot < 3) playerSetLocalEquipslot(player->LocalPlayerIndex, slot++, 0);
    if (state) {
      while (savedSlot < 3) state->PlayerStates[player->PlayerId].LastEquipslots[savedSlot++] = 0;
    }
  }
}

//--------------------------------------------------------------------------
void bankApplyItem(Player* player, RaidsInventoryItem_t* item)
{
  int gadgetId = item->WeaponData.GadgetId;
  int rarity = bankGetRarityFromQuality(item->Quality);
  GadgetBox* gbox = player->GadgetBox;

  // give
  if (gbox->Gadgets[gadgetId].Level < 0) {
    playerGiveWeapon(gbox, gadgetId, 0, 1);
    bankTryAddGadgetToQuickSelect(player, gadgetId);
  }
  gbox->Gadgets[gadgetId].Level = bankGetRarityFromQuality(item->Quality) > RAIDS_ITEM_RARITY_LEGENDARY ? 9 : 0;
  gbox->Gadgets[gadgetId].UNK_10 = (gbox->Gadgets[gadgetId].UNK_10 & 0xFF) | (rarity << 8) | (item->WeaponData.Proficiency << 16);
  gbox->Gadgets[gadgetId].Experience = (int)(bankGetWeaponXpProgressFromGadgetBox(gbox, gadgetId) * 100000);

  // configure mobys
  if (player->Gadgets[0].id == gadgetId) {
    bankApplyGadgetMoby(player, item, player->Gadgets[0].pMoby);
    bankApplyGadgetMoby(player, item, player->Gadgets[0].pMoby2);
  }

  // apply weapon omega mod
  gbox->Gadgets[gadgetId].OmegaMod = item->WeaponData.ModType;
}

//--------------------------------------------------------------------------
void bankTickPlayer(Player * player)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  if (!player || !player->PlayerMoby || !player->pNetPlayer) return;
  if (!playerIsConnected(player)) return;

  GadgetBox* gbox = player->GadgetBox;
  if (!gbox) return;

  // default equipslots
  if (player->IsLocal && !playerGetLocalEquipslot(player->LocalPlayerIndex, 0) && state->PlayerStates[player->PlayerId].LastEquipslots[0]) {
    playerSetLocalEquipslot(player->LocalPlayerIndex, 0, state->PlayerStates[player->PlayerId].LastEquipslots[0]);
    playerSetLocalEquipslot(player->LocalPlayerIndex, 1, state->PlayerStates[player->PlayerId].LastEquipslots[1]);
    playerSetLocalEquipslot(player->LocalPlayerIndex, 2, state->PlayerStates[player->PlayerId].LastEquipslots[2]);
  }

  // Apply each player's own confirmed class and effective weapon rarity skills.
  RaidsPlayerClassProgress_t* playerClass = bankGetPlayerEquippedClass(player->PlayerId);
  int classLevel = playerClass ? bankGetClassLevel(playerClass, bankGetPlayerClassXP(player->PlayerId, playerClass->ClassType)) : 0;
  int i;
  for (i = 0; i < WEAPON_SLOT_OMNI_SHIELD; ++i) {
    int gadgetId = weaponSlotToId(i+1);
    RaidsInventoryItem_t* item = bankGetEquippedWeaponFromGadgetBox(gbox, gadgetId);
    if (item && bankClassCanUseItem(playerClass, item, classLevel, player->PlayerId)) {
      bankApplyItem(player, item);
    } else {
      bankRemoveGadget(player, gadgetId);
    }
  }

  // Retry after removals free slots, including gadgets that were already given.
  if (player->IsLocal) {
    for (i = 0; i < WEAPON_SLOT_OMNI_SHIELD && !playerGetLocalEquipslot(player->LocalPlayerIndex, 2); ++i) {
      int gadgetId = weaponSlotToId(i+1);
      if (gbox->Gadgets[gadgetId].Level >= 0)
        bankTryAddGadgetToQuickSelect(player, gadgetId);
    }

    // only allow quickselect weapons and utility gadgets in hand
    int heldId = player->WeaponHeldId;
    if (heldId > 0 && heldId != WEAPON_ID_WRENCH && heldId != WEAPON_ID_SWINGSHOT && heldId != WEAPON_ID_HACKER_RAY
      && heldId != playerGetLocalEquipslot(player->LocalPlayerIndex, 0)
      && heldId != playerGetLocalEquipslot(player->LocalPlayerIndex, 1)
      && heldId != playerGetLocalEquipslot(player->LocalPlayerIndex, 2)) {
      playerEquipWeapon(player, WEAPON_ID_WRENCH);
    }
  }

  if (gbox->Gadgets[WEAPON_ID_HACKER_RAY].Level < 0)
    playerGiveWeapon(gbox, WEAPON_ID_HACKER_RAY, 0, 0); // give hacker ray
}

//--------------------------------------------------------------------------
void bankOnResurrectWeaponStripMe(Player* player)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  if (!player->IsLocal)
    return;

  int pIdx = player->PlayerId;
  int i = player->LocalPlayerIndex;
  state->PlayerStates[pIdx].LastEquipslots[0] = playerGetLocalEquipslot(i, 0);
  state->PlayerStates[pIdx].LastEquipslots[1] = playerGetLocalEquipslot(i, 1);
  state->PlayerStates[pIdx].LastEquipslots[2] = playerGetLocalEquipslot(i, 2);
}

//--------------------------------------------------------------------------
void bankOnResurrectGiveMeRandomWeapons(Player* player, int weaponCount)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return;

  if (!player->IsLocal)
    return;

  playerSetLocalEquipslot(player->LocalPlayerIndex, 0, state->PlayerStates[player->PlayerId].LastEquipslots[0]);
  playerSetLocalEquipslot(player->LocalPlayerIndex, 1, state->PlayerStates[player->PlayerId].LastEquipslots[1]);
  playerSetLocalEquipslot(player->LocalPlayerIndex, 2, state->PlayerStates[player->PlayerId].LastEquipslots[2]);
}

//--------------------------------------------------------------------------
void bankWeaponsTick(void)
{
  if (!MapConfig.State || !bankHasAccount) return;
  double xp = bankGetWeaponXP();
  if (bankWeaponXpNotification.Valid && bankWeaponXpNotification.Xp == xp) return;

  int level = getProficiencyFromXp(bankWeaponXpNotification.Xp);
  int nextLevel = getProficiencyFromXp(xp);
  int leveledUp = bankWeaponXpNotification.Valid && nextLevel > level;
  bankWeaponXpNotification.Xp = xp;
  bankWeaponXpNotification.Valid = 1;

  if (leveledUp) {
    snprintf(bankLevelUpBuf, sizeof(bankLevelUpBuf), "You have reached weapon proficiency %d", nextLevel + 1);
    pushSnack(0, bankLevelUpBuf, 120);
  }
}

//--------------------------------------------------------------------------
void bankConfigureWeaponAmmo(void)
{
  // native ammo-mod amounts are 32-bit integers indexed by weapon id
  int* ammoModAmounts = (int*)0x003982A8;

  int weaponId;
  for (weaponId = 0; weaponId < COUNT_OF(bankWeaponAmmoConfigs); ++weaponId) {
    const struct BankWeaponAmmoConfig* config = &bankWeaponAmmoConfigs[weaponId];
    if (!config->BaseAmmo) continue;

    struct GadgetDef* gadgetDef = weaponGetDef(weaponId, 0);
    gadgetDef->mpMaxAmmo = config->BaseAmmo;
    ammoModAmounts[weaponId] = config->AmmoModAmount;
  }
}

//--------------------------------------------------------------------------
void bankWeaponsInit(void)
{
  int i;

  memset(&bankWeaponProgressCache, 0, sizeof(bankWeaponProgressCache));
  memset(&bankWeaponXpNotification, 0, sizeof(bankWeaponXpNotification));
  memset(bankJumpAttackStates, 0, sizeof(bankJumpAttackStates));

  bankConfigureWeaponAmmo();

  // hooks
  POKE_U32(0x005DDF98, 0); // disable player ambient color affecting child mobys
  POKE_U8(0x00171b66, 1); // challenge mode
  HOOK_J_OP(0x00627600, &bankGetGadgetDamage, 0);
  HOOK_J_OP(0x00542078, &bankGetGadgetColor, 0);
  HOOK_J_OP(0x00541fd0, &bankGetOmegaModColor, 0);
  //HOOK_JAL(0x003F29AC, &bankGetArbiterSpeed);
  //POKE_U32(0x003F2984, 0x0240202D);
  HOOK_J(0x006299A8, &bankGetAlphaModCount);

  // pass the speed-mod count in s1 as a1; keep native vipers frame rounding
  HOOK_JAL_OP(0x0060F780, &bankGetGadgetRefireRate, 0x0220282D);
  POKE_U32(0x0060F77C, 0); // preserve gadget id; the native base-delay getter handles the alias
  POKE_U32(0x0060F810, 0); // skip native vipers speed-mod reduction
  POKE_U32(0x0060F8A4, 0); // skip native speed-mod reduction for other gadgets

  // weapon mobys maintain their own cooldowns; pass their owning player
  HOOK_JAL_OP(0x003F22D8, &bankGetB6RefireRate, 0x0220202D); // move a0, s1
  HOOK_JAL_OP(0x004051D8, &bankGetArbiterRefireRate, 0x0220202D); // move a0, s1
  HOOK_JAL_OP(0x00430D8C, &bankGetEmpRefireRate, 0x8E040030); // lw a0, 0x30(s0)

  // restore the same cooldown after equipping either weapon moby
  HOOK_JAL_OP(0x005DD924, &bankGetEquippedGadgetRefireRate, 0x0240202D); // move a0, s2
  HOOK_JAL_OP(0x005DD944, &bankGetEquippedGadgetRefireRate, 0x0240202D); // move a0, s2
  HOOK_JAL_OP(0x005DDB64, &bankGetEquippedGadgetRefireRate, 0x0240202D); // move a0, s2
  HOOK_JAL_OP(0x005DDB84, &bankGetEquippedGadgetRefireRate, 0x0240202D); // move a0, s2

  // mine reloads bypass the native refire getter; retain the doubled delay after detonation
  HOOK_JAL(0x004290D4, &bankGetGadgetBoxRefireRate);
  POKE_U32(0x004290DC, 0x1000000C); // branch to the delay doubling at 0x00429110
  POKE_U32(0x004290E0, 0x46000506); // mov.s f20, f0
  HOOK_JAL(0x0042A5E4, &bankGetGadgetBoxRefireRate);
  POKE_U32(0x0042A5EC, 0x1000000C); // branch to the reload timers at 0x0042A620
  POKE_U32(0x0042A5F0, 0x46000506); // mov.s f20, f0

  // flail attacks scale animation speed instead of using the firing cooldown
  HOOK_JAL_OP(0x0060084C, &bankGetFlailAnimationSpeed, 0);
  POKE_U32(0x00600854, 0x1000000B); // branch to the animation-target multiply at 0x00600884
  POKE_U32(0x00600858, 0); // skip the native speed-mod multiplier

  // add complete local jump-attack steps after the native state controller
  HOOK_JAL(0x0060E670, &bankUpdateFlailJumpAttack);

  HOOK_JAL_OP(0x003C9AD0, &bankGetMineLauncherNapalmDamage, 0x0280202D);
  POKE_U32(0x003C9AD8, 0x7A440010); POKE_U32(0x003C9ADC, 0x46000306);
  HOOK_JAL_OP(0x003C99BC, &bankGetMineLauncherMinibombDamage, 0x0280202D);
  POKE_U32(0x003C99C4, 0);

  HOOK_JAL_OP(0x003F6F5C, &bankGetB6NapalmDamage, 0x8E640090);
  POKE_U32(0x003F6F64, 0x7A840010); POKE_U32(0x003F6F68, 0x46000306);
  HOOK_JAL_OP(0x003F6DDC, &bankGetB6MinibombDamage, 0x8E640090);
  POKE_U32(0x003F6DE4, 0);

  HOOK_JAL_OP(0x003F55D4, &bankGetArbiterNapalmDamage, 0x8E2400A8);
  POKE_U32(0x003F55DC, 0x7A440010); POKE_U32(0x003F55E0, 0x46000306);
  HOOK_JAL_OP(0x003F56B4, &bankGetArbiterMinibombDamage, 0x8E2400A8);
  POKE_U32(0x003F56BC, 0);

  HOOK_JAL(0x003C9A44, &bankSpawnMinibombs);
  HOOK_JAL(0x003F573C, &bankSpawnMinibombs);
  HOOK_JAL(0x003F6E70, &bankSpawnMinibombs);

  // sniper shot radius
  POKE_U32(0x003FBC84, 0x3C024200);
  HOOK_JAL(0x003FBD3C, &bankGetSniperBeamHitAngle);
  HOOK_JAL(0x003FBDB8, &bankGetSniperBeamHitAngle);

  // fix arbiter explosion radius
  POKE_U32(0x003F595C, 0);
  POKE_U32(0x003F5760, 0x00028040);

  // hook HudAmmo XP bar
  POKE_U32(0x00552CD8, 0x10000013);
  HOOK_JAL(0x00552D28, &bankGetWeaponXpProgressFromGadgetBox);

  // disable randomize weapons on respawn
  POKE_U32(0x005E2B40, 0);
  HOOK_JAL(0x005e2b2c, &bankOnResurrectWeaponStripMe);
  HOOK_JAL(0x005e2b48, &bankOnResurrectGiveMeRandomWeapons);

  //HOOK_J_OP(0x00626d98, &bankGetGadgetMaxLevel, 0);
  //HOOK_J_OP(0x00626fb8, &bankGetGadgetMaxAmmo, 0);

  // clear inventory
  Player** players = playerGetAll();
  for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
    if (players[i] && players[i]->GadgetBox) {
      playerStripWeapons(players[i]);
      playerGiveWeapon(players[i]->GadgetBox, 17, 0, 0); // give cboots
      playerGiveWeapon(players[i]->GadgetBox, WEAPON_ID_HACKER_RAY, 0, 0); // give hacker ray
    }
  }
}
