#ifndef COMMON_TIMER_H
#define COMMON_TIMER_H

#include <tamtypes.h>
#include <libdl/moby.h>

#define TIMER_OCLASS                         (0x4017)
#define TIMER_MAX_DRAW_QUEUE                 (16)

enum TimerState {
  TIMER_STATE_OFF,
  TIMER_STATE_ON,
  TIMER_STATE_PAUSED,
  TIMER_STATE_COMPLETED = 127,
};

struct TimerRuntimeState
{
  int Initialized;
  u32 StartTime;
  int Duration;
  int LastState;
  u32 StateChangeTime;
  int PendingState;
};

struct TimerPVar
{
  char DefaultState;
  char DrawTimer;
  u8 Alignment;
  char _pad;
  int TimeMs;
  Moby* OnFinishedControllerMoby;
  short PosX;
  short PosY;
  float TextSize;
  char* Label;
  struct TimerRuntimeState State;
};

int timerGetRemainingMs(struct TimerPVar* pvars);
void timerSetState(Moby* moby, int state, u32 time);
void timerDraw(void);
void timerStart(void);
void timerInit(void);

#endif // COMMON_TIMER_H
