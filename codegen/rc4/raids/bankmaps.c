#include <libdl/game.h>
#include <libdl/net.h>
#include <libdl/stdio.h>
#include <libdl/string.h>
#include "bank.h"
#include "game.h"
#include "utils.h"
#include "common.h"

//--------------------------------------------------------------------------
void bankRequestMapStats(char* mapFilename, char* mapName, struct RaidsBankMapStats* dest, int missionType)
{
  RaidsPlayerBank_t* localBank = bankGetLocalBank();
  if (!localBank) return;
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;

  struct RaidsBankGetMapStatsRequest msg = {
    .ResponseAddress = (u32)dest,
    .ChallengesCount = dest->ChallengesCount,
    .CollectiblesCount = dest->CollectiblesCount,
    .MissionType = missionType
  };

  safe_strcpy(msg.MapFilename, mapFilename, sizeof(msg.MapFilename));
  safe_strcpy(msg.MapName, mapName, sizeof(msg.MapName));
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_RAIDS_GET_MAP_STATS_REQUEST, sizeof(msg), &msg);
}

//--------------------------------------------------------------------------
void bankSendMapStats(struct RaidsBankMapStats* mapStats)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;
  if (!mapStats || mapStats->Invalid || !mapStats->MapFilename[0]) return;

  struct RaidsBankSetMapStatsRequest msg;
  msg.ChallengesCount = mapStats->ChallengesCount;
  msg.ChallengesMask = mapStats->ChallengesMask;
  msg.CollectiblesCount = mapStats->CollectiblesCount;
  msg.CollectiblesMask = mapStats->CollectiblesMask;
  safe_strcpy(msg.MapFilename, mapStats->MapFilename, sizeof(msg.MapFilename));
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_RAIDS_SET_MAP_STATS_REQUEST, sizeof(msg), &msg);
  DPRINTF("sent map stats\n");
}

//--------------------------------------------------------------------------
void bankSendMapMobMetadata(int mobOClass, int difficultyStars)
{
  void* connection = netGetLobbyServerConnection();
  if (!connection) return;
  if (!isInGame() || !missionIsActive()) return;
  if (!MapConfig.State) return;
  if (!MapConfig.State->CurrentMapDef) return;

  struct RaidsBankUpdateMapMetadataRequest msg = {
    .AddMobOClass = mobOClass,
    .AddMobOClassAtDifficulty = difficultyStars
  };
  safe_strcpy(msg.MapFilename, MapConfig.State->CurrentMapDef->Filename, sizeof(msg.MapFilename));
  netSendCustomAppMessage(NET_DELIVERY_CRITICAL, connection, NET_LOBBY_CLIENT_INDEX, CUSTOM_MSG_ID_RAIDS_UPDATE_MAP_METADATA_REQUEST, sizeof(msg), &msg);
  DPRINTF("bankSendMapMobMetadata\n");
}
