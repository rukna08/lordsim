#pragma once

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include "types.h"
#include "map.h"
#include "sim.h"
#include "atlas.h"

class Renderer {
public:
    float camX = (CASTLE_OX + 25.0f) * TILE_SIZE;
    float camY = (CASTLE_OY + 12.0f) * TILE_SIZE;
    float zoom = 2.6f;
    float targetZoom = 2.6f;
    bool followPlayer = true;
    bool showRoomLabels = true;

    Vec2 screenToWorld(float sx, float sy, int viewW, int viewH) const;
    Vec2 worldToScreen(float wx, float wy, int viewW, int viewH) const;

    void renderWorld(const Simulation& sim, const GameAtlas& atlas, int selectedAgentId,
                     const WorldObject* hoverObj, int viewW, int viewH, float timeSec);

private:
    struct Daylight {
        float shadowDx, shadowDy, shadowAlpha;
        float r, g, b, darkness, torchStrength;
    };
    Daylight computeDaylight(float hour) const;
    void drawSpriteQuad(const SpriteRect& sr, float x, float y, float w, float h) const;
    void drawFilledRect(float x, float y, float w, float h, Color c) const;
    void drawOutlineRect(float x, float y, float w, float h, Color c, float lineW = 1.0f) const;
    void drawCircle(float cx, float cy, float rx, float ry, Color c, int segs = 16) const;
    void drawRadialGlow(float cx, float cy, float radius, Color inner, float alpha) const;
    void drawCharacter(const Agent& a, const GameAtlas& atlas, float timeSec) const;
};
