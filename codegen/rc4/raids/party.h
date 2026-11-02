#ifndef RAIDS_PARTY_H
#define RAIDS_PARTY_H

void partyDraw(void);
void partyTick(void);

// reset visibility on each map load
void partyInit(int showByDefault);
void partyCleanup(void);

#endif // RAIDS_PARTY_H
