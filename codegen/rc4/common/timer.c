/***************************************************
 * FILENAME :		timer.c
 *
 * DESCRIPTION :
 * 		Handles logic for the timers.
 */

#include <tamtypes.h>

#include <libdl/game.h>
#include <libdl/graphics.h>
#include <libdl/moby.h>
#include <libdl/patch.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include "common.h"
#include "maputils.h"
#include "timer.h"
#include "window.h"

#if CONTROLLER
#include "controller.h"
#endif

#if RAIDS
#include "utils.h"
#endif

int timerStarted = 0;
int timerDrawQueueCount = 0;
Moby* timerDrawQueueMobys[TIMER_MAX_DRAW_QUEUE] = {};
gfxDrawFuncDef timerDrawQueueCallbacks[TIMER_MAX_DRAW_QUEUE] = {};

//--------------------------------------------------------------------------
int timerCanDraw(void)
{
  if (!timerStarted || !isInGame() || gameHasEnded()
      || gameIsAnyStartMenuOpen() || PATCH_POINTERS_PATCHMENU)
    return 0;

#if RAIDS
  if (MapConfig.State && MapConfig.State->MenuOpen != RAIDS_CUSTOM_MENU_NONE)
    return 0;
#endif

  return 1;
}

//--------------------------------------------------------------------------
void timerQueueDraw(Moby* moby, gfxDrawFuncDef callback)
{
  if (timerDrawQueueCount >= TIMER_MAX_DRAW_QUEUE) return;

  timerDrawQueueMobys[timerDrawQueueCount] = moby;
  timerDrawQueueCallbacks[timerDrawQueueCount] = callback;
  timerDrawQueueCount++;
}

//--------------------------------------------------------------------------
int timerGetRemainingMsAtTime(struct TimerPVar* pvars, u32 time)
{
  if (pvars->State.LastState == TIMER_STATE_PAUSED)
    return pvars->State.Duration;

  if (pvars->State.LastState != TIMER_STATE_ON)
    return 0;

  u32 elapsed = time - pvars->State.StartTime;
  // wait if the shared start time is slightly ahead of this client
  if ((int)elapsed < 0) return pvars->State.Duration;

  return elapsed >= (u32)pvars->State.Duration ? 0 : pvars->State.Duration - elapsed;
}

//--------------------------------------------------------------------------
int timerGetRemainingMs(struct TimerPVar* pvars)
{
  return timerGetRemainingMsAtTime(pvars, gameGetTime());
}

//--------------------------------------------------------------------------
void timerSetState(Moby* moby, int state, u32 time)
{
  if (!moby || mobyIsDestroyed(moby) || moby->OClass != TIMER_OCLASS || !moby->PVar || moby->State == state)
    return;

  // defer controller timing to the state change handler
  struct TimerPVar* pvars = (struct TimerPVar*)moby->PVar;
  pvars->State.StateChangeTime = time;
  pvars->State.PendingState = state;
  mobySetState(moby, state, -1);
}

//--------------------------------------------------------------------------
void timerOnStateChanged(Moby* moby)
{
  struct TimerPVar* pvars = (struct TimerPVar*)moby->PVar;

  // use the controller's timestamp when it supplied this state
  u32 time = pvars->State.PendingState == moby->State ? pvars->State.StateChangeTime : (u32)gameGetTime();
  pvars->State.PendingState = -1;
  int previousState = pvars->State.LastState;
  int remaining = timerGetRemainingMsAtTime(pvars, time);

  // clamp state
  int state = moby->State;
  if ((state < TIMER_STATE_OFF || state > TIMER_STATE_PAUSED) && state != TIMER_STATE_COMPLETED) {
    state = TIMER_STATE_OFF;
    mobySetState(moby, state, -1);
  }

  // update state
  pvars->State.Initialized = 1;
  pvars->State.LastState = state;

  switch (moby->State)
  {
    case TIMER_STATE_ON:
    {
      // resume paused countdown or start the full duration
      if (previousState != TIMER_STATE_PAUSED)
        pvars->State.Duration = pvars->TimeMs > 0 ? pvars->TimeMs : 0;
      pvars->State.StartTime = time;
      break;
    }
    case TIMER_STATE_PAUSED:
    {
      // freeze remaining time or start paused at the full duration
      if (previousState == TIMER_STATE_ON)
        pvars->State.Duration = remaining;
      else if (previousState != TIMER_STATE_PAUSED)
        pvars->State.Duration = pvars->TimeMs > 0 ? pvars->TimeMs : 0;
      break;
    }
    case TIMER_STATE_OFF:
    {
      // cancel countdown
      pvars->State.Duration = 0;
      break;
    }
    case TIMER_STATE_COMPLETED:
    {
      pvars->State.Duration = 0;
#if CONTROLLER
      // activate the controller on its owner
      Moby* controller = pvars->OnFinishedControllerMoby;
      if (controller && !mobyIsDestroyed(controller) && controller->PVar
          && controller->OClass == CONTROLLER_OCLASS && controllerAmIOwner(controller)) {
        controllerSetTriggerMoby(controller, moby);
        controllerBroadcastNewState(controller, CONTROLLER_STATE_ACTIVATED);
      }
#endif
      break;
    }
  }
}

//--------------------------------------------------------------------------
void timerDrawMoby(Moby* moby)
{
  if (!moby || mobyIsDestroyed(moby) || !moby->PVar)
    return;

  struct TimerPVar* pvars = (struct TimerPVar*)moby->PVar;
  if (!pvars->DrawTimer || !pvars->State.Initialized
      || (moby->State != TIMER_STATE_ON && moby->State != TIMER_STATE_PAUSED))
    return;

  // round up so zero appears only when the countdown expires
  int remaining = timerGetRemainingMs(pvars);
  int seconds = remaining / 1000 + (remaining % 1000 != 0);
  char text[24];
  snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);

  // draw countdown
  float textSize = pvars->TextSize > 0 ? pvars->TextSize : 1;
  int alignment = pvars->Alignment <= TEXT_ALIGN_BOTTOMRIGHT ? pvars->Alignment : TEXT_ALIGN_TOPCENTER;
  Window_t window;
  windowCreate(&window, pvars->PosX, pvars->PosY, 0, 0, 1, 1, TEXT_ALIGN_TOPLEFT);
  windowDrawText(&window, TEXT_ALIGN_TOPLEFT, 0, 0, textSize, 0x80FFFFFF, text, -1, alignment);

  // draw label above countdown
  if (pvars->Label && pvars->Label[0])
    windowDrawText(&window, TEXT_ALIGN_TOPLEFT, 0, -16 * textSize, textSize, 0x80FFFFFF, pvars->Label, -1, alignment);
}

//--------------------------------------------------------------------------
void timerUpdate(Moby* moby)
{
  struct TimerPVar* pvars = (struct TimerPVar*)moby->PVar;

  if (!timerStarted || !isInGame() || gameHasEnded())
    return;

  // detect when state was changed
  if (!pvars->State.Initialized || (moby->Triggers & 1) == 0 || pvars->State.LastState != moby->State) {
    timerOnStateChanged(moby);
    moby->Triggers |= 1;
  }

  // finish countdown
  if (moby->State == TIMER_STATE_ON && !timerGetRemainingMs(pvars))
    mobySetState(moby, TIMER_STATE_COMPLETED, -1);

  // queue draw function
  if (pvars->DrawTimer && (moby->State == TIMER_STATE_ON || moby->State == TIMER_STATE_PAUSED))
    timerQueueDraw(moby, &timerDrawMoby);
}

//--------------------------------------------------------------------------
void timerDraw(void)
{
  int canDraw = timerCanDraw();

  // draw callbacks
  while (timerDrawQueueCount > 0) {
    --timerDrawQueueCount;
    Moby* moby = timerDrawQueueMobys[timerDrawQueueCount];
    gfxDrawFuncDef callback = timerDrawQueueCallbacks[timerDrawQueueCount];
    if (canDraw && callback && moby) callback(moby);

    timerDrawQueueCallbacks[timerDrawQueueCount] = NULL;
  }
}

//--------------------------------------------------------------------------
void timerStart(void)
{
  timerStarted = 1;
}

//--------------------------------------------------------------------------
void timerInit(void)
{
  // set update functions
  Moby* moby = mobyListGetStart();
  while ((moby = mobyFindNextByOClass(moby, TIMER_OCLASS)))
  {
    if (!mobyIsDestroyed(moby) && moby->PVar) {
      struct TimerPVar* pvars = (struct TimerPVar*)moby->PVar;

      // update references
      pvars->OnFinishedControllerMoby = mobyGetFromIdxOrNull((int)pvars->OnFinishedControllerMoby);
      pvars->Label = pvars->Label ? (char*)pvars + (u32)pvars->Label : "";

      // reset state
      memset(&pvars->State, 0, sizeof(pvars->State));
      pvars->State.LastState = -1;
      pvars->State.PendingState = -1;

      // set update function
      moby->PUpdate = &timerUpdate;
      moby->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;

      // set default state
      int state = pvars->DefaultState;
      if ((state < TIMER_STATE_OFF || state > TIMER_STATE_PAUSED) && state != TIMER_STATE_COMPLETED)
        state = TIMER_STATE_OFF;
        
      mobySetState(moby, state, -1);
    }

    ++moby;
  }
}
