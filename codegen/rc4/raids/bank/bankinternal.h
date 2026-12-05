#ifndef RAIDS_BANK_INTERNAL_H
#define RAIDS_BANK_INTERNAL_H

#include "bank/bank.h"

// shared local state
extern RaidsPlayerBank_t bankLocalBank;
extern char bankLevelUpBuf[64];
void bankUpdateLocalState(Player* player);

// account progression
extern int bankHasAccount;
void bankAccountTick(void);
void bankAccountInit(void);
void bankAccountCleanup(void);

// suppress notifications while replaying local rewards after a server claim
extern int bankProgressionRewardsSuppressed;
void bankProgressionReward(int kind, u64 amount);

// classes
extern int bankHasEquippedClassProgress;
void bankClassesTick(void);
void bankClassesInit(void);
void bankClassesCleanup(void);
int bankClassCanUseItem(RaidsPlayerClassProgress_t* playerClass, RaidsInventoryItem_t* item, int level, int playerId);

// inventory
extern int bankHasEquippedInventory;
extern u32 bankRarityColors[];
void bankInventoryInit(void);
void bankInventoryCleanup(void);

// weapons
void bankWeaponsTick(void);
void bankWeaponsInit(void);
void bankTickPlayer(Player* player);

#endif // RAIDS_BANK_INTERNAL_H
