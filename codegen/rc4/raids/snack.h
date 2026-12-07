#ifndef RAIDS_SNACK_H
#define RAIDS_SNACK_H

void snackPush(char* string, int ticksAlive, int localPlayerIdx);
void snackDraw(void);
void snackTick(void);
void snackInit(void);

#endif // RAIDS_SNACK_H
