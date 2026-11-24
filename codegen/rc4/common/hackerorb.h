#ifndef COMMON_HACKERORB_H
#define COMMON_HACKERORB_H

#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/math.h>
#include <libdl/time.h>
#include <libdl/player.h>
#include <libdl/math3d.h>

// custom setting appended after the base orb pvars
#define HACKERORB_PVAR_UNWIND_WHEN_INTERRUPTED_OFFSET 0x130

enum HackerorbState {
	HACKERORB_STATE_CAPTURE_IN_PROGRESS = 1,
	HACKERORB_STATE_UNCAPTURE_IN_PROGRESS = 2,
	HACKERORB_STATE_CAPTURED = 4,
	HACKERORB_STATE_UNCAPTURED = 5,
	HACKERORB_STATE_DEACTIVATED = 6,
};

enum HackerorbEventType {
	HACKERORB_EVENT_SPAWN,
  HACKERORB_EVENT_SET_STATE,
};

struct Guber* hackerorbGetGuber(Moby* moby);
int hackerorbHandleEvent(Moby* moby, GuberEvent* event);
void hackerorbInit(void);

#endif // COMMON_HACKERORB_H
