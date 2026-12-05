#ifndef _FORGE_RC4_COMMON_H_
#define _FORGE_RC4_COMMON_H_

#include <tamtypes.h>
#include <libdl/gamesettings.h>
#include <libdl/graphics.h>
#include <libdl/math3d.h>

/*
 * Fixed pointers to patch container for use by external modules.
 */
#define PATCH_INTEROP (*(PatchInterop_t **)0x000CFFC0)
#define PATCH_DZO_INTEROP_FUNCS (*(DzoInteropFunctions_t **)0x000CFFC4)
#define PATCH_POINTERS_SPECTATE (*(u8 *)(0x000CFFC0 + 8))
#define PATCH_POINTERS_PATCHMENU (*(u8 *)(0x000CFFC0 + 9))
#define PATCH_POINTERS_SCOREBOARD (*(u8 *)(0x000CFFC0 + 10))
#define PATCH_POINTERS_QUICKCHAT (*(u8 *)(0x000CFFC0 + 11))
#define DZO_MAPLOADER_WAD_BUFFER ((void *)0x02100000)

struct CustomMapDef;

typedef void (*SendCustomCommandToClientFunc_t)(int id, int size, void *data);
typedef void (*SetSpectateFunc_t)(int localPlayerIndex, int spectatePlayerOrDisable);
typedef int (*GetCustomMapDefCountFunc_t)(void);
typedef struct CustomMapDef *(*GetCustomMapDefFunc_t)(int index);
typedef int (*ReadCustomMapExtraDataFunc_t)(char *mapFilename, void *buffer, int bufferSize, int customModeId);
typedef void (*RefreshCustomMapDefsFunc_t)(void);
typedef void (*HopToCustomMapFunc_t)(struct CustomMapDef *def);

/*
 *       Function that reads the custom map extra data from the usb drive for the current game mode.
 *      Returns 1 on success, 0 on failure.
 */
typedef int (*ReadExtraData_f)(void *dst, int len);

typedef struct PatchConfig
{
	char framelimiter;
	char enableGamemodeAnnouncements;
	char enableSpectate;
	char enableSingleplayerMusic;
	char levelOfDetail;
	char enablePlayerStateSync;
	char disableAimAssist;
	char enableFpsCounter;
	char disableCircleToHackerRay;
	char disableScavengerHunt;
	char disableCameraShake;
	char minimapScale;
	char minimapBigZoom;
	char minimapSmallZoom;
	char enableFusionReticule;
	char playerFov;
	char preferredGameServer;
	char fixedCycleOrder;
	char enableSingleTapChargeboot;
	char enableInGameScoreboard;
	char enableNPSLagComp;
	char enableFastLoad;
	char levelOfDetailMobs;

#if TWEAKERS
	char characterTweakers[1 + 7 * 2];
#endif
} PatchConfig_t;

typedef struct SurvivalConfig
{
	u8 gambit;
} SurvivalConfig_t;

enum FixedCycleOrderMode
{
	FIXED_CYCLE_ORDER_OFF = 0,
	FIXED_CYCLE_ORDER_MAG_FUS_B6 = 1,
	FIXED_CYCLE_ORDER_MAG_B6_FUS = 2,
	FIXED_CYCLE_ORDER_COUNT = 3
};

enum PayloadContestMode
{
	PAYLOAD_CONTEST_OFF,
	PAYLOAD_CONTEST_SLOW,
	PAYLOAD_CONTEST_STOP
};

typedef struct UpdateGameStateRequest
{
	char TeamsEnabled;
	char PADDING;
	short Version;
	int RoundNumber;
	int TeamScores[GAME_MAX_PLAYERS];
	char ClientIds[GAME_MAX_PLAYERS];
	char Teams[GAME_MAX_PLAYERS];
} UpdateGameStateRequest_t;

typedef struct CustomGameModeStats
{
	u8 Payload[1024 * 6];
} __attribute__((aligned(16))) CustomGameModeStats_t;

typedef struct SetNameOverridesMessage
{
	int AccountIds[10];
	char Names[10][16];
} SetNameOverridesMessage_t;

typedef struct PayloadConfig
{
	u8 contestMode;
} PayloadConfig_t;

typedef struct TrainingConfig
{
	u8 type;
	u8 variant;
	u8 aggression;
	u8 opt3;
} TrainingConfig_t;

typedef struct HNSConfig
{
	u8 hideStageTime;
} HNSConfig_t;

typedef struct ForgeCgmConfig
{
	u8 params[4];
} ForgeCgmConfig_t;

typedef struct PatchGameConfig
{
	char customModeId;
	// char prWeatherId;
	char grInputRestriction;
	char grNoPacks;
	char grV2s;
	char grNoSpawnImmunity;
	// char prMirrorWorld;
	char grNoHealthBoxes;
	char grVampire;
	char grHalfTime;
	char grOvertime;
	char grBetterHills;
	char grBetterFlags;
	char grHealthBars;
	char grNoNames;
	char grNoInvTimer;
	char grNoPickups;
	char grFusionShotsAlwaysHit;
	char grNoSniperHelpers;
	char grCqPersistentCapture;
	char grCqDisableTurrets;
	char grCqDisableUpgrades;
	char grNewPlayerSync;
	char grLagjump;
	char grNoFusionADS;
	char grRespawnOverride;
	char grFogOfWarRadar;
	char grRadarShortDistance;
	char grInstantDeath;
	// char prPlayerSize;
	char prRotatingWeapons;
	char prHeadbutt;
	char prHeadbuttFriendlyFire;
	char prChargebootForever;
	char drFreecam;
	char drNoRank;
	char drLevelReload;
	PayloadConfig_t payloadConfig;
	TrainingConfig_t trainingConfig;
	HNSConfig_t hnsConfig;
	SurvivalConfig_t survivalConfig;
	ForgeCgmConfig_t forgeCgmConfig;
} PatchGameConfig_t;

typedef struct PatchStateContainer
{
	PatchConfig_t *Config;
	PatchGameConfig_t *GameConfig;
	int UpdateGameState;
	UpdateGameStateRequest_t GameStateUpdate;
	int UpdateCustomGameStats;
	CustomGameModeStats_t *CustomGameStats;
	GameSettings GameSettingsAtStart;
	int CustomGameStatsSize;
	int ClientsReadyMask;
	int AllClientsReady;
	int VoteToEndPassed;
	int HalfTimeState;
	int OverTimeState;
	SetNameOverridesMessage_t LobbyNameOverrides;
	int SelectedCustomMapId;
	int SelectedCustomMapChanged;
	ReadExtraData_f ReadExtraDataFunc;
} PatchStateContainer_t;

typedef struct PatchInterop
{
	PatchConfig_t *Config;
	PatchGameConfig_t *GameConfig;
	char Client;
	char Month;
	SetSpectateFunc_t SetSpectate;
	char *MapLoaderFilename;
	GetCustomMapDefCountFunc_t GetCustomMapDefCount;
	GetCustomMapDefFunc_t GetCustomMapDef;
	ReadCustomMapExtraDataFunc_t ReadCustomMapExtraData;
	RefreshCustomMapDefsFunc_t RefreshCustomMapDefs;
	HopToCustomMapFunc_t HopToCustomMap;
	PatchStateContainer_t *PatchStateContainer;
	int *ClientLatency;
} PatchInterop_t;

enum DzoMusicTrackOperation {
  DZO_MUSIC_FETCH = 0, DZO_MUSIC_PLAY = 1, DZO_MUSIC_PAUSE = 2,
  DZO_MUSIC_SEEK = 3, DZO_MUSIC_RESTART = 4, DZO_MUSIC_STOP = 5
};

enum DzoMusicTrackState {
  DZO_MUSIC_STOPPED = 0, DZO_MUSIC_LOADING = 1,
  DZO_MUSIC_PLAYING = 2, DZO_MUSIC_PAUSED = 3
};

typedef struct DzoMusicTrackStatus {
  volatile int Ready; // Set to 1 by DZO after the snapshot is written.
  int State;
  int IsPlaying;
  int TrackId; // -1 when stopped; paused tracks retain their ID.
  int PositionMs;
  unsigned int LoopCount;
} DzoMusicTrackStatus_t;

// Fetch: keep Status alive until Ready becomes 1; one outstanding request per buffer.
// Poll Ready on subsequent ticks. Other operations ignore Status.
typedef struct DzoCommandManageMusicTrack {
  int Operation;
  int TrackId;
  int PositionMs;
  int DurationMs; // -1: preserve on resume; new/restarted track is unlimited. 0: unlimited.
  int FadeMs;     // -1: existing exponential fade. 0: immediate. Positive: linear milliseconds.
  int LoopEnabled;
  DzoMusicTrackStatus_t* Status;
  float Volume; // Play/Restart multiplier in [0, 1]. Set explicitly to 1 for full volume.
} DzoCommandManageMusicTrack_t;

typedef char DzoMusicCommandSizeCheck[(sizeof(void*) != 4 || sizeof(DzoCommandManageMusicTrack_t) == 32) ? 1 : -1];
typedef char DzoMusicStatusSizeCheck[(sizeof(DzoMusicTrackStatus_t) == 24) ? 1 : -1];
typedef void (*ManageMusicTrackFunc_t)(const DzoCommandManageMusicTrack_t* command);

typedef struct DzoInteropFunctions
{
  SendCustomCommandToClientFunc_t SendCustomCommandToClient;
  ManageMusicTrackFunc_t ManageMusicTrack; // Requires the music-capable DZO patch.
} DzoInteropFunctions_t;

typedef struct CustomMapDef
{
	int Version;
	int CustomModeExtraDataMask;
	short ShrubMinRenderDistance;
	short Subsort;
	char BaseMapId;
	char ForcedCustomModeId;
	char Name[32];
	char Filename[48];
} CustomMapDef_t;

enum CHARACTER_TWEAKER_ID
{
	CHARACTER_TWEAKER_HEAD_SCALE,
	CHARACTER_TWEAKER_UPPER_TORSO_SCALE,
	CHARACTER_TWEAKER_LEFT_ARM_SCALE,
	CHARACTER_TWEAKER_RIGHT_ARM_SCALE,
	CHARACTER_TWEAKER_LEFT_LEG_SCALE,
	CHARACTER_TWEAKER_RIGHT_LEG_SCALE,
	CHARACTER_TWEAKER_TOGGLE,
	CHARACTER_TWEAKER_LOWER_TORSO_SCALE,

	CHARACTER_TWEAKER_HEAD_POS,
	CHARACTER_TWEAKER_UPPER_TORSO_POS,
	CHARACTER_TWEAKER_LOWER_TORSO_POS,
	CHARACTER_TWEAKER_LEFT_ARM_POS,
	CHARACTER_TWEAKER_RIGHT_ARM_POS,
	CHARACTER_TWEAKER_LEFT_LEG_POS,
	CHARACTER_TWEAKER_RIGHT_POS,

	CHARACTER_TWEAKER_COUNT
};

enum CUSTOM_MODE_ID
{
	CUSTOM_MODE_NONE = 0,
	CUSTOM_MODE_1000_KILLS,
	CUSTOM_MODE_GUN_GAME,
	CUSTOM_MODE_INFECTED,
	// CUSTOM_MODE_INFINITE_CLIMBER,
	CUSTOM_MODE_PAYLOAD,
	CUSTOM_MODE_SEARCH_AND_DESTROY,
	CUSTOM_MODE_SURVIVAL,
	CUSTOM_MODE_TEAM_DEFENDER,
	CUSTOM_MODE_TRAINING,
	// CUSTOM_MODE_BENCHMARK,
	CUSTOM_MODE_HNS,
	CUSTOM_MODE_GRIDIRON,
	CUSTOM_MODE_TAG,
	CUSTOM_MODE_RAIDS,

#if DEV
	CUSTOM_MODE_ANIM_EXTRACTOR,
#endif

	// always at the end to indicate how many items there are
	CUSTOM_MODE_COUNT
};

enum TRAINING_TYPE
{
	TRAINING_TYPE_FUSION,
	TRAINING_TYPE_CYCLE,
	TRAINING_TYPE_RUSH,
	TRAINING_TYPE_MAX
};

enum TRAINING_AGGRESSION
{
	TRAINING_AGGRESSION_AGGRO,
	TRAINING_AGGRESSION_AGGRO_NO_DAMAGE,
	TRAINING_AGGRESSION_PASSIVE,
	TRAINING_AGGRESSION_IDLE,
	TRAINING_AGGRESSION_MAX
};

enum CLIENT_TYPE
{
	CLIENT_TYPE_NORMAL = 0,
	CLIENT_TYPE_DZO = 1,
	CLIENT_TYPE_PCSX2 = 2
};

//------------------------------------------------------------------------------
//------------------------------------ DRAW ------------------------------------
//------------------------------------------------------------------------------

enum COMMON_DRAW_TARGET
{
  COMMON_DRAW_TARGET_BOTH = 0,
  COMMON_DRAW_TARGET_NATIVE = 1,
  COMMON_DRAW_TARGET_DZO = 2,
};

enum COMMON_QUAD_TEXTURE
{
  COMMON_QUAD_TEXTURE_FX = 0,
  COMMON_QUAD_TEXTURE_FRAME = 1,
};

enum COMMON_QUAD_BLEND
{
  COMMON_QUAD_BLEND_OPAQUE = 0,
  COMMON_QUAD_BLEND_SEMITRANSPARENT = 1,
  COMMON_QUAD_BLEND_ADDITIVE = 2,
};

enum COMMON_QUAD_FLAGS
{
  COMMON_QUAD_ZWRITE = 1,
  COMMON_QUAD_CLAMP = 2,
};

//--------------------------------------------------------------------------
// enums
//--------------------------------------------------------------------------
enum DzoCustomStatScope
{
  DZO_CUSTOM_STAT_SCOPE_MAP,
  DZO_CUSTOM_STAT_SCOPE_MODE,
};

enum DzoCustomStatType
{
  DZO_CUSTOM_STAT_TYPE_ADD,
  DZO_CUSTOM_STAT_TYPE_MAX,
  DZO_CUSTOM_STAT_TYPE_MIN,
  DZO_CUSTOM_STAT_TYPE_SET,
};

enum DzoCustomStatKind
{
  DZO_CUSTOM_STAT_KIND_INT,
  DZO_CUSTOM_STAT_KIND_FLOAT,
  DZO_CUSTOM_STAT_KIND_MILLISECONDS,
};

//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
struct DzoCustomStatCommand
{
  u64 Value;
  char Namespace[48];
  char Name[64];
  u8 Version;
  u8 Scope;
  u8 Type;
  u8 Kind;
  u8 Padding[4];
};

//--------------------------------------------------------------------------
// layout checks
//--------------------------------------------------------------------------
typedef char DzoCustomStatCommandSizeCheck[(sizeof(struct DzoCustomStatCommand) == 128) ? 1 : -1];

//--------------------------------------------------------------------------
// function declarations
//--------------------------------------------------------------------------
/*
 * NAME :    randomUnit
 *
 * DESCRIPTION :
 *       Combines two native 15-bit random draws into a 30-bit sample.
 *
 * NOTES :
 *       Returns double to preserve the low bits when scaling to the unit range.
 *
 * ARGS :
 *
 * RETURN :
 *       A random value greater than or equal to 0 and less than 1.
 *
 */
double randomUnit(void);

/*
 * NAME :    rollChance
 *
 * DESCRIPTION :
 *       Tests a probability using randomUnit.
 *
 * NOTES :
 *       Chances at or below 0 always fail; chances at or above 1 always succeed.
 *       NaN fails. These cases do not consume random draws.
 *
 * ARGS :
 *      chance:         Normalized probability; 0.01f represents 1%.
 *
 * RETURN :
 *       1 if the roll succeeds, otherwise 0.
 *
 */
int rollChance(float chance);

/*
 * NAME :    helperAlign
 *
 * DESCRIPTION :
 *       Transforms the point by the given alignment.
 *
 * NOTES :
 *
 * ARGS :
 *
 * RETURN :
 *
 * AUTHOR :      Daniel "Dnawrkshp" Gerendasy
 */
void helperAlign(float *pX, float *pY, float w, float h, enum TextAlign alignment);

/*
 * NAME :    helperRealign
 *
 * DESCRIPTION :
 *       Transforms the point from one alignment to another.
 *
 * NOTES :
 *
 * ARGS :
 *
 * RETURN :
 *
 * AUTHOR :      Daniel "Dnawrkshp" Gerendasy
 */
void helperRealign(float *pX, float *pY, float w, float h, enum TextAlign fromAlignment, enum TextAlign toAlignment);

/*
 * NAME :    gfxHelperSetDrawTarget
 *
 * DESCRIPTION :
 *       Selects the draw destination for subsequent gfx helper calls.
 *
 * NOTES :
 *       BOTH is the default. The setting persists until changed or reset.
 *       The setting applies to this linked copy of common.
 *
 * ARGS :
 *      target:         BOTH, NATIVE, or DZO. Invalid targets are ignored.
 *
 * RETURN :
 *
 */
void gfxHelperSetDrawTarget(enum COMMON_DRAW_TARGET target);

/*
 * NAME :    gfxHelperResetDrawTarget
 *
 * DESCRIPTION :
 *       Restores COMMON_DRAW_TARGET_BOTH for subsequent gfx helper calls.
 *
 * RETURN :
 *
 */
void gfxHelperResetDrawTarget(void);

/*
 * NAME :    gfxHelperDrawBox
 *
 * DESCRIPTION :
 *       Draws a box on the screen.
 *
 * NOTES :
 *       Native bounds snap to pixels; positive subpixel sizes draw at least one pixel.
 *       DZO retains the original floating point bounds.
 *       Draw destinations are selected by gfxHelperSetDrawTarget.
 *
 * ARGS :
 *      x:              Screen X position (0-SCREEN_WIDTH).
 *      y:              Screen Y position (0-SCREEN_HEIGHT).
 *      w:              Width (0-SCREEN_WIDTH).
 *      h:              Height (0-SCREEN_HEIGHT).
 *      color:          Color of box.
 *      alignment:
 *      dzoStretched:   Nonzero stretches the DZO box to the screen aspect ratio.
 *
 * RETURN :
 *
 * AUTHOR :      Daniel "Dnawrkshp" Gerendasy
 */
void gfxHelperDrawBox(float x, float y, float offsetX, float offsetY, float w, float h, u32 color, enum TextAlign alignment, int dzoStretched);
void gfxHelperDrawBox_WS(VECTOR worldPosition, float w, float h, u32 color, enum TextAlign alignment);

/*
 * NAME :    gfxHelperDrawText
 *
 * DESCRIPTION :
 *       Draws text on the screen.
 *
 * NOTES :
 *       Draw destinations are selected by gfxHelperSetDrawTarget.
 *
 * ARGS :
 *      x:              Screen X position (0-SCREEN_WIDTH).
 *      y:              Screen Y position (0-SCREEN_HEIGHT).
 *      scale:          Text scale.
 *      color:          color of box.
 *      str:            String to draw. Max 64 characters for DZO.
 *      length:         Number of characters to draw. -1 to draw full length of string.
 *      alignment:      Text alignment.
 *
 * RETURN :
 *
 * AUTHOR :      Daniel "Dnawrkshp" Gerendasy
 */
void gfxHelperDrawText(float x, float y, float offsetX, float offsetY, float scale, u32 color, char *str, int length, enum TextAlign alignment);
void gfxHelperDrawText_WS(VECTOR worldPosition, float scale, u32 color, char *str, int length, enum TextAlign alignment);

/*
 * NAME :    gfxHelperDrawTextWindow
 *
 * DESCRIPTION :
 *       Draws text on the screen constrained to a window.
 *
 * NOTES :
 *       Native layout is still measured when drawing only to DZO.
 *       Draw destinations are selected by gfxHelperSetDrawTarget.
 *
 * ARGS :
 *      x:              Screen X position (0-SCREEN_WIDTH).
 *      y:              Screen Y position (0-SCREEN_HEIGHT).
 *      scale:          Text scale.
 *      color:          color of box.
 *      str:            String to draw. Max 64 characters for DZO.
 *      length:         Number of characters to draw. -1 to draw full length of string.
 *      alignment:      Text alignment.
 *
 * RETURN :
 *      Total height of wrapped text.
 *
 * AUTHOR :      Daniel "Dnawrkshp" Gerendasy
 */
float gfxHelperDrawTextWindow(float x, float y, float offsetX, float offsetY, float width, float height, float textOffsetX, float textOffsetY, float scale, u32 color, char *str, int length, enum TextAlign alignment, enum FontWindowFlags flags);

/*
 * NAME :    gfxHelperDrawSprite
 *
 * DESCRIPTION :
 *       Draws a sprite on the screen.
 *
 * NOTES :
 *       Draw destinations are selected by gfxHelperSetDrawTarget.
 *
 * ARGS :
 *      x:              Screen X position (0-SCREEN_WIDTH).
 *      y:              Screen Y position (0-SCREEN_HEIGHT).
 *      w:              Width (0-SCREEN_WIDTH).
 *      h:              Height (0-SCREEN_HEIGHT).
 *      texWidth:       Pixel width of the given texture.
 *      texHeight:      Pixel height of the given texture.
 *      color:          Color of box.
 *      alignment:      Image alignment.
 *      dzoStretched:   Nonzero stretches the DZO sprite to the screen aspect ratio.
 *
 * RETURN :
 *
 * AUTHOR :      Daniel "Dnawrkshp" Gerendasy
 */
void gfxHelperDrawSprite(float x, float y, float offsetX, float offsetY, float w, float h, int texWidth, int texHeight, int texId, u32 color, enum TextAlign alignment, int dzoStretched);
void gfxHelperDrawSprite_WS(VECTOR worldPosition, float w, float h, int texWidth, int texHeight, int texId, u32 color, enum TextAlign alignment);

/*
 * NAME :    gfxHelperDrawQuad_WS
 *
 * DESCRIPTION :
 *       Draws a transformed rectangle natively and on the DZO client.
 *
 * NOTES :
 *       Call every frame from the codegen draw hook or an FX draw callback.
 *       Native textured draws require caller-owned gfxSetupGifPaging(0)/gfxDoGifPaging.
 *       Reuse the engine's active paging block inside FX draw callbacks.
 *       Draw destinations are selected by gfxHelperSetDrawTarget.
 *       The unit rectangle is centered at the local origin in the X/Z plane.
 *       Build worldMatrix with libdl matrix functions to position, rotate, and size it.
 *       The supplied matrix is read without modification.
 *       Uses the full texture UVs and a uniform color.
 *       Quads are double-sided, unlit, and independent of the HUD overlay.
 *       Depth testing is always enabled. ZWRITE enables depth writes for any blend mode.
 *       UVs repeat by default; CLAMP clamps them to the texture bounds.
 *
 * ARGS :
 *      worldMatrix:    Affine local-to-world transform, including width/height scaling.
 *      color:          PS2 RGBA. 0x80 alpha is opaque; 0x80 RGB is neutral modulation.
 *      texId:          Texture id. -1 draws an untextured quad.
 *      textureSource:  Effect or frame texture source.
 *      blend:          Opaque, semitransparent, or additive blending.
 *      flags:          Bitwise COMMON_QUAD_FLAGS. 0 disables depth writes and repeats UVs.
 *
 * RETURN :
 *
 */
void gfxHelperDrawQuad_WS(MATRIX worldMatrix, u32 color, int texId, enum COMMON_QUAD_TEXTURE textureSource, enum COMMON_QUAD_BLEND blend, enum COMMON_QUAD_FLAGS flags);

/*
 * NAME :    gfxHelperDrawQuadFromEuler_WS
 *
 * DESCRIPTION :
 *       Builds a transform and draws a rectangle natively and on the DZO client.
 *
 * NOTES :
 *       Uses matrix_trs to scale, rotate around X/Y/Z, then translate.
 *       Position and rotation use XYZ only and are read without modification.
 *       Draw destinations, texture, depth, and blend behavior match gfxHelperDrawQuad_WS.
 *       Uses the same caller-owned GIF paging as gfxHelperDrawQuad_WS.
 *
 * ARGS :
 *      position:       Rectangle center in PS2 world XYZ.
 *      width:          Width along local +X, before rotation.
 *      height:         Height along local +Z, before rotation.
 *      rotation:       XYZ Euler angles in radians.
 *      color:          PS2 RGBA. 0x80 alpha is opaque; 0x80 RGB is neutral modulation.
 *      texId:          Texture id. -1 draws an untextured quad.
 *      textureSource:  Effect or frame texture source.
 *      blend:          Opaque, semitransparent, or additive blending.
 *      flags:          Bitwise COMMON_QUAD_FLAGS. 0 disables depth writes and repeats UVs.
 *
 * RETURN :
 *
 */
void gfxHelperDrawQuadFromEuler_WS(VECTOR position, float width, float height, VECTOR rotation, u32 color, int texId, enum COMMON_QUAD_TEXTURE textureSource, enum COMMON_QUAD_BLEND blend, enum COMMON_QUAD_FLAGS flags);

/*
 * NAME :    gfxHelperDrawBillboard_WS
 *
 * DESCRIPTION :
 *       Draws a centered billboard natively and on the DZO client.
 *
 * NOTES :
 *       Call every frame from the codegen draw hook or an FX draw callback.
 *       Draw destinations are selected by gfxHelperSetDrawTarget.
 *       Uses the full texture UVs and a uniform color, with the same depth and blend
 *       behavior as gfxHelperDrawQuad_WS.
 *       Uses the same caller-owned GIF paging as gfxHelperDrawQuad_WS.
 *
 * ARGS :
 *      position:       Billboard anchor in PS2 world XYZ.
 *      offsetX:        Camera-right offset in world units, independent of rotation.
 *      offsetY:        Camera-up offset in world units, independent of rotation.
 *      width:          Width in world units.
 *      height:         Height in world units.
 *      rotation:       In-plane rotation in radians. Positive rotates +X toward +Z.
 *      color:          PS2 RGBA. 0x80 alpha is opaque; 0x80 RGB is neutral modulation.
 *      texId:          Texture id. -1 draws an untextured billboard.
 *      textureSource:  Effect or frame texture source.
 *      blend:          Opaque, semitransparent, or additive blending.
 *      flags:          Bitwise COMMON_QUAD_FLAGS. 0 disables depth writes and repeats UVs.
 *
 * RETURN :
 *
 */
void gfxHelperDrawBillboard_WS(const VECTOR position, float offsetX, float offsetY, float width, float height, float rotation, u32 color, int texId, enum COMMON_QUAD_TEXTURE textureSource, enum COMMON_QUAD_BLEND blend, enum COMMON_QUAD_FLAGS flags);

/*
 * NAME :    dzoSendCustomStatInt
 *
 * DESCRIPTION :
 *       Sends a signed integer custom progression stat to the local DZO client.
 *
 * NOTES :
 *       Updates the local DZO client. Strings must be null-terminated and nonempty,
 *       with no bytes below 0x20. ADD sends an amount; MAX/MIN send a record;
 *       SET overwrites the value.
 *
 * ARGS :
 *      scope:          Map or mode namespace.
 *      scopeName:      Namespace, at most 47 bytes excluding the terminator.
 *                      NULL uses the current map loader filename for map scope.
 *      name:           Stat name, at most 63 bytes excluding the terminator.
 *      type:           ADD, MAX, MIN, or SET merge operation.
 *      value:          Signed 64-bit integer amount or record.
 *
 * RETURN :
 *       1 if the command is emitted, otherwise 0.
 *
 */
int dzoSendCustomStatInt(enum DzoCustomStatScope scope, const char* scopeName, const char* name, enum DzoCustomStatType type, s64 value);

/*
 * NAME :    dzoSendCustomStatFloat
 *
 * DESCRIPTION :
 *       Sends a floating-point custom progression stat to the local DZO client.
 *
 * NOTES :
 *       Updates the local DZO client. Strings must be null-terminated and nonempty,
 *       with no bytes below 0x20. ADD sends an amount; MAX/MIN send a record;
 *       SET overwrites the value.
 *       The caller is responsible for supplying a finite value.
 *
 * ARGS :
 *      scope:          Map or mode namespace.
 *      scopeName:      Namespace, at most 47 bytes excluding the terminator.
 *                      NULL uses the current map loader filename for map scope.
 *      name:           Stat name, at most 63 bytes excluding the terminator.
 *      type:           ADD, MAX, MIN, or SET merge operation.
 *      value:          Finite double-precision amount or record.
 *
 * RETURN :
 *       1 if the command is emitted, otherwise 0.
 *
 */
int dzoSendCustomStatFloat(enum DzoCustomStatScope scope, const char* scopeName, const char* name, enum DzoCustomStatType type, double value);

/*
 * NAME :    dzoSendCustomStatMs
 *
 * DESCRIPTION :
 *       Sends a custom progression time stat to the local DZO client.
 *
 * NOTES :
 *       Updates the local DZO client. Strings must be null-terminated and nonempty,
 *       with no bytes below 0x20. ADD sends an amount; MAX/MIN send a record;
 *       SET overwrites the value.
 *       Negative times are rejected.
 *
 * ARGS :
 *      scope:          Map or mode namespace.
 *      scopeName:      Namespace, at most 47 bytes excluding the terminator.
 *                      NULL uses the current map loader filename for map scope.
 *      name:           Stat name, at most 63 bytes excluding the terminator.
 *      type:           ADD, MAX, MIN, or SET merge operation.
 *      milliseconds:   Nonnegative time amount or record in milliseconds.
 *
 * RETURN :
 *       1 if the command is emitted, otherwise 0.
 *
 */
int dzoSendCustomStatMs(enum DzoCustomStatScope scope, const char* scopeName, const char* name, enum DzoCustomStatType type, s64 milliseconds);

#endif // _FORGE_RC4_COMMON_H_
