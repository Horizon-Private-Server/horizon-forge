/***************************************************
 * FILENAME :    bankconsumables.h
 *
 * DESCRIPTION :
 *      Consumable purchases, activation and timed effects.
 */

#ifndef RAIDS_BANK_CONSUMABLES_H
#define RAIDS_BANK_CONSUMABLES_H

#include "bank/bank.h"

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define RAIDS_CONSUMABLE_DURATION_MS (30 * 60 * 1000)
#define RAIDS_CONSUMABLE_MAX_DURATION_MS (2 * 60 * 60 * 1000)

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
enum RaidsConsumableAction
{
  RAIDS_CONSUMABLE_BUY = 0,
  RAIDS_CONSUMABLE_ACTIVATE,
  RAIDS_CONSUMABLE_GET_STATUS,
};

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
// maps an inventory item id to a consumable index, or -1 for unknown items
int bankGetConsumableType(int itemType);
int bankItemIsConsumable(RaidsInventoryItem_t* item);
u32 bankGetConsumableRemainingMs(int itemType);
char* bankGetConsumableDescription(int type);
u32 bankGetConsumableCount(int type);
int bankCanConsume(int type);
int bankGetHasConsumables(void);
int bankConsumableActionPending(void);
// purchases validate and spend locally using the catalog price; pass zero for other actions
int bankConsumableAction(int action, u32 argument, u32 price);
void bankRequestConsumables(void);
void bankConsumablesTick(void);
void bankConsumablesInit(void);

#endif // RAIDS_BANK_CONSUMABLES_H
