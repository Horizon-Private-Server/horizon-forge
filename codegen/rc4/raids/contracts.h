#ifndef RAIDS_CONTRACTS_H
#define RAIDS_CONTRACTS_H

#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/math.h>
#include <libdl/time.h>
#include <libdl/player.h>
#include <libdl/math3d.h>

void contractsDrawHud(float x, float y);
void contractsDrawRewardPopup(void);
void contractsFrameTick(void);
void contractsTick(void);
void contractsInit(void);
void contractsCleanup(void);

#endif // RAIDS_CONTRACTS_H
