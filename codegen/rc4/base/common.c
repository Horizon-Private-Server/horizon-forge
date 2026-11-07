#include <libdl/string.h>
#include <libdl/stdio.h>
#include <libdl/game.h>
#include <libdl/graphics.h>
#include <libdl/camera.h>
#include <libdl/math3d.h>
#include "common.h"
#include "messageid.h"

#define OFFSET_TO_DZO_X(x) (x * (1080.0 / SCREEN_HEIGHT));
#define OFFSET_TO_DZO_Y(y) (y * (1080.0 / SCREEN_HEIGHT));

//------------------------------------------------------------------------------
//------------------------------------ MISC ------------------------------------
//------------------------------------------------------------------------------
void helperAlign(float* pX, float* pY, float w, float h, enum TextAlign alignment)
{
  float x = 0, y = 0;
  if (pX) x = *pX;
  if (pY) y = *pY;

  switch (alignment)
  {
    case TEXT_ALIGN_TOPLEFT: break;
    case TEXT_ALIGN_TOPCENTER: x -= w * 0.5; break;
    case TEXT_ALIGN_TOPRIGHT: x -= w; break;
    case TEXT_ALIGN_MIDDLELEFT: y -= h * 0.5; break;
    case TEXT_ALIGN_MIDDLECENTER: x -= w * 0.5; y -= h * 0.5; break;
    case TEXT_ALIGN_MIDDLERIGHT: x -= w; y -= h * 0.5; break;
    case TEXT_ALIGN_BOTTOMLEFT: y -= h; break;
    case TEXT_ALIGN_BOTTOMCENTER: x -= w * 0.5; y -= h; break;
    case TEXT_ALIGN_BOTTOMRIGHT: x -= w; y -= h; break;
  }

  if (pX) *pX = x;
  if (pY) *pY = y;
}

//------------------------------------------------------------------------------
void helperRealign(float* pX, float* pY, float w, float h, enum TextAlign fromAlignment, enum TextAlign toAlignment)
{
  if (fromAlignment == toAlignment) return;

  float x = 0, y = 0;
  if (pX) x = *pX;
  if (pY) y = *pY;

  helperAlign(&x, &y, w, h, fromAlignment);
  switch (toAlignment)
  {
    case TEXT_ALIGN_TOPLEFT: break;
    case TEXT_ALIGN_TOPCENTER: x += w * 0.5; break;
    case TEXT_ALIGN_TOPRIGHT: x += w; break;
    case TEXT_ALIGN_MIDDLELEFT: y += h * 0.5; break;
    case TEXT_ALIGN_MIDDLECENTER: x += w * 0.5; y += h * 0.5; break;
    case TEXT_ALIGN_MIDDLERIGHT: x += w; y += h * 0.5; break;
    case TEXT_ALIGN_BOTTOMLEFT: y += h; break;
    case TEXT_ALIGN_BOTTOMCENTER: x += w * 0.5; y += h; break;
    case TEXT_ALIGN_BOTTOMRIGHT: x += w; y += h; break;
  }

  if (pX) *pX = x;
  if (pY) *pY = y;
}

//------------------------------------------------------------------------------
//------------------------------------ DRAW ------------------------------------
//------------------------------------------------------------------------------
void gfxHelperDrawNativeBox(float x, float y, float w, float h, u32 color)
{
  if (w <= 0 || h <= 0) return;

  // snap aligned edges together so adjacent boxes keep their spacing
  float edges[4] = { x, y, x + w, y + h };
  int i;
  for (i = 0; i < 4; ++i) {
    float rounded = edges[i] + 0.5f;
    int pixel = (int)rounded;
    if (pixel > rounded) --pixel;
    edges[i] = pixel;
  }

  // keep positive subpixel boxes visible without padding every height
  if (edges[2] <= edges[0]) edges[2] = edges[0] + 1;
  if (edges[3] <= edges[1]) edges[3] = edges[1] + 1;

  // the game truncates scaled vertices; stay clear of float rounding at edges
  for (i = 0; i < 4; ++i)
    edges[i] += edges[i] < 0 ? -0.5f : 0.5f;
  gfxPixelSpaceBox(edges[0], edges[1], edges[2] - edges[0], edges[3] - edges[1], color);
}

//------------------------------------------------------------------------------
void gfxHelperDrawBox(float anchorX, float anchorY, float offsetX, float offsetY, float w, float h, u32 color, enum TextAlign alignment, enum COMMON_DZO_DRAW_TYPE dzoDrawType)
{
  // pass to dzo
  if (dzoDrawType > 0 && PATCH_DZO_INTEROP_FUNCS && isInGame()) {
    CustomDzoCommandDrawBox_t boxCmd;
    boxCmd.X = OFFSET_TO_DZO_X(offsetX);
    boxCmd.Y = OFFSET_TO_DZO_Y(offsetY);
    boxCmd.AnchorX = anchorX / SCREEN_WIDTH;
    boxCmd.AnchorY = anchorY / SCREEN_HEIGHT;
    boxCmd.W = w / SCREEN_HEIGHT;
    boxCmd.H = h / SCREEN_HEIGHT;
    boxCmd.Color = color;
    boxCmd.Alignment = alignment;
    boxCmd.Stretch = dzoDrawType == COMMON_DZO_DRAW_STRETCHED;
    PATCH_DZO_INTEROP_FUNCS->SendCustomCommandToClient(CUSTOM_DZO_CMD_ID_DRAW_BOX, sizeof(boxCmd), &boxCmd);
  }

  // draw
  if (dzoDrawType != COMMON_DZO_DRAW_ONLY) {
    float x = anchorX + offsetX;
    float y = anchorY + offsetY;
    helperAlign(&x, &y, w, h, alignment);
    gfxHelperDrawNativeBox(x, y, w, h, color);
  }
}

//------------------------------------------------------------------------------
void gfxHelperDrawBox_WS(VECTOR worldPosition, float w, float h, u32 color, enum TextAlign alignment, enum COMMON_DZO_DRAW_TYPE dzoDrawType)
{
  if (!isInGame()) return;

  int x,y;
  if (gfxWorldSpaceToScreenSpace(worldPosition, &x, &y)) {
    // pass to dzo
    if (dzoDrawType > 0 && PATCH_DZO_INTEROP_FUNCS) {
      CustomDzoCommandDrawWSBox_t boxCmd;
      vector_copy(boxCmd.Position, worldPosition);
      boxCmd.W = w / SCREEN_HEIGHT;
      boxCmd.H = h / SCREEN_HEIGHT;
      boxCmd.Color = color;
      boxCmd.Alignment = alignment;
      PATCH_DZO_INTEROP_FUNCS->SendCustomCommandToClient(CUSTOM_DZO_CMD_ID_DRAW_WS_BOX, sizeof(boxCmd), &boxCmd);
    }

    // draw
    if (dzoDrawType != COMMON_DZO_DRAW_ONLY) {
      float fx = x, fy = y;
      helperAlign(&fx, &fy, w, h, alignment);
      gfxHelperDrawNativeBox(fx, fy, w, h, color);
    }
  }
}

//------------------------------------------------------------------------------
void gfxHelperDrawText(float anchorX, float anchorY, float offsetX, float offsetY, float scale, u32 color, char* str, int length, enum TextAlign alignment, enum COMMON_DZO_DRAW_TYPE dzoDrawType)
{
  // pass to dzo
  if (dzoDrawType > 0 && PATCH_DZO_INTEROP_FUNCS && isInGame()) {
    CustomDzoCommandDrawText_t textCmd;
    textCmd.X = OFFSET_TO_DZO_X(offsetX);
    textCmd.Y = OFFSET_TO_DZO_Y(offsetY);
    textCmd.Scale = scale;
    textCmd.Alignment = alignment;
    textCmd.Color = color;
    textCmd.AnchorX = anchorX / SCREEN_WIDTH;
    textCmd.AnchorY = anchorY / SCREEN_HEIGHT;
    memset(textCmd.Text, 0, sizeof(textCmd.Text));
    safe_strcpy(textCmd.Text, str, (length >= 0 && length < 64) ? (length + 1) : 64);
    PATCH_DZO_INTEROP_FUNCS->SendCustomCommandToClient(CUSTOM_DZO_CMD_ID_DRAW_TEXT, sizeof(textCmd), &textCmd);
  }

  // draw
  if (dzoDrawType != COMMON_DZO_DRAW_ONLY) {
    gfxScreenSpaceText(anchorX + offsetX, anchorY + offsetY, scale, scale, color, str, length, alignment);
  }
}

//------------------------------------------------------------------------------
void gfxHelperDrawText_WS(VECTOR worldPosition, float scale, u32 color, char* str, int length, enum TextAlign alignment, enum COMMON_DZO_DRAW_TYPE dzoDrawType)
{
  if (!isInGame()) return;

  int x,y;
  if (gfxWorldSpaceToScreenSpace(worldPosition, &x, &y)) {
    // pass to dzo
    if (dzoDrawType > 0 && PATCH_DZO_INTEROP_FUNCS) {
      CustomDzoCommandDrawWSText_t textCmd;
      vector_copy(textCmd.Position, worldPosition);
      textCmd.Scale = scale;
      textCmd.Alignment = alignment;
      textCmd.Color = color;
      memset(textCmd.Text, 0, sizeof(textCmd.Text));
      safe_strcpy(textCmd.Text, str, (length >= 0 && length < 64) ? (length + 1) : 64);
      PATCH_DZO_INTEROP_FUNCS->SendCustomCommandToClient(CUSTOM_DZO_CMD_ID_DRAW_WS_TEXT, sizeof(textCmd), &textCmd);
    }

    // draw
    if (dzoDrawType != COMMON_DZO_DRAW_ONLY) {
      gfxScreenSpaceText(x, y, scale, scale, color, str, length, alignment);
    }
  }
}

//------------------------------------------------------------------------------
float gfxHelperDrawTextWindow(float anchorX, float anchorY, float offsetX, float offsetY, float width, float height, float textOffsetX, float textOffsetY, float scale, u32 color, char* str, int length, enum TextAlign alignment, enum FontWindowFlags flags, enum COMMON_DZO_DRAW_TYPE dzoDrawType)
{
  float fx = anchorX + offsetX;
  float fy = anchorY + offsetY;
  //helperAlign(&fx, &fy, width, height, alignment);

  if (alignment >= TEXT_ALIGN_MIDDLELEFT && alignment <= TEXT_ALIGN_MIDDLERIGHT)
    flags |= FONT_WINDOW_FLAGS_V_ALIGN_CENTER;
  if ((alignment % 3) == 1)
    flags |= FONT_WINDOW_FLAGS_H_ALIGN_CENTER;

  struct FontWindow fontWindow = {
    .windowLeft = fx,
    .windowRight = fx + width,
    .windowTop = fy,
    .windowBottom = fy + height,
    .textX = fx + textOffsetX,
    .textY = fy + textOffsetY,
    .maxWidth = width,
    .maxHeight = height,
    .lineSpacing = 16 * scale,
    .flags = flags,
    //.subPixelX = (short)((fx + textOffsetX)*2) % 2,
    //.subPixelY = (short)((fy + textOffsetY)*2) % 2,
    .shadowOffsetX = 1,
    .shadowOffsetY = 1
  };

  if ((flags & FONT_WINDOW_FLAGS_V_ALIGN_CENTER)) {
    fontWindow.windowTop = fy - height*0.5;
    fontWindow.windowBottom = fy + height*0.5;
  }

  if ((flags & FONT_WINDOW_FLAGS_H_ALIGN_CENTER)) {
    fontWindow.windowLeft = fx - width*0.5;
    fontWindow.windowRight = fx + width*0.5;
  }

  // pass to dzo
  if (dzoDrawType > 0 && PATCH_DZO_INTEROP_FUNCS && isInGame()) {
    char msgBuf[2048];
    CustomDzoCommandDrawTextWindowVarStr_t textCmd;

    int maxStrLen = sizeof(msgBuf) - sizeof(textCmd);
    int strLen = length < 0 ? strlen(str) : length;
    if (strLen > maxStrLen) strLen = maxStrLen;

    textCmd.X = OFFSET_TO_DZO_X(offsetX);
    textCmd.Y = OFFSET_TO_DZO_Y(offsetY);
    textCmd.TextX = OFFSET_TO_DZO_X(textOffsetX);
    textCmd.TextY = OFFSET_TO_DZO_Y(textOffsetY);
    textCmd.Width = width / SCREEN_HEIGHT;
    textCmd.Height = height / SCREEN_HEIGHT;
    textCmd.Scale = scale;
    textCmd.Alignment = alignment;
    textCmd.Flags = flags;
    textCmd.Color = color;
    textCmd.AnchorX = anchorX / SCREEN_WIDTH;
    textCmd.AnchorY = anchorY / SCREEN_HEIGHT;
    textCmd.TextLen = strLen;
    memcpy(msgBuf, &textCmd, sizeof(textCmd));
    memcpy(&msgBuf[sizeof(textCmd)], str, strLen);
    PATCH_DZO_INTEROP_FUNCS->SendCustomCommandToClient(CUSTOM_DZO_CMD_ID_DRAW_TEXT_WINDOW_VARSTR, sizeof(textCmd) + strLen, msgBuf);
  }

  // draw
  if (dzoDrawType != COMMON_DZO_DRAW_ONLY) {
    gfxScreenSpaceTextWindow(&fontWindow, scale, scale, color, str, length, 0x80000000);
  }

  return fontWindow.maxHeight;
}

//------------------------------------------------------------------------------
void gfxHelperDrawSprite(float anchorX, float anchorY, float offsetX, float offsetY, float w, float h, int texWidth, int texHeight, int texId, u32 color, enum TextAlign alignment, enum COMMON_DZO_DRAW_TYPE dzoDrawType)
{
  // pass to dzo
  if (dzoDrawType > 0 && PATCH_DZO_INTEROP_FUNCS && isInGame()) {
    CustomDzoCommandDrawSprite_t spriteCmd;
    spriteCmd.X = OFFSET_TO_DZO_X(offsetX);
    spriteCmd.Y = OFFSET_TO_DZO_Y(offsetY);
    spriteCmd.Alignment = alignment;
    spriteCmd.AnchorX = anchorX / SCREEN_WIDTH;
    spriteCmd.AnchorY = anchorY / SCREEN_HEIGHT;
    spriteCmd.W = w / SCREEN_HEIGHT;
    spriteCmd.H = h / SCREEN_HEIGHT;
    spriteCmd.SpriteId = texId;
    spriteCmd.CustomSpriteId = 0;
    spriteCmd.Stretch = dzoDrawType == COMMON_DZO_DRAW_STRETCHED;
    spriteCmd.Color = color;
    PATCH_DZO_INTEROP_FUNCS->SendCustomCommandToClient(CUSTOM_DZO_CMD_ID_DRAW_SPRITE, sizeof(spriteCmd), &spriteCmd);
  }

  // draw
  if (dzoDrawType != COMMON_DZO_DRAW_ONLY) {
    float x = anchorX + offsetX;
    float y = anchorY + offsetY;
    helperAlign(&x, &y, w, h, alignment);
    gfxDrawSprite(x, y, w, h, 0, 0, texWidth, texHeight, color, gfxGetFrameTex(texId));
  }
}

//------------------------------------------------------------------------------
void gfxHelperDrawSprite_WS(VECTOR worldPosition, float w, float h, int texWidth, int texHeight, int texId, u32 color, enum TextAlign alignment, enum COMMON_DZO_DRAW_TYPE dzoDrawType)
{
  if (!isInGame()) return;

  int x,y;
  if (gfxWorldSpaceToScreenSpace(worldPosition, &x, &y)) {

    // pass to dzo
    if (dzoDrawType > 0 && PATCH_DZO_INTEROP_FUNCS) {
      CustomDzoCommandDrawWSSprite_t spriteCmd;
      vector_copy(spriteCmd.Position, worldPosition);
      spriteCmd.Alignment = alignment;
      spriteCmd.W = w / SCREEN_HEIGHT;
      spriteCmd.H = h / SCREEN_HEIGHT;
      spriteCmd.SpriteId = texId;
      spriteCmd.CustomSpriteId = 0;
      spriteCmd.Color = color;
      PATCH_DZO_INTEROP_FUNCS->SendCustomCommandToClient(CUSTOM_DZO_CMD_ID_DRAW_WS_SPRITE, sizeof(spriteCmd), &spriteCmd);
    }

    // draw
    if (dzoDrawType != COMMON_DZO_DRAW_ONLY) {
      float fx = x, fy = y;
      helperAlign(&fx, &fy, w, h, alignment);
      gfxDrawSprite(fx, fy, w, h, 0, 0, texWidth, texHeight, color, gfxGetFrameTex(texId));
    }
  }
}

//------------------------------------------------------------------------------
void gfxHelperDrawBillboardQuad(VECTOR worldPosition, float offsetX, float offsetY, float w, float h, int texId, u32 color)
{
  if (!isInGame() || w <= 0 || h <= 0) return;

  GameCamera* camera = cameraGetGameCamera(0);
  if (!camera) return;

  // face the camera
  MATRIX world;
  matrix_unit(world);
  memcpy(world, camera->uMtx, sizeof(VECTOR) * 3);
  vector_copy(&world[12], worldPosition);
  world[15] = 1;

  float left = w * 0.5 - offsetX;
  float right = -w * 0.5 - offsetX;
  float top = h * 0.5 + offsetY;
  float bottom = -h * 0.5 + offsetY;
  VECTOR corners[4] = {
    {0, left, top, 1},
    {0, right, top, 1},
    {0, left, bottom, 1},
    {0, right, bottom, 1}
  };

  // set draw args
  struct QuadDef quad;
  gfxResetQuad(&quad);
  int i;
  for (i = 0; i < 4; ++i) {
    vector_copy(quad.VertexPositions[i], corners[i]);
    quad.VertexColors[i] = color;
  }
  quad.VertexUVs[0] = (struct UV){0, 0};
  quad.VertexUVs[1] = (struct UV){1, 0};
  quad.VertexUVs[2] = (struct UV){0, 1};
  quad.VertexUVs[3] = (struct UV){1, 1};
  quad.Clamp = 0x0000000100000001;
  quad.Tex0 = gfxGetFrameTex(texId);
  quad.Tex1 = 0xFF9000000260;
  quad.Alpha = 0x8000000044;

  // draw
  gfxDrawQuad((void*)0x00222590, &quad, world, 1);
}
