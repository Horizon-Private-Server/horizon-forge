#ifndef RAIDS_AMMOCRATE_H
#define RAIDS_AMMOCRATE_H

#include <libdl/guber.h>
#include <libdl/moby.h>

#define AMMOCRATE_OCLASS (0x01FF)

enum AmmoCrateState
{
  AMMOCRATE_STATE_OFF,
  AMMOCRATE_STATE_ON,
  AMMOCRATE_STATE_RESET
};

enum AmmoCrateEvent
{
  AMMOCRATE_EVENT_BREAK = 1,
  AMMOCRATE_EVENT_SET_STATE
};

struct AmmoCratePVar
{
  float RespawnSeconds;
  int AmmoDropCount;
  char DefaultState;
  char Pad[3];
  int Broken;
  int BreakTime;
  int BreakPending;
  int Cycle;
};

void ammocrateBroadcastNewState(Moby* moby, enum AmmoCrateState state);
struct Guber* ammocrateGetGuber(Moby* moby);
int ammocrateHandleEvent(Moby* moby, GuberEvent* event);
void ammocrateInit(void);

#endif // RAIDS_AMMOCRATE_H
