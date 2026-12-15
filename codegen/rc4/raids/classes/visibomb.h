/***************************************************
 * FILENAME :    visibomb.h
 *
 * DESCRIPTION :
 *      Guided Arbiter rockets and player camera control.
 */

#ifndef RAIDS_VISIBOMB_H
#define RAIDS_VISIBOMB_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <libdl/player.h>

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
void visibombResetPlayer(Player* player);
void visibombTick(void);
void visibombInit(void);

#endif // RAIDS_VISIBOMB_H
