#include "bank/bankinternal.h"
#include "game.h"
#include "utils.h"

//--------------------------------------------------------------------------
RaidsInventoryItem_t* bankGetEquippedBadgeFromGadgetBox(GadgetBox* gbox)
{
  RaidsPlayerEquippedInventory_t* inventory = bankGetEquippedFromGadgetBox(gbox);
  if (!inventory) return NULL;
  if (!bankItemIsBadge(&inventory->Badge)) return NULL;

  return &inventory->Badge;
}

//--------------------------------------------------------------------------
RaidsInventoryItem_t* bankGetLocalEquippedBadge(void)
{
  RaidsInventoryItem_t* badge = &bankLocalBank.EquippedInventory.Badge;
  if (badge->Type != RAIDS_ITEM_BADGE) return NULL;

  return badge;
}

//--------------------------------------------------------------------------
float bankGetEquippedBadgeEffectStrength(int playerId, enum RaidsBadgeType effect)
{
  struct RaidsState* state = MapConfig.State;
  if (!state) return 0;

  RaidsInventoryItem_t* badge = &state->PlayerStates[playerId].Inventory.Badge;
  if (!badge || badge->Type != RAIDS_ITEM_BADGE) return 0;

  int i;
  for (i = 0; i < BANK_BADGE_EFFECT_COUNT; ++i) {
    if (badge->BadgeData.Effects[i] == effect)
      return badge->BadgeData.EffectStrength[i] / 255.0;
  }

  return 0;
}
