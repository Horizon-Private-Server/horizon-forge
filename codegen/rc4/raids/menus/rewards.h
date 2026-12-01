/***************************************************
 * FILENAME :    rewards.h
 *
 * DESCRIPTION :
 *      Shared fading payout notification for local rewards.
 */

#ifndef RAIDS_REWARDS_H
#define RAIDS_REWARDS_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <tamtypes.h>

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
// defers the popup while menus are open; a new payout replaces the displayed one
// title is copied (up to 31 characters); NULL or empty uses the default payout title
void rewardsShowPopup(u32 bolts, u64 heroXp, double weaponXp, u64 dreadpoints, const char* title);
void rewardsDrawPopup(void);
void rewardsInit(void);

#endif // RAIDS_REWARDS_H
