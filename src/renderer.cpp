#include "renderer.h"
#include <cmath>
#include <algorithm>
#include <vector>

static constexpr float PI = 3.14159265f;

Vec2 Renderer::screenToWorld(float sx, float sy, int viewW, int viewH) const {
    return {
        (sx - viewW * 0.5f) / zoom + camX,
        (sy - viewH * 0.5f) / zoom + camY
    };
}

Vec2 Renderer::worldToScreen(float wx, float wy, int viewW, int viewH) const {
    return {
        (wx - camX) * zoom + viewW * 0.5f,
        (wy - camY) * zoom + viewH * 0.5f
    };
}

Renderer::Daylight Renderer::computeDaylight(float hour) const {
    Daylight d{};
    if (hour >= 5.5f && hour <= 19.5f) {
        float t = (hour - 5.5f) / 14.0f;
        d.shadowDx = (t - 0.5f) * 14.0f;
        d.shadowDy = 4.0f + std::fabs(t - 0.5f) * 5.0f;
        d.shadowAlpha = 0.36f + std::sin(t * PI) * 0.16f;
    } else {
        d.shadowDx = 4.0f;
        d.shadowDy = 5.0f;
        d.shadowAlpha = 0.22f;
    }

    if (hour >= 5.0f && hour < 7.5f) {
        float k = (hour - 5.0f) / 2.5f;
        d.r = 14.0f + k * 42.0f; d.g = 18.0f + k * 24.0f; d.b = 44.0f - k * 14.0f;
        d.darkness = (1.0f - k) * 0.62f;
        d.torchStrength = (1.0f - k) * 0.85f + 0.30f;
    } else if (hour >= 7.5f && hour < 16.5f) {
        d.r = 20.0f; d.g = 18.0f; d.b = 12.0f;
        d.darkness = 0.03f;
        d.torchStrength = 0.34f; // Warm indoor candles/braziers still glow like Ref Img 3!
    } else if (hour >= 16.5f && hour < 20.0f) {
        float k = (hour - 16.5f) / 3.5f;
        if (k < 0.5f) {
            float u = k * 2.0f;
            d.r = 62.0f + u * 28.0f; d.g = 28.0f + u * 6.0f; d.b = 14.0f + u * 22.0f;
            d.darkness = 0.05f + u * 0.24f;
        } else {
            float u = (k - 0.5f) * 2.0f;
            d.r = 90.0f - u * 78.0f; d.g = 34.0f - u * 18.0f; d.b = 36.0f + u * 10.0f;
            d.darkness = 0.29f + u * 0.39f;
        }
        d.torchStrength = 0.40f + k * 0.65f;
    } else {
        d.r = 10.0f; d.g = 14.0f; d.b = 34.0f;
        d.darkness = 0.68f;
        d.torchStrength = 1.05f;
    }
    return d;
}

void Renderer::drawSpriteQuad(const SpriteRect& sr, float x, float y, float w, float h) const {
    glBegin(GL_QUADS);
    glTexCoord2f(sr.u0, sr.v0); glVertex2f(x, y);
    glTexCoord2f(sr.u1, sr.v0); glVertex2f(x + w, y);
    glTexCoord2f(sr.u1, sr.v1); glVertex2f(x + w, y + h);
    glTexCoord2f(sr.u0, sr.v1); glVertex2f(x, y + h);
    glEnd();
}

void Renderer::drawFilledRect(float x, float y, float w, float h, Color c) const {
    glColor4ub(c.r, c.g, c.b, c.a);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}

void Renderer::drawOutlineRect(float x, float y, float w, float h, Color c, float lineW) const {
    glLineWidth(lineW);
    glColor4ub(c.r, c.g, c.b, c.a);
    glBegin(GL_LINE_LOOP);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}

void Renderer::drawCircle(float cx, float cy, float rx, float ry, Color c, int segs) const {
    glColor4ub(c.r, c.g, c.b, c.a);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(cx, cy);
    for (int i = 0; i <= segs; ++i) {
        float a = (float(i) / segs) * 2.0f * PI;
        glVertex2f(cx + std::cos(a) * rx, cy + std::sin(a) * ry);
    }
    glEnd();
}

void Renderer::drawRadialGlow(float cx, float cy, float radius, Color inner, float alpha) const {
    const int segs = 24;
    glBegin(GL_TRIANGLE_FAN);
    glColor4ub(inner.r, inner.g, inner.b, static_cast<uint8_t>(clampf(alpha * 255.0f, 0.0f, 255.0f)));
    glVertex2f(cx, cy);
    glColor4ub(inner.r, inner.g, inner.b, 0);
    for (int i = 0; i <= segs; ++i) {
        float a = (float(i) / segs) * 2.0f * PI;
        glVertex2f(cx + std::cos(a) * radius, cy + std::sin(a) * radius);
    }
    glEnd();
}

// Realistic pre-baked 24x24 normal-shaded Songs of Syx character sprite!
void Renderer::drawCharacter(const Agent& a, const GameAtlas& atlas, float timeSec) const {
    glPushMatrix();
    glTranslatef(std::round(a.x), std::round(a.y), 0.0f);

    if (a.state == AgentState::Sleeping) {
        drawCircle(0.0f, -1.0f, 3.8f, 3.4f, a.skinColor, 12);
        drawFilledRect(-3.5f, -4.5f, 7.0f, 2.8f, a.hairColor);
        if (a.role == Role::Lord) drawFilledRect(4.0f, -5.0f, 3.0f, 2.0f, {214, 174, 64, 255});
        glPopMatrix();
        return;
    }

    if (!a.alive) {
        // Slain corpse lying sideways on the ground!
        glRotatef(65.0f, 0.0f, 0.0f, 1.0f);
        int roleIdx = std::clamp(static_cast<int>(a.role), 0, GameAtlas::ROLE_COUNT - 1);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, atlas.spriteTex);
        glColor4ub(165, 130, 125, 235);
        drawSpriteQuad(atlas.charSprites[roleIdx][0], -10.0f, -10.0f, 20.0f, 20.0f);
        glDisable(GL_TEXTURE_2D);
        glPopMatrix();
        return;
    }

    if (a.state == AgentState::Bowing) {
        // Subtle respectful/cowering lean forward!
        glScalef(0.92f, 1.08f, 1.0f);
    }

    glRotatef((a.dir + PI * 0.5f) * 180.0f / PI, 0.0f, 0.0f, 1.0f);

    int roleIdx = std::clamp(static_cast<int>(a.role), 0, GameAtlas::ROLE_COUNT - 1);
    int frame = 0;
    if (a.carrying > 0) frame = 3;
    else if (a.moving) frame = (std::sin(timeSec * 12.0f + a.id * 1.7f) >= 0.0f) ? 1 : 2;

    const SpriteRect& sr = atlas.charSprites[roleIdx][frame];
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, atlas.spriteTex);
    glColor4ub(255, 255, 255, 255);
    drawSpriteQuad(sr, -11.0f, -11.0f, 22.0f, 22.0f);
    glDisable(GL_TEXTURE_2D);

    // Gleaming unsheathed steel longsword when Lord (or traitor!) draws steel!
    if (a.swordDrawn) {
        drawFilledRect(4.5f, -16.0f, 2.0f, 13.0f, {218, 228, 240, 255});
        drawFilledRect(5.2f, -16.0f, 0.8f, 13.0f, {255, 255, 255, 255});
        drawFilledRect(3.0f, -4.0f, 5.0f, 1.6f, {214, 174, 62, 255}); // golden crossguard
    }

    glPopMatrix();
}

void Renderer::renderWorld(const Simulation& sim, const GameAtlas& atlas, int selectedAgentId,
                           const WorldObject* hoverObj, int viewW, int viewH, float timeSec) {
    zoom += (targetZoom - zoom) * 0.16f;
    if (followPlayer && !sim.agents.empty()) {
        camX += (sim.player().x - camX) * 0.12f;
        camY += (sim.player().y - camY) * 0.12f;
    }
    camX = clampf(camX, 80.0f, float(MAP_W * TILE_SIZE - 80));
    camY = clampf(camY, 80.0f, float(MAP_H * TILE_SIZE - 80));

    Daylight dl = computeDaylight(sim.hour);

    glViewport(0, 0, viewW, viewH);
    glClearColor(0.09f, 0.085f, 0.075f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, double(viewW), double(viewH), 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Enter World Transform
    glPushMatrix();
    glTranslatef(std::round(viewW * 0.5f), std::round(viewH * 0.5f), 0.0f);
    glScalef(zoom, zoom, 1.0f);
    glTranslatef(-std::round(camX), -std::round(camY), 0.0f);

    float halfW = viewW / (2.0f * zoom) + 48.0f;
    float halfH = viewH / (2.0f * zoom) + 48.0f;
    float minWX = std::max(0.0f, camX - halfW);
    float maxWX = std::min(float(atlas.terrainW), camX + halfW);
    float minWY = std::max(0.0f, camY - halfH);
    float maxWY = std::min(float(atlas.terrainH), camY + halfH);

    // 1. Pre-baked Songs of Syx terrain + edge-aware walls
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, atlas.terrainTex);
    glColor4ub(255, 255, 255, 255);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(float(atlas.terrainW), 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex2f(float(atlas.terrainW), float(atlas.terrainH));
    glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, float(atlas.terrainH));
    glEnd();
    glDisable(GL_TEXTURE_2D);

    // 2. Dynamic directional wall & hedge drop shadows onto adjacent floor tiles
    int tx0 = std::max(0, int(minWX / TILE_SIZE) - 1);
    int tx1 = std::min(sim.map.w - 1, int(maxWX / TILE_SIZE) + 1);
    int ty0 = std::max(0, int(minWY / TILE_SIZE) - 1);
    int ty1 = std::min(sim.map.h - 1, int(maxWY / TILE_SIZE) + 1);
    uint8_t sAlpha = static_cast<uint8_t>(dl.shadowAlpha * 255.0f);
    int sdx = static_cast<int>(std::round(dl.shadowDx));
    int sdy = static_cast<int>(std::round(dl.shadowDy));

    glColor4ub(8, 7, 6, sAlpha);
    glBegin(GL_QUADS);
    for (int ty = ty0; ty <= ty1; ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            if (!sim.map.isShadowCaster(sim.map.getTile(tx, ty))) continue;
            // Only cast shadow onto non-wall neighbor space for crisp Songs of Syx depth!
            int checkX = tx + (sdx >= 0 ? 1 : -1);
            int checkY = ty + (sdy >= 0 ? 1 : -1);
            if (sim.map.isShadowCaster(sim.map.getTile(checkX, ty)) && sim.map.isShadowCaster(sim.map.getTile(tx, checkY))) continue;
            float sx = float(tx * TILE_SIZE + sdx);
            float sy = float(ty * TILE_SIZE + sdy);
            glVertex2f(sx, sy);
            glVertex2f(sx + TILE_SIZE, sy);
            glVertex2f(sx + TILE_SIZE, sy + TILE_SIZE);
            glVertex2f(sx, sy + TILE_SIZE);
        }
    }
    glEnd();

    // 3. Furniture & Props (cast shadows first, then textured sprites)
    std::vector<const WorldObject*> trees;
    for (const auto& o : sim.map.objects) {
        float ox = float(o.tx * TILE_SIZE), oy = float(o.ty * TILE_SIZE);
        float ow = float(o.w * TILE_SIZE),  oh = float(o.h * TILE_SIZE);
        if (ox + ow < minWX || ox > maxWX || oy + oh < minWY || oy > maxWY) continue;
        if (o.type == ObjType::TreeOak) { trees.push_back(&o); continue; }
        // Multi-pass soft directional drop shadow (core + wider penumbra!)
        if (o.type == ObjType::Brazier || o.type == ObjType::Statue || o.type == ObjType::Fountain) {
            float rad = ow * 0.42f;
            drawCircle(ox + ow * 0.5f + sdx * 0.58f, oy + oh * 0.5f + sdy * 0.58f + 1.5f, rad * 1.12f, rad * 0.95f, {6, 5, 4, static_cast<uint8_t>(sAlpha * 0.52f)}, 16);
            drawCircle(ox + ow * 0.5f + sdx * 0.36f, oy + oh * 0.5f + sdy * 0.36f + 1.0f, rad * 0.92f, rad * 0.80f, {5, 4, 3, static_cast<uint8_t>(sAlpha * 0.85f)}, 16);
        } else {
            drawFilledRect(ox + sdx * 0.58f + 1.5f, oy + sdy * 0.58f + 2.5f, ow, oh, {6, 5, 4, static_cast<uint8_t>(sAlpha * 0.45f)});
            drawFilledRect(ox + sdx * 0.35f + 1.0f, oy + sdy * 0.35f + 1.5f, ow - 1.0f, oh - 1.0f, {6, 5, 4, static_cast<uint8_t>(sAlpha * 0.80f)});
        }
    }

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, atlas.spriteTex);
    glColor4ub(255, 255, 255, 255);
    for (const auto& o : sim.map.objects) {
        float ox = float(o.tx * TILE_SIZE), oy = float(o.ty * TILE_SIZE);
        float ow = float(o.w * TILE_SIZE),  oh = float(o.h * TILE_SIZE);
        if (ox + ow < minWX || ox > maxWX || oy + oh < minWY || oy > maxWY) continue;
        if (o.type == ObjType::TreeOak) continue;
        const SpriteRect& sr = (o.type == ObjType::Bunk) ? atlas.bunkVariants[o.variant & 3] : atlas.objSprites[static_cast<int>(o.type)];
        drawSpriteQuad(sr, ox, oy, ow, oh);
    }
    glDisable(GL_TEXTURE_2D);

    // Animated flickering flames ONLY on LIT fires (fuel > 0.5) & hover highlight!
    for (const auto& o : sim.map.objects) {
        float ox = float(o.tx * TILE_SIZE), oy = float(o.ty * TILE_SIZE);
        float ow = float(o.w * TILE_SIZE),  oh = float(o.h * TILE_SIZE);
        if (ox + ow < minWX || ox > maxWX || oy + oh < minWY || oy > maxWY) continue;
        if (o.hasLight && (!o.burnsFuel || o.fuel > 0.5f)) {
            float fl = 0.5f + 0.5f * std::sin(timeSec * 14.0f + o.id * 2.1f);
            Color fc = (fl > 0.5f) ? Color{255, 224, 96, 255} : Color{255, 146, 48, 255};
            drawFilledRect(ox + ow * 0.5f - 1.5f, oy + oh * 0.5f - 1.5f, 3.0f, 3.0f, fc);
        } else if (o.burnsFuel && o.fuel <= 0.5f) {
            // Cold extinguished ash core!
            drawFilledRect(ox + ow * 0.5f - 2.5f, oy + oh * 0.5f - 2.5f, 5.0f, 5.0f, {36, 34, 34, 220});
        }
        if (hoverObj && hoverObj->id == o.id) {
            drawOutlineRect(ox + 0.5f, oy + 0.5f, ow - 1.0f, oh - 1.0f, {240, 206, 102, 235}, 1.5f);
        }
    }

    // Bloodstains from executions, murders, or wolf kills
    for (const auto& bs : sim.bloodStains) {
        if (bs.x < minWX - 20 || bs.x > maxWX + 20 || bs.y < minWY - 20 || bs.y > maxWY + 20) continue;
        drawCircle(bs.x, bs.y, bs.radius, bs.radius * 0.78f, {104, 16, 16, 185}, 12);
    }

    // 4. Player walk path dots
    if (!sim.player().path.empty()) {
        for (const auto& nd : sim.player().path) {
            drawFilledRect((nd.x + 0.5f) * TILE_SIZE - 1.2f, (nd.y + 0.5f) * TILE_SIZE - 1.2f, 2.4f, 2.4f, {236, 196, 84, 150});
        }
    }

    // 4.5. Render Living Farm Animals (Pigs, Sheep, Cows in East Pastures!)
    for (const auto& an : sim.animals) {
        if (!an.alive) continue;
        if (an.x < minWX - 20 || an.x > maxWX + 20 || an.y < minWY - 20 || an.y > maxWY + 20) continue;
        float sc = 0.68f + an.growth * 0.42f;
        float sz = (an.kind == AnimalKind::Cow ? 18.0f : 14.0f) * sc;
        drawCircle(an.x + sdx * 0.25f, an.y + sdy * 0.25f + 1.5f, sz * 0.36f, sz * 0.28f, {5, 4, 3, static_cast<uint8_t>(sAlpha * 0.85f)}, 10);
        glPushMatrix();
        glTranslatef(std::round(an.x), std::round(an.y), 0.0f);
        glRotatef((an.dir + PI * 0.5f) * 180.0f / PI, 0.0f, 0.0f, 1.0f);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, atlas.spriteTex);
        glColor4ub(255, 255, 255, 255);
        drawSpriteQuad(atlas.animalSprites[static_cast<int>(an.kind)], -sz * 0.5f, -sz * 0.5f, sz, sz);
        glDisable(GL_TEXTURE_2D);
        glPopMatrix();
    }

    // 5. All Agents (sorted by Y)
    std::vector<const Agent*> vis;
    vis.reserve(sim.agents.size());
    for (const auto& a : sim.agents) {
        if (a.x >= minWX - 20.0f && a.x <= maxWX + 20.0f && a.y >= minWY - 20.0f && a.y <= maxWY + 20.0f) vis.push_back(&a);
    }
    std::sort(vis.begin(), vis.end(), [](const Agent* a, const Agent* b) { return a->y < b->y; });

    for (const auto* a : vis) {
        // Multi-pass soft directional Songs of Syx character shadow
        drawCircle(a->x + sdx * 0.45f, a->y + sdy * 0.45f + 2.5f, 7.6f, 5.4f, {5, 4, 3, static_cast<uint8_t>(sAlpha * 0.55f)}, 14);
        drawCircle(a->x + sdx * 0.25f, a->y + sdy * 0.25f + 1.8f, 5.8f, 4.2f, {5, 4, 3, static_cast<uint8_t>(std::min(220, int(sAlpha) + 45))}, 14);

        if (a->isPlayer) {
            glLineWidth(1.5f);
            glColor4ub(226, 188, 78, 195);
            glBegin(GL_LINE_LOOP);
            for (int i = 0; i < 20; ++i) {
                float ang = (float(i) / 20.0f) * 2.0f * PI;
                glVertex2f(a->x + std::cos(ang) * 9.5f, a->y + std::sin(ang) * 9.5f);
            }
            glEnd();
        } else if (a->id == selectedAgentId) {
            glLineWidth(1.5f);
            glColor4ub(112, 224, 140, 225);
            glBegin(GL_LINE_LOOP);
            for (int i = 0; i < 20; ++i) {
                float ang = (float(i) / 20.0f) * 2.0f * PI;
                glVertex2f(a->x + std::cos(ang) * 9.5f, a->y + std::sin(ang) * 9.5f);
            }
            glEnd();
        }

        drawCharacter(*a, atlas, timeSec);

        // Urgent bladder/bowel red dot
        if ((a->needs.bladder > 85.0f || a->needs.bowel > 85.0f) && a->state != AgentState::Pissing && a->state != AgentState::Shitting) {
            drawFilledRect(a->x - 2.0f, a->y - 13.0f, 4.0f, 4.0f, {206, 54, 48, 255});
        }
    }

    // 6. Static & Dynamic Growing Forest Trees above characters!
    for (const auto* tr : trees) {
        float ox = float(tr->tx * TILE_SIZE), oy = float(tr->ty * TILE_SIZE);
        drawCircle(ox + 24.0f + sdx * 0.9f, oy + 26.0f + sdy * 0.9f, 19.0f, 16.0f, {8, 10, 6, sAlpha}, 16);
    }
    for (const auto& ft : sim.forestTrees) {
        float cx = (ft.tx + 0.5f) * TILE_SIZE, cy = (ft.ty + 0.5f) * TILE_SIZE;
        if (cx < minWX - 32 || cx > maxWX + 32 || cy < minWY - 32 || cy > maxWY + 32) continue;
        if (!ft.stump) {
            float r = 7.0f + ft.growth * 13.0f;
            drawCircle(cx + sdx * 0.7f, cy + sdy * 0.7f + 2.0f, r, r * 0.85f, {8, 10, 6, sAlpha}, 14);
        }
    }
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, atlas.spriteTex);
    glColor4ub(255, 255, 255, 255);
    for (const auto* tr : trees) {
        drawSpriteQuad(atlas.objSprites[static_cast<int>(ObjType::TreeOak)], float(tr->tx * TILE_SIZE), float(tr->ty * TILE_SIZE), 48.0f, 48.0f);
    }
    for (const auto& ft : sim.forestTrees) {
        float cx = (ft.tx + 0.5f) * TILE_SIZE, cy = (ft.ty + 0.5f) * TILE_SIZE;
        if (cx < minWX - 32 || cx > maxWX + 32 || cy < minWY - 32 || cy > maxWY + 32) continue;
        if (ft.stump) {
            drawSpriteQuad(atlas.stumpSprite, cx - 8.0f, cy - 8.0f, 16.0f, 16.0f);
        } else {
            float sz = 14.0f + ft.growth * 32.0f;
            drawSpriteQuad(atlas.objSprites[static_cast<int>(ObjType::TreeOak)], cx - sz * 0.5f, cy - sz * 0.5f, sz, sz);
        }
    }
    glDisable(GL_TEXTURE_2D);

    // 7. Particles (smoke, sparks, water, blood, woodchips)
    for (const auto& pt : sim.particles) {
        if (pt.type == 3) continue;
        uint8_t a = static_cast<uint8_t>(clampf((pt.life / pt.maxLife) * 255.0f, 0.0f, 255.0f));
        if (pt.type == 0) drawFilledRect(pt.x - 1.5f, pt.y - 1.5f, 3.0f, 3.0f, {188, 182, 172, static_cast<uint8_t>(a * 0.45f)});
        else if (pt.type == 1) drawFilledRect(pt.x, pt.y, 2.0f, 2.0f, {255, 206, 78, a});
        else if (pt.type == 2) drawFilledRect(pt.x, pt.y, 1.8f, 1.8f, {146, 218, 238, static_cast<uint8_t>(a * 0.8f)});
        else if (pt.type == 4) drawFilledRect(pt.x, pt.y, 2.6f, 2.6f, {158, 24, 24, a});
        else if (pt.type == 5) drawFilledRect(pt.x, pt.y, 2.2f, 2.2f, {168, 128, 72, a});
    }

    // 8. Warm Additive Torch/Brazier/Candle Light Pools (ONLY for LIT fires with fuel > 0!)
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    for (const auto& ls : sim.map.lightSources) {
        if (const auto* o = sim.map.getObjectById(ls.objId); o && o->burnsFuel && o->fuel <= 0.5f) continue;
        if (ls.x + ls.radius < minWX || ls.x - ls.radius > maxWX || ls.y + ls.radius < minWY || ls.y - ls.radius > maxWY) continue;
        float flick = 0.93f + 0.07f * std::sin(timeSec * 9.0f + ls.phase);
        float r = ls.radius * 0.82f * flick;
        drawRadialGlow(ls.x, ls.y, r, ls.color, 0.30f * dl.torchStrength);
        drawRadialGlow(ls.x, ls.y, r * 0.42f, {255, 210, 120, 255}, 0.22f * dl.torchStrength);
    }
    // Gentle personal lantern glow around Lord Aldric at night
    if (dl.darkness > 0.2f) {
        drawRadialGlow(sim.player().x, sim.player().y, 75.0f, {255, 200, 120, 255}, 0.24f * dl.darkness);
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glPopMatrix(); // End World Space

    // 9. Atmospheric Day-Night + Rain Overcast Tint & Dynamic Falling Rain Streaks!
    float totalDark = std::min(0.76f, dl.darkness + sim.rainIntensity * 0.14f);
    if (totalDark > 0.04f) {
        drawFilledRect(0.0f, 0.0f, float(viewW), float(viewH), {
            static_cast<uint8_t>(dl.r), static_cast<uint8_t>(dl.g), static_cast<uint8_t>(dl.b),
            static_cast<uint8_t>(totalDark * 210.0f)
        });
    }
    if (sim.rainIntensity > 0.05f) {
        int dropCount = static_cast<int>(sim.rainIntensity * 140.0f);
        glLineWidth(1.0f);
        glColor4ub(175, 198, 218, static_cast<uint8_t>(sim.rainIntensity * 125.0f));
        glBegin(GL_LINES);
        for (int i = 0; i < dropCount; ++i) {
            float rx = std::fmod(hash2Df(i, 7, 901) * viewW + timeSec * 140.0f, float(viewW));
            float ry = std::fmod(hash2Df(7, i, 907) * viewH + timeSec * 680.0f, float(viewH));
            glVertex2f(rx, ry);
            glVertex2f(rx - 4.5f, ry + 16.0f);
        }
        glEnd();
    }

    // 10. Crisp Screen-Space Room Labels, Action Tags, Floating Text & Speech Bubbles (TrueType!)
    if (showRoomLabels && zoom <= 3.3f) {
        for (const auto& room : sim.map.rooms) {
            Vec2 sp = worldToScreen((room.x1 + room.x2 + 1) * 0.5f * TILE_SIZE, (room.y1 + 0.9f) * TILE_SIZE, viewW, viewH);
            if (sp.x < -120 || sp.x > viewW + 120 || sp.y < 50 || sp.y > viewH - 80) continue;
            atlas.fontSmall.drawTextCentered(sp.x, sp.y, room.name, {236, 222, 184, 175}, true);
        }
    }

    for (const auto* a : vis) {
        Vec2 sp = worldToScreen(a->x, a->y, viewW, viewH);
        if (a->state == AgentState::Pissing || a->state == AgentState::Shitting || a->state == AgentState::Protesting || a->state == AgentState::Brawling) {
            std::string tag = (a->state == AgentState::Pissing) ? "PISSING"
                            : (a->state == AgentState::Shitting) ? "SHITTING"
                            : (a->state == AgentState::Protesting ? "STRIKE!" : "BRAWL!");
            Color tc = (a->state == AgentState::Brawling || a->state == AgentState::Protesting) ? Color{236, 92, 78, 255} : Color{242, 220, 146, 255};
            float tw = atlas.fontSmall.measureWidth(tag) + 12.0f;
            drawFilledRect(sp.x - tw * 0.5f, sp.y - 34.0f, tw, 19.0f, {24, 22, 20, 225});
            drawOutlineRect(sp.x - tw * 0.5f, sp.y - 34.0f, tw, 19.0f, tc, 1.0f);
            atlas.fontSmall.drawTextCentered(sp.x, sp.y - 33.0f, tag, tc, true);
        }
        if (!a->speech.empty()) {
            float tw = atlas.fontSmall.measureWidth(a->speech) + 16.0f;
            float bx = sp.x - tw * 0.5f;
            float by = sp.y - 54.0f;
            drawFilledRect(bx, by, tw, 22.0f, {26, 27, 30, 238});
            drawOutlineRect(bx, by, tw, 22.0f, a->isPlayer ? Color{226, 188, 86, 255} : Color{138, 142, 148, 235}, 1.5f);
            atlas.fontSmall.drawTextCentered(sp.x, by + 2.0f, a->speech, {240, 232, 212, 255}, true);
        }
    }

    for (const auto& pt : sim.particles) {
        if (pt.type != 3 || pt.text.empty()) continue;
        Vec2 sp = worldToScreen(pt.x, pt.y, viewW, viewH);
        uint8_t al = static_cast<uint8_t>(clampf((pt.life / pt.maxLife) * 255.0f, 0.0f, 255.0f));
        atlas.fontSmall.drawTextCentered(sp.x, sp.y - 12.0f, pt.text, {246, 218, 118, al}, true);
    }
}
