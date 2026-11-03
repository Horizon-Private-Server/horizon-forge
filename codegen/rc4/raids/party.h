#ifndef RAIDS_PARTY_H
#define RAIDS_PARTY_H

#define PARTY_OVERLAY_WIDTH (160)
#define PARTY_OVERLAY_RIGHT (16)
#define PARTY_OVERLAY_MAP_TOP (110)
#define PARTY_OVERLAY_HEADER_HEIGHT (16)

void partyDraw(void);
void partyTick(void);

// reset visibility on each map load
void partyInit(int showByDefault);
void partyCleanup(void);

#endif // RAIDS_PARTY_H
