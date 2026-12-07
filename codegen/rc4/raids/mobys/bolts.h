#ifndef RAIDS_BOLTS_H
#define RAIDS_BOLTS_H

#include <tamtypes.h>
#include <libdl/math3d.h>

void boltsInit(void);
void boltsSpawnReward(VECTOR position, u32 amount, int difficulty);
void boltsPayoutForWorldHop(void);

#endif // RAIDS_BOLTS_H
