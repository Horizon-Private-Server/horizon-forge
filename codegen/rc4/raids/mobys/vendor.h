#ifndef RAIDS_VENDOR_H
#define RAIDS_VENDOR_H

#include <tamtypes.h>
#include <libdl/moby.h>
#include <libdl/math.h>
#include <libdl/time.h>
#include <libdl/player.h>
#include <libdl/math3d.h>

#define VENDOR_OCLASS                           (0x263A)
#define VENDOR_INTERACT_RADIUS                  (4)

enum VendorAnim
{
  VENDOR_ANIM_CLOSED = 0,
  VENDOR_ANIM_OPENING = 1,
  VENDOR_ANIM_ACTIVE = 2,
  VENDOR_ANIM_CLOSING = 3
};

void vendorStart(void);
void vendorInit(void);
int vendorGetBlockedButtons(Player* player);

#endif // RAIDS_VENDOR_H
