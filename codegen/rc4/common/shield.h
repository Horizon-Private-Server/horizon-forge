#ifndef COMMON_SHIELD_H
#define COMMON_SHIELD_H

#include <tamtypes.h>
#include <libdl/moby.h>

#define SHIELD_OCLASS                          (0x4018)
#define SHIELD_MAX_COUNT                       (32)
#define SHIELD_COLOR_BRIGHTNESS                (2.0f)
#define SHIELD_OPACITY                         (0xFF)
// native alpha is fully opaque at 0x80; keep some tint away from the rim
#define SHIELD_CENTER_OPACITY                  (0x30)

enum ShieldState {
  SHIELD_STATE_OFF,
  SHIELD_STATE_ON,
};

enum ShieldBlockFlags {
  SHIELD_BLOCK_PLAYERS = (1 << 0),
  SHIELD_BLOCK_MOBS = (1 << 1),
  SHIELD_BLOCK_SHOTS = (1 << 2),
};

struct ShieldPVar
{
  u8 DefaultState; // ShieldState
  u8 BlockFlags; // ShieldBlockFlags
  u8 Reserved[2];
  u32 Color; // authored RGB, baked during export
};

void shieldSetCollision(int mode);
void shieldInit(void);

#endif // COMMON_SHIELD_H
