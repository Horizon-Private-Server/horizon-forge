#ifndef RAIDS_PARTY_H
#define RAIDS_PARTY_H

#include "window.h"

#define PARTY_OVERLAY_WIDTH (164)
#define PARTY_OVERLAY_RIGHT (16)
#define PARTY_OVERLAY_MAP_TOP (110)
#define PARTY_OVERLAY_HEADER_HEIGHT (16)
#define PARTY_OVERLAY_ROW_HEIGHT (24)

// shared two-line member layout for the overlay and title preview
// className is the display title; classLevel is the full progression level (0-30)
void partyDrawMember(Window_t* window, float x, float y, float width, char* name, u32 nameColor,
  int heroLevel, char* className, int classLevel, int title, char* activity);
void partyDraw(void);
void partyTick(void);

// reset visibility on each map load
void partyInit(int showByDefault);
void partyCleanup(void);

#endif // RAIDS_PARTY_H
