#ifndef RAIDS_ANNOUNCERS_H
#define RAIDS_ANNOUNCERS_H

#include <libdl/player.h>

void announcersInit(void);
void announcersTick(void);
void announcersCleanup(void);
void announcersOnMobKilled(int playerId, int source);
void announcersOnPlayerDied(Player* player);
void announcersOnCheckpoint(int index, int initial);
void announcersBeforeDialog(void);

#endif // RAIDS_ANNOUNCERS_H
