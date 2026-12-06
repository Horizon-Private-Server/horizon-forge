/***************************************************
 * FILENAME :    stats.h
 *
 * DESCRIPTION :
 *      Persistent map-defined integer values for the local account.
 */

#ifndef RAIDS_STATS_H
#define RAIDS_STATS_H

//--------------------------------------------------------------------------
// includes
//--------------------------------------------------------------------------
#include <tamtypes.h>

//--------------------------------------------------------------------------
// defines
//--------------------------------------------------------------------------
#define RAIDS_MAX_STATS (16)
#define RAIDS_STAT_KEY_SIZE (32)
#define RAIDS_STAT_NAME_SIZE (64)

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct RaidsStatDef
{
  char StorageKey[RAIDS_STAT_KEY_SIZE];
  char Name[RAIDS_STAT_NAME_SIZE];
  u8 TrackInDzo;
};

// offsets are relative to the map's extra-data buffer
struct RaidsStatDisplayDef
{
  u16 NameOffset;
  u16 StorageKeyOffset;
  u8 TrackInDzo;
  u8 Reserved;
};

//--------------------------------------------------------------------------
// globals
//--------------------------------------------------------------------------
extern int mapStatCount;
extern const char mapStatMapDisplayName[64];
extern struct RaidsStatDef mapStatDefs[RAIDS_MAX_STATS];

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
// supports ControllerCounterUpdateType set/add/subtract/max/min; overflow saturates
// early updates are queued until the baseline arrives, up to 128 pending updates
// unless disabled, DZO receives only gameplay operations, never server lifetime snapshots
// add/subtract use the requested delta, max/min use the record, and explicit set overwrites
int statsUpdate(int statIdx, int op, s32 value);

// returns false until the lifetime baseline has arrived from the server
int statsGetValue(int statIdx, s32* value, s32* initialValue);

// world hops must wait for map-owned fetch replies and queued updates
int statsHasPendingLoad(void);

// starts or replaces the single map read; storage keys are copied
int statsRequestMapValues(const char* mapFilename, const char* storageKeys[], int count);

// returns live values for the loaded map, or fetched values for another map
int statsGetMapValue(int statIdx, s32* value);

// stops further pages while allowing an outstanding reply to finish
void statsCancelMapValues(void);

void statsInit(void);
void statsTick(void);
void statsCleanup(void);

#endif // RAIDS_STATS_H
