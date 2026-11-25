/***************************************************
 * FILENAME :    dialogsequence.c
 *
 * DESCRIPTION :
 *      Handles NPC dialog sequences and worldspace interaction panels.
 */

#include <tamtypes.h>

#include <libdl/game.h>
#include <libdl/player.h>
#include <libdl/pad.h>
#include <libdl/camera.h>
#include <libdl/collision.h>
#include <libdl/graphics.h>
#include <libdl/string.h>
#include <libdl/stdio.h>
#include <libdl/math.h>
#include <libdl/utils.h>
#include "common.h"
#include "maputils.h"
#include "game.h"
#include "mobys/npc.h"
#include "mobys/vendor.h"
#include "controller.h"
#include "mobys/dialogsequence.h"
#include "menus/menu.h"
#include "utils.h"

// custom events travel through the npc's existing mob event handler
#define DIALOG_EVENT_REQUEST (0x444C4701)
#define DIALOG_EVENT_STATE (0x444C4702)
#define DIALOG_ACTION_SUBMIT (0)
#define DIALOG_ACTION_CLOSE (1)
#define DIALOG_ACTION_RELEASE (2)
#define DIALOG_ACTION_SNAPSHOT (3)
#define DIALOGSEQUENCE_FAST_PLAYBACK_RATE (200.0f)
#define DIALOGSEQUENCE_BASE_SCALE (1.0f)

struct DialogRequest
{
  u32 Revision;
  int PlayerId;
  int Action;
};

struct DialogSnapshot
{
  u32 Revision;
  int Sequence;
  int Item;
  int PlayerId;
  int Closed;
};

struct DialogSequenceState
{
  Moby* Focus;
  Moby* Candidate;
  void* CandidatePVar;
  int CandidateUid;
  float CandidateScore;
  Moby* PlaybackSequence;
  u32 PlaybackRevision;
  int PlaybackItem;
  int PlaybackStartTime;
  int PlaybackComplete;
  int Initialized;
  int BlockedButtons;
} dialogSequenceState;

void dialogSequenceUpdate(Moby* sequence);

//--------------------------------------------------------------------------
struct DialogSequencePVar* dialogSequenceGet(Moby* sequence)
{
  if (!sequence || mobyIsDestroyed(sequence) || sequence->OClass != DIALOGSEQUENCE_OCLASS || !sequence->PVar)
    return NULL;

  return sequence->PVar;
}

//--------------------------------------------------------------------------
struct NpcDialogState* dialogSequenceGetNpc(Moby* npc)
{
  if (!npc || mobyIsDestroyed(npc) || npc->OClass != NPC_MOBY_OCLASS || !npc->PVar)
    return NULL;

  return &npcGetPVars(npc)->Dialog;
}

//--------------------------------------------------------------------------
int dialogSequenceIndex(Moby* sequence)
{
  if (!sequence)
    return -1;

  return sequence - mobyListGetStart();
}

//--------------------------------------------------------------------------
void dialogSequenceBroadcast(Moby* npc)
{
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  if (!state || state->Mode == NPC_DIALOG_LOCAL || !gameAmIHost())
    return;

  // create a shared state event
  GuberEvent* event = guberCreateEvent(npc, MOB_EVENT_CUSTOM);
  if (!event)
    return;

  int type = DIALOG_EVENT_STATE;
  struct DialogSnapshot snapshot = {
    .Revision = state->Revision,
    .Sequence = dialogSequenceIndex(state->ActiveSequence),
    .Item = state->Item,
    .PlayerId = state->PlayerId,
    .Closed = state->Closed
  };

  guberEventWrite(event, &type, sizeof(type));
  guberEventWrite(event, &snapshot, sizeof(snapshot));
  state->LastSyncTime = gameGetTime();
}

//--------------------------------------------------------------------------
void dialogSequenceChanged(Moby* npc)
{
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  ++state->Revision;
  dialogSequenceUpdate(state->ActiveSequence);
  dialogSequenceBroadcast(npc);
}

//--------------------------------------------------------------------------
int npcSetActiveDialogSequence(Moby* npc, Moby* sequence)
{
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  struct DialogSequencePVar* pvars = dialogSequenceGet(sequence);

  // validate the sequence and selection authority
  if (!state || (sequence && (!pvars || pvars->Npc != npc)))
    return 0;
  if (state->Mode != NPC_DIALOG_LOCAL && !gameAmIHost())
    return 0;
  if (state->ActiveSequence == sequence)
    return 0;

  // restart at the first item while retaining the interactor
  Moby* previous = state->ActiveSequence;
  state->ActiveSequence = state->ObservedSequence = sequence;
  state->Item = 0;
  dialogSequenceUpdate(previous);
  dialogSequenceChanged(npc);
  return 1;
}

//--------------------------------------------------------------------------
void dialogSequenceNpcInit(Moby* npc)
{
  dialogSequenceNpcClearFocus(npc);
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  Moby* first = mobyGetFromIdxOrNull((int)state->DefaultSequence);
  Moby* active = mobyGetFromIdxOrNull((int)state->ActiveSequence);
  int mode = state->Mode;

  // restore configured references after clearing runtime state
  memset(state, 0, sizeof(*state));
  state->DefaultSequence = first;
  state->ActiveSequence = state->ObservedSequence = active ? active : first;
  state->Mode = mode <= NPC_DIALOG_SYNC_FIRST_INTERACTOR ? mode : NPC_DIALOG_LOCAL;
  state->PlayerId = -1;
  state->Revision = 1;
}

//--------------------------------------------------------------------------
int dialogSequenceCanDrive(struct NpcDialogState* state, Player* player)
{
  if (!player)
    return 0;

  if (state->Mode == NPC_DIALOG_LOCAL)
    return 1;

  // host mode only accepts the host's player
  if (state->Mode == NPC_DIALOG_SYNC_HOST) {
    int client = player->IsLocal
      ? gameGetMyClientId()
      : player->pNetPlayer ? player->pNetPlayer->netClientIndex : -1;
    return client == gameGetHostId();
  }

  // allow acquisition or continued input from the current interactor
  return state->PlayerId < 0 || state->PlayerId == player->PlayerId;
}

//--------------------------------------------------------------------------
int dialogSequenceInRange(Moby* npc, Player* player)
{
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  struct DialogSequencePVar* sequence = state ? dialogSequenceGet(state->ActiveSequence) : NULL;

  // interaction range follows the hero independently of the camera
  return sequence && sequence->Npc == npc && playerIsValid(player) && !playerIsDead(player)
    && state->ActiveSequence->State != DIALOGSEQUENCE_STATE_OFF && sequence->Count
    && vector_distance(player->PlayerPosition, npc->Position) <= npcGetPVars(npc)->Parameters.InteractRange;
}

//--------------------------------------------------------------------------
int dialogSequenceShouldRelease(Moby* npc, Player* player)
{
  float resetDistance = npcGetPVars(npc)->DialogueResetDistance;
  if (resetDistance < 0)
    return 0;

  if (!playerIsValid(player) || playerIsDead(player))
    return 1;

  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  struct DialogSequencePVar* sequence = state ? dialogSequenceGet(state->ActiveSequence) : NULL;
  if (!sequence || sequence->Npc != npc)
    return 1;

  // only extend the interaction range when a larger reset distance is configured
  float range = maxf(npcGetPVars(npc)->Parameters.InteractRange, resetDistance);
  return vector_distance(player->PlayerPosition, npc->Position) > range;
}

//--------------------------------------------------------------------------
void dialogSequenceApply(Moby* npc, Player* player, int action)
{
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  if (!state || !player || !dialogSequenceCanDrive(state, player))
    return;

  // release conversation control
  if (action == DIALOG_ACTION_RELEASE) {
    if (state->PlayerId != player->PlayerId || !dialogSequenceShouldRelease(npc, player))
      return;

    state->PlayerId = -1;
    if (npcGetPVars(npc)->DialogueResetDistance >= 0)
      state->Closed = state->Item = 0;
    dialogSequenceChanged(npc);
    return;
  }

  // validate the requested action and current item
  if ((action != DIALOG_ACTION_SUBMIT && action != DIALOG_ACTION_CLOSE)
      || state->Closed || !dialogSequenceInRange(npc, player))
    return;

  struct DialogSequencePVar* sequence = dialogSequenceGet(state->ActiveSequence);
  if (state->Item >= sequence->Count || state->Item >= DIALOGSEQUENCE_MAX_ITEMS)
    return;

  struct DialogSequenceItem* item = &sequence->Items[state->Item];
  if (action == DIALOG_ACTION_CLOSE ? !item->CloseButton : !item->ActionButton)
    return;

  // acquire the conversation and handle closing
  state->PlayerId = player->PlayerId;
  if (action == DIALOG_ACTION_CLOSE) {
    state->Closed = 1;
    dialogSequenceChanged(npc);
    return;
  }

  u32 revision = state->Revision;
  Moby* before = state->ActiveSequence;

#if CONTROLLER
  // activate the item's controller
  if (item->Controller && !mobyIsDestroyed(item->Controller)
      && item->Controller->OClass == CONTROLLER_OCLASS && item->Controller->PVar) {
    // respect the controller authority
    if (controllerAmIOwner(item->Controller)) {
      controllerSetTriggerMoby(item->Controller, player->PlayerMoby);
      controllerBroadcastNewState(item->Controller, CONTROLLER_STATE_ACTIVATED);
    }
  }
#endif

  // switch sequences or advance unless the controller already changed it
  if (item->NextSequence)
    npcSetActiveDialogSequence(npc, item->NextSequence);

  if (item->Quit)
    state->Closed = 1;
  else if (state->ActiveSequence == before && state->Revision == revision) {
    if (state->Item + 1 >= sequence->Count)
      state->Closed = 1;
    else
      ++state->Item;
  }

  dialogSequenceChanged(npc);
}

//--------------------------------------------------------------------------
void dialogSequenceRequest(Moby* npc, int action)
{
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  Player* player = playerGetFromSlot(0);
  if (!state || !player)
    return;

  // apply local and host interactions immediately
  if (state->Mode == NPC_DIALOG_LOCAL || gameAmIHost()) {
    dialogSequenceApply(npc, player, action);
    return;
  }

  // send client interactions to the host
  GuberEvent* event = guberCreateEvent(npc, MOB_EVENT_CUSTOM);
  if (!event)
    return;

  int type = DIALOG_EVENT_REQUEST;
  struct DialogRequest request = {
    .Revision = state->Revision,
    .PlayerId = player->PlayerId,
    .Action = action
  };

  guberEventWrite(event, &type, sizeof(type));
  guberEventWrite(event, &request, sizeof(request));
  state->LastRequestTime = gameGetTime();
}

//--------------------------------------------------------------------------
void dialogSequenceHandleEvent(Moby* npc, GuberEvent* event)
{
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  if (!state || state->Mode == NPC_DIALOG_LOCAL)
    return;

  int type;
  guberEventRead(event, &type, sizeof(type));

  if (type == DIALOG_EVENT_STATE) {
    struct DialogSnapshot snapshot;
    guberEventRead(event, &snapshot, sizeof(snapshot));

    // accept current snapshots from the host
    if (gameAmIHost() || event->NetEvent.OriginClientIdx != gameGetHostId()
        || (s32)(snapshot.Revision - state->Revision) < 0)
      return;

    if (snapshot.Sequence < -1 || snapshot.Sequence >= mobyListGetEnd() - mobyListGetStart()
        || snapshot.PlayerId < -1 || snapshot.PlayerId >= GAME_MAX_PLAYERS)
      return;

    Moby* active = mobyGetFromIdxOrNull(snapshot.Sequence);
    struct DialogSequencePVar* sequence = dialogSequenceGet(active);
    if (active && (!sequence || sequence->Npc != npc || snapshot.Item < 0
        || snapshot.Item >= sequence->Count || snapshot.Item >= DIALOGSEQUENCE_MAX_ITEMS))
      return;

    // apply the shared selection and progress
    Moby* previous = state->ActiveSequence;
    state->ActiveSequence = state->ObservedSequence = active;
    state->Revision = snapshot.Revision;
    state->Item = snapshot.Item;
    state->PlayerId = snapshot.PlayerId;
    state->Closed = snapshot.Closed != 0;
    state->LastSyncTime = gameGetTime();
    dialogSequenceUpdate(previous);
    dialogSequenceUpdate(active);
  } else if (type == DIALOG_EVENT_REQUEST && gameAmIHost()) {
    struct DialogRequest request;
    guberEventRead(event, &request, sizeof(request));

    // validate the request and sending player
    if (request.PlayerId < 0 || request.PlayerId >= GAME_MAX_PLAYERS
        || request.Action < 0 || request.Action > DIALOG_ACTION_SNAPSHOT)
      return;

    Player* player = playerGetFromIndex(request.PlayerId);
    if (!player || (!player->IsLocal && !player->pNetPlayer))
      return;

    int client = player->IsLocal ? gameGetMyClientId() : player->pNetPlayer->netClientIndex;
    if (client != event->NetEvent.OriginClientIdx)
      return;

    // send the latest state without advancing the sequence
    if (request.Action == DIALOG_ACTION_SNAPSHOT) {
      dialogSequenceBroadcast(npc);
      return;
    }

    // reject stale submissions
    if (request.Revision == state->Revision)
      dialogSequenceApply(npc, player, request.Action);
    else
      dialogSequenceBroadcast(npc);
  }
}

//--------------------------------------------------------------------------
int dialogSequenceAvailable(void)
{
  return dialogSequenceState.Initialized && MapConfig.State && MapConfig.ClientsReady && isInGame()
    && !shouldCloseMenu() && MapConfig.State->MenuOpen == RAIDS_CUSTOM_MENU_NONE;
}

//--------------------------------------------------------------------------
int dialogSequenceIsActive(Moby* sequence)
{
  // conversation activity follows the target independently of hud visibility
  return dialogSequenceGetTarget(sequence) != NULL;
}

//--------------------------------------------------------------------------
Moby* dialogSequenceGetLocalNpc(void)
{
  if (!dialogSequenceAvailable())
    return NULL;

  Moby* npc = dialogSequenceState.Focus;
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  struct DialogSequencePVar* sequence = state ? dialogSequenceGet(state->ActiveSequence) : NULL;
  if (!sequence || sequence->Npc != npc || state->Closed || !dialogSequenceIsActive(state->ActiveSequence)
      || state->Item >= sequence->Count || state->Item >= DIALOGSEQUENCE_MAX_ITEMS
      || !dialogSequenceCanDrive(state, playerGetFromSlot(0)))
    return NULL;

  return npc;
}

//--------------------------------------------------------------------------
Moby* dialogSequenceGetTarget(Moby* sequence)
{
  struct DialogSequencePVar* pvars = dialogSequenceGet(sequence);
  struct NpcDialogState* state = pvars ? dialogSequenceGetNpc(pvars->Npc) : NULL;
  if (!state || state->ActiveSequence != sequence || state->Closed || sequence->State == DIALOGSEQUENCE_STATE_OFF
      || pvars->Npc->State == NPC_STATE_OFF || pvars->Npc->State == NPC_STATE_DIE
      || state->Item >= pvars->Count || state->Item >= DIALOGSEQUENCE_MAX_ITEMS)
    return NULL;

  Player* player = NULL;
  if (state->Mode == NPC_DIALOG_SYNC_HOST) {
    // resolve the host even before the first button press
    int i;
    for (i = 0; i < GAME_MAX_PLAYERS; ++i) {
      Player* candidate = playerGetFromIndex(i);
      if (playerIsValid(candidate) && dialogSequenceCanDrive(state, candidate)) {
        player = candidate;
        break;
      }
    }
  } else if (state->Mode == NPC_DIALOG_SYNC_FIRST_INTERACTOR && state->PlayerId >= 0) {
    player = playerGetFromIndex(state->PlayerId);
  } else {
    // unclaimed conversations face the nearby local player
    player = playerGetFromSlot(0);
  }

  return dialogSequenceInRange(pvars->Npc, player) ? playerGetTargetMoby(player) : NULL;
}

//--------------------------------------------------------------------------
int dialogSequenceShouldDraw(Moby* sequence)
{
  struct DialogSequencePVar* pvars = dialogSequenceGet(sequence);
  struct NpcDialogState* state = pvars ? dialogSequenceGetNpc(pvars->Npc) : NULL;
  if (!state || state->ActiveSequence != sequence || state->Closed || sequence->State == DIALOGSEQUENCE_STATE_OFF
      || state->Item >= pvars->Count || state->Item >= DIALOGSEQUENCE_MAX_ITEMS)
    return 0;

  // camera focus only controls the local hud, including shared conversations
  return dialogSequenceAvailable() && dialogSequenceState.Focus == pvars->Npc;
}

//--------------------------------------------------------------------------
void dialogSequenceUpdate(Moby* sequence)
{
  // preserve controller changes to off and derive this sequence's drawing state
  if (!dialogSequenceGet(sequence) || sequence->State == DIALOGSEQUENCE_STATE_OFF) return;

  int state = dialogSequenceShouldDraw(sequence) ? DIALOGSEQUENCE_STATE_DRAWING : DIALOGSEQUENCE_STATE_ON;
  if (sequence->State != state)
    mobySetState(sequence, state, -1);
}

//--------------------------------------------------------------------------
int dialogSequenceGetFocusScore(Moby* npc, float* score, float minimumScore)
{
  if (!dialogSequenceAvailable()) return 0;

  Player* player = playerGetFromSlot(0);
  GameCamera* camera = cameraGetGameCamera(0);
  if (!player || playerIsDead(player) || !camera) return 0;

  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  struct DialogSequencePVar* sequence = state ? dialogSequenceGet(state->ActiveSequence) : NULL;
  if (!sequence || sequence->Npc != npc || npc->State == NPC_STATE_OFF
      || npc->State == NPC_STATE_DIE || !dialogSequenceInRange(npc, player)) return 0;

  // keep the look angle and line of sight relative to the camera
  VECTOR anchor, delta;
  vector_add(anchor, npc->Position, sequence->AnchorOffset);
  vector_subtract(delta, anchor, camera->pos);
  float distance = vector_length(delta);
  if (distance > 0.01f)
    vector_scale(delta, delta, 1.0f / distance);
  float facing = distance > 0.01f ? vector_innerproduct(delta, player->CameraForward) : 1;
  *score = facing - vector_distance(player->PlayerPosition, npc->Position) * 0.002f;
  int x, y;
  if (!(*score >= minimumScore) || facing < cosf(sequence->LookAngle * MATH_DEG2RAD)
      || !gfxWorldSpaceToScreenSpace(anchor, &x, &y)) return 0;

  // ignore the hero when the camera passes through them during aiming
  int blocked = CollLine_Fix(camera->pos, anchor, COLLISION_FLAG_IGNORE_MOBY_SPECIAL_COLLIDERS, player->PlayerMoby, NULL);
  Moby* hit = blocked ? CollLine_Fix_GetHitMoby() : NULL;
  if (blocked && (!hit || (hit != npc && hit != npcGetPVars(npc)->Parameters.NpcMoby))) return 0;

  return 1;
}

//--------------------------------------------------------------------------
void dialogSequenceConsiderFocus(Moby* npc)
{
  float score;
  if (!dialogSequenceGetFocusScore(npc, &score, dialogSequenceState.CandidateScore)) return;
  if (!(score > dialogSequenceState.CandidateScore)
      && !(score == dialogSequenceState.CandidateScore && dialogSequenceState.Candidate
        && npc < dialogSequenceState.Candidate)) return;

  dialogSequenceState.Candidate = npc;
  dialogSequenceState.CandidatePVar = npc->PVar;
  dialogSequenceState.CandidateUid = npc->UID;
  dialogSequenceState.CandidateScore = score;
}

//--------------------------------------------------------------------------
void dialogSequenceNpcClearFocus(Moby* npc)
{
  if (dialogSequenceState.Focus == npc) {
    dialogSequenceState.Focus = NULL;
    dialogSequenceState.BlockedButtons = 0;
  }
  if (dialogSequenceState.Candidate == npc) {
    dialogSequenceState.Candidate = NULL;
    dialogSequenceState.CandidateScore = -2;
  }
}

//--------------------------------------------------------------------------
int dialogSequencePadMappedPad(int bits, int playerId, int mappedBits)
{
  Player* player = playerGetFromSlot(0);
  if (!player || player->PlayerId != playerId)
    return mappedBits;

  int blockedBits = dialogSequenceAvailable() ? dialogSequenceState.BlockedButtons >> 8 : 0;
  if (bits & (PAD_TRIANGLE >> 8))
    blockedBits |= vendorGetBlockedButtons(player) >> 8;
  if (!(bits & blockedBits))
    return mappedBits;

  // suppress interaction actions including their alternate control scheme bindings
  if (!(bits & ~blockedBits))
    return 0;

  return mappedBits & ~blockedBits;
}

//--------------------------------------------------------------------------
int dialogSequenceGetTextLength(struct NpcDialogState* state)
{
  struct DialogSequencePVar* sequence = state ? dialogSequenceGet(state->ActiveSequence) : NULL;
  if (!sequence || state->Closed || state->Item >= sequence->Count || state->Item >= DIALOGSEQUENCE_MAX_ITEMS) {
    dialogSequenceState.PlaybackSequence = NULL;
    dialogSequenceState.PlaybackComplete = 0;
    return 0;
  }

  // restart when the visible sequence or item changes, ignoring repeated snapshots
  if (dialogSequenceState.PlaybackSequence != state->ActiveSequence
      || dialogSequenceState.PlaybackRevision != state->Revision
      || dialogSequenceState.PlaybackItem != state->Item) {
    dialogSequenceState.PlaybackSequence = state->ActiveSequence;
    dialogSequenceState.PlaybackRevision = state->Revision;
    dialogSequenceState.PlaybackItem = state->Item;
    dialogSequenceState.PlaybackStartTime = gameGetTime();
    dialogSequenceState.PlaybackComplete = 0;
  }

  char* text = sequence->Items[state->Item].Text;
  if (!(sequence->PlaybackRate > 0)) {
    dialogSequenceState.PlaybackComplete = 1;
    return strlen(text);
  }

  float playbackRate = sequence->PlaybackRate;
  if (MapConfig.State && MapConfig.State->Settings
      && (MapConfig.State->Settings->Flags & RAIDS_USER_SETTINGS_FAST_DIALOGUE))
    playbackRate = DIALOGSEQUENCE_FAST_PLAYBACK_RATE;

  float remaining = maxf(0, gameGetTime() - dialogSequenceState.PlaybackStartTime)
    / (float)TIME_SECOND * playbackRate;
  int length = 0;
  while (text[length]) {
    u8 c = text[length];

    // formatting and line breaks do not consume playback time; button glyphs do
    if (c != 0x01 && (c < 0x08 || c > 0x0F)) {
      if (remaining < 1)
        break;
      --remaining;
    }
    ++length;
  }

  return length;
}

//--------------------------------------------------------------------------
int dialogSequenceIsPlaying(Moby* sequence)
{
  struct DialogSequencePVar* pvars = dialogSequenceGet(sequence);
  struct NpcDialogState* state = pvars ? dialogSequenceGetNpc(pvars->Npc) : NULL;
  if (!state || state->ActiveSequence != sequence || state->Closed || !dialogSequenceIsActive(sequence)
      || state->Item >= pvars->Count || state->Item >= DIALOGSEQUENCE_MAX_ITEMS)
    return 0;

  // only the focused npc owns the local text playback state
  if (!dialogSequenceAvailable() || dialogSequenceState.Focus != pvars->Npc)
    return 0;

  return dialogSequenceGetTextLength(state) < (int)strlen(pvars->Items[state->Item].Text);
}

//--------------------------------------------------------------------------
void dialogSequenceTick(void)
{
  Player* player = playerGetFromSlot(0);
  dialogSequenceState.BlockedButtons = 0;

  // select the winner from the completed npc update pass
  Moby* previous = dialogSequenceState.Focus;
  Moby* candidate = dialogSequenceState.Candidate;
  float score;
  if (!candidate || candidate->UID != dialogSequenceState.CandidateUid
      || candidate->PVar != dialogSequenceState.CandidatePVar
      || !dialogSequenceGetFocusScore(candidate, &score, -2)) candidate = NULL;
  dialogSequenceState.Focus = candidate;

  // collect candidates for the next pass without changing this frame's focus
  dialogSequenceState.Candidate = NULL;
  dialogSequenceState.CandidateScore = -2;

  struct NpcDialogState* before = dialogSequenceGetNpc(previous);
  struct NpcDialogState* after = dialogSequenceGetNpc(candidate);
  if (before) dialogSequenceUpdate(before->ActiveSequence);
  if (after) dialogSequenceUpdate(after->ActiveSequence);

  // handle dialog buttons
  struct NpcDialogState* focused = dialogSequenceGetNpc(dialogSequenceState.Focus);
  if (focused)
    dialogSequenceGetTextLength(focused);
  if (focused && !focused->Closed && dialogSequenceCanDrive(focused, player)) {
    struct DialogSequencePVar* sequence = dialogSequenceGet(focused->ActiveSequence);
    if (sequence && focused->Item < sequence->Count && focused->Item < DIALOGSEQUENCE_MAX_ITEMS) {
      struct DialogSequenceItem* item = &sequence->Items[focused->Item];

      // reserve only the current item's action and close buttons for dialog
      dialogSequenceState.BlockedButtons = item->ActionButton | item->CloseButton;

      if (dialogSequenceState.PlaybackComplete
          && item->CloseButton && padGetButtonUp(0, item->CloseButton) > 0)
        dialogSequenceRequest(dialogSequenceState.Focus, DIALOG_ACTION_CLOSE);
      else if ((dialogSequenceState.PlaybackComplete || item->AllowActionsDuringPlayback)
          && item->ActionButton && padGetButtonUp(0, item->ActionButton) > 0)
        dialogSequenceRequest(dialogSequenceState.Focus, DIALOG_ACTION_SUBMIT);
    }
  }
}

//--------------------------------------------------------------------------
void dialogSequenceNpcUpdate(Moby* npc)
{
  if (!dialogSequenceState.Initialized) return;
  Player* player = playerGetFromSlot(0);

  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  if (!state || (!state->ActiveSequence && !state->ObservedSequence && state->PlayerId < 0)) return;

  // apply external selection changes
  if (state->ActiveSequence != state->ObservedSequence) {
    Moby* active = state->ActiveSequence;
    state->ActiveSequence = state->ObservedSequence;
    npcSetActiveDialogSequence(npc, active);
  }

  if (state->Mode == NPC_DIALOG_LOCAL || gameAmIHost()) {
    // release players who leave range, die, or disconnect
    Player* driver = state->PlayerId >= 0 && state->PlayerId < GAME_MAX_PLAYERS
      ? playerGetFromIndex(state->PlayerId) : NULL;
    if (state->PlayerId >= 0 && dialogSequenceShouldRelease(npc, driver)) {
      state->PlayerId = -1;
      if (npcGetPVars(npc)->DialogueResetDistance >= 0)
        state->Item = state->Closed = 0;
      dialogSequenceChanged(npc);
    }
  }

  if (state->Mode != NPC_DIALOG_LOCAL) {
    if (gameAmIHost()) {
      // periodically refresh clients with the current state
      if (gameGetTime() - state->LastSyncTime >= TIME_SECOND)
        dialogSequenceBroadcast(npc);
    } else {
      // retry release after an in-flight submission
      if (player && state->PlayerId == player->PlayerId && dialogSequenceShouldRelease(npc, player)
          && gameGetTime() - state->LastRequestTime > TIME_SECOND / 4)
        dialogSequenceRequest(npc, DIALOG_ACTION_RELEASE);
      else if (dialogSequenceState.Focus == npc && gameGetTime() - state->LastSyncTime > 2 * TIME_SECOND
          && gameGetTime() - state->LastRequestTime > TIME_SECOND)
        dialogSequenceRequest(npc, DIALOG_ACTION_SNAPSHOT);
    }
  }

  dialogSequenceConsiderFocus(npc);
}

//--------------------------------------------------------------------------
char dialogSequenceButtonGlyph(u16 button)
{
  switch (button)
  {
    case PAD_CROSS: return '\x10';
    case PAD_CIRCLE: return '\x11';
    case PAD_TRIANGLE: return '\x12';
    case PAD_SQUARE: return '\x13';
    default: return ' ';
  }
}

//--------------------------------------------------------------------------
float dialogSequenceTextHeight(char* text, float width, float scale)
{
  // use the renderer's wrapping, line spacing, and formatting without drawing
  return gfxHelperDrawTextWindow(0, 0, 0, 0, width, SCREEN_HEIGHT, 0, 0, scale, 0,
    text, -1, TEXT_ALIGN_TOPLEFT, FONT_WINDOW_FLAGS_NO_DRAW | FONT_WINDOW_FLAGS_NO_SCISSOR);
}

//--------------------------------------------------------------------------
void dialogSequenceDraw(void)
{
  if (!dialogSequenceAvailable())
    return;

  Moby* npc = dialogSequenceState.Focus;
  struct NpcDialogState* state = dialogSequenceGetNpc(npc);
  struct DialogSequencePVar* sequence = state ? dialogSequenceGet(state->ActiveSequence) : NULL;
  GameCamera* camera = cameraGetGameCamera(0);
  if (!sequence || !camera || !dialogSequenceIsActive(state->ActiveSequence) || state->Closed
      || state->Item >= sequence->Count || state->Item >= DIALOGSEQUENCE_MAX_ITEMS)
    return;

  // project the npc's dialog anchor onto the screen
  struct DialogSequenceItem* item = &sequence->Items[state->Item];
  int textLength = dialogSequenceGetTextLength(state);
  VECTOR anchor;
  vector_add(anchor, npc->Position, sequence->AnchorOffset);

  int x, y;
  if (!gfxWorldSpaceToScreenSpace(anchor, &x, &y))
    return;

  // keep the footer visible to observers and dim unavailable interactions
  int interactive = dialogSequenceCanDrive(state, playerGetFromSlot(0));
  int footer = item->ActionButton || item->CloseButton;
  u32 footerTextColor = interactive ? RAIDS_MENU_TEXT_COLOR : RAIDS_MENU_SECONDARY_COLOR;
  float footerSize = footer ? (item->ActionButton && item->CloseButton ? 28 : 16) : 0;

  // apply the fixed panel scale and measure the wrapped text
  float scale = DIALOGSEQUENCE_BASE_SCALE * (sequence->Scale > 0 ? sequence->Scale : 1.0f);
  float baseWidth = clamp(sequence->Width, 120, 300);
  // leave room for the frame, margins, and at least one line at large scales
  scale = minf(scale, minf((SCREEN_WIDTH - 16) / baseWidth, (SCREEN_HEIGHT - 16) / (52 + footerSize)));
  float width = baseWidth * scale;
  float padding = 6 * scale;
  float textPadding = 4 * scale;
  float titleHeight = 16 * scale;
  float textScale = 0.65f * scale;
  float bodyTextScale = textScale;
  float textWidth = floorf(width - 2*padding - 2*textPadding);
  float textHeight = dialogSequenceTextHeight(item->Text, textWidth, bodyTextScale);
  float footerHeight = footerSize * scale;
  float maxTextHeight = SCREEN_HEIGHT - 16 - titleHeight - footerHeight - 2*padding - 2*textPadding;

  // fit tall paragraphs before sizing the panel so the bottom margin survives
  while (textHeight > maxTextHeight) {
    bodyTextScale *= 0.9f;
    textHeight = dialogSequenceTextHeight(item->Text, textWidth, bodyTextScale);
  }
  float bodyHeight = textHeight + 2*textPadding;
  float height = titleHeight + bodyHeight + footerHeight + 2*padding;

  // place above and to the left of the npc, keeping the panel on screen
  float left = clamp(x - width - 8*scale, 8, SCREEN_WIDTH - width - 8);
  float top = clamp(y - height - 8*scale, 8, SCREEN_HEIGHT - height - 8);

  // draw frame and title
  Window_t window;
  windowCreate(&window, left, top, 0, 0, width, height, TEXT_ALIGN_TOPLEFT);
  menuDrawShadowedBoxEx(&window, 0, 0, width, height, RAIDS_MENU_BACKGROUND_COLOR, 2*scale, scale);
  windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 0, 0, width, titleHeight, RAIDS_MENU_TITLE_COLOR, TEXT_ALIGN_TOPLEFT);
  menuDrawFittedText(&window, padding, 3*scale, width - 2*padding, textScale,
    RAIDS_MENU_TEXT_COLOR, sequence->Title, TEXT_ALIGN_TOPLEFT);

  // draw the shadowed text background and wrapped dialog text
  Window_t body;
  windowCreateFrom(&body, &window, padding, titleHeight + padding, width - 2*padding,
    bodyHeight, TEXT_ALIGN_TOPLEFT);
  menuDrawShadowedBoxEx(&body, 0, 0, body.Width, body.Height,
    RAIDS_MENU_OPTION_COLOR, 2*scale, scale);
  Window_t text;
  windowCreateFrom(&text, &body, textPadding, textPadding, textWidth, textHeight, TEXT_ALIGN_TOPLEFT);
  windowDrawTextWindow(&text, TEXT_ALIGN_TOPLEFT, 0, 0, bodyTextScale,
    RAIDS_MENU_TEXT_COLOR, item->Text, textLength, TEXT_ALIGN_TOPLEFT);
  dialogSequenceState.PlaybackComplete = textLength >= strlen(item->Text);

  // draw the footer background during playback
  if (footer) {
    windowDrawBox(&window, TEXT_ALIGN_TOPLEFT, 0, height - footerHeight, width, footerHeight,
      RAIDS_MENU_FOOTER_COLOR, TEXT_ALIGN_TOPLEFT);
  }

  // draw hints when their interactions are available
  if (footer && (dialogSequenceState.PlaybackComplete || item->AllowActionsDuringPlayback)) {
    char label[68];
    float footerY = height - footerHeight + 3*scale;
    if (item->ActionButton) {
      char* actionLabel = item->ActionLabel[0] ? item->ActionLabel
        : state->Item + 1 < sequence->Count ? "Continue" : "Close";
      snprintf(label, sizeof(label), "%c %s", dialogSequenceButtonGlyph(item->ActionButton), actionLabel);
      menuDrawFittedText(&window, padding, footerY, width - 2*padding, textScale,
        footerTextColor, label, TEXT_ALIGN_TOPLEFT);
      footerY += 12*scale;
    }

    if (item->CloseButton && dialogSequenceState.PlaybackComplete) {
      snprintf(label, sizeof(label), "%c %s", dialogSequenceButtonGlyph(item->CloseButton),
        item->CloseLabel[0] ? item->CloseLabel : "Close");
      menuDrawFittedText(&window, padding, footerY, width - 2*padding, textScale,
        footerTextColor, label, TEXT_ALIGN_TOPLEFT);
    }
  }

  menuDrawFrameBorder(&window);
}

//--------------------------------------------------------------------------
void dialogSequenceInit(void)
{
  memset(&dialogSequenceState, 0, sizeof(dialogSequenceState));
  dialogSequenceState.CandidateScore = -2;

  // filter every Pad_MappedPad return after the game's control scheme remapping
  // tail jumps pass the mapped result in a2 and preserve the caller's ra
  HOOK_J_OP(0x005282F4, &dialogSequencePadMappedPad, 0x24060003); // li a2, 3
  HOOK_J_OP(0x00528344, &dialogSequencePadMappedPad, 0x24060044); // li a2, 0x44
  HOOK_J_OP(0x0052834C, &dialogSequencePadMappedPad, 0x24060001); // li a2, 1
  HOOK_J_OP(0x00528354, &dialogSequencePadMappedPad, 0x24060012); // li a2, 0x12
  HOOK_J_OP(0x00528360, &dialogSequencePadMappedPad, 0x0040302D); // move a2, v0

  // resolve sequence references
  Moby* sequence = mobyListGetStart();
  while ((sequence = mobyFindNextByOClass(sequence, DIALOGSEQUENCE_OCLASS))) {
    struct DialogSequencePVar* pvars = dialogSequenceGet(sequence);
    if (pvars) {
      pvars->Npc = mobyGetFromIdxOrNull((int)pvars->Npc);
      if (pvars->Count > DIALOGSEQUENCE_MAX_ITEMS)
        pvars->Count = DIALOGSEQUENCE_MAX_ITEMS;

      // convert relative text offsets like messager messages
      pvars->Title = pvars->Title ? (char*)pvars + (u32)pvars->Title : "";

      int i;
      for (i = 0; i < pvars->Count; ++i) {
        struct DialogSequenceItem* item = &pvars->Items[i];
        item->Controller = mobyGetFromIdxOrNull((int)item->Controller);
        item->NextSequence = mobyGetFromIdxOrNull((int)item->NextSequence);

        // restrict interactions to distinct face buttons
        item->ActionButton &= DIALOGSEQUENCE_FACE_BUTTONS;
        item->CloseButton &= DIALOGSEQUENCE_FACE_BUTTONS;
        if (item->CloseButton == item->ActionButton)
          item->CloseButton = 0;

        item->Text = item->Text ? (char*)pvars + (u32)item->Text : "";
        item->ActionLabel = item->ActionLabel ? (char*)pvars + (u32)item->ActionLabel : "";
        item->CloseLabel = item->CloseLabel ? (char*)pvars + (u32)item->CloseLabel : "";
      }

      sequence->PUpdate = &dialogSequenceUpdate;
      sequence->UpdateDist = -1;
      sequence->ModeBits = MOBY_MODE_BIT_HIDDEN | MOBY_MODE_BIT_NO_POST_UPDATE;
      mobySetState(sequence, pvars->DefaultState == DIALOGSEQUENCE_STATE_OFF
        ? DIALOGSEQUENCE_STATE_OFF : DIALOGSEQUENCE_STATE_ON, -1);
    }
    ++sequence;
  }

  dialogSequenceState.Initialized = 1;
}
