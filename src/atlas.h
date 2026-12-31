#pragma once

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <vector>
#include <string>
#include "types.h"
#include "map.h"

struct SpriteRect {
    float u0, v0, u1, v1;
    int w, h;
};

struct GlyphInfo {
    float u0, v0, u1, v1;
    int w, h;
    int advance;
};

class FontAtlas {
public:
    GLuint texId = 0;
    int texW = 512, texH = 512;
    int lineHeight = 18;
    GlyphInfo glyphs[128]{};

    bool build(const char* faceName, int pixelHeight, bool bold = false);
    void destroy();
    float measureWidth(const std::string& text) const;
    void drawText(float x, float y, const std::string& text, Color col, bool shadow = true) const;
    void drawTextCentered(float cx, float y, const std::string& text, Color col, bool shadow = true) const;
};

class GameAtlas {
public:
    GLuint terrainTex = 0;
    int terrainW = MAP_W * TILE_SIZE;
    int terrainH = MAP_H * TILE_SIZE;

    GLuint spriteTex = 0;
    int spriteW = 1024;
    int spriteH = 1024;

    GLuint minimapTex = 0;
    int miniW = MAP_W * 2;
    int miniH = MAP_H * 2;

    FontAtlas fontSmall; // 15px
    FontAtlas fontMed;   // 18px
    FontAtlas fontLarge; // 22px

    SpriteRect objSprites[static_cast<int>(ObjType::COUNT)]{};
    SpriteRect bunkVariants[4]{};
    SpriteRect stumpSprite{};

    // High-detail normal-shaded 24x24 top-down Songs of Syx character sprites per Role!
    static constexpr int ROLE_COUNT = static_cast<int>(Role::COUNT);
    SpriteRect charSprites[ROLE_COUNT][4]{};

    // Sculpted top-down animals (Pig, Sheep, Cow, Horse, Deer, Wolf)
    SpriteRect animalSprites[6]{};

    bool buildAll(const WorldMap& map);
    void destroy();

private:
    void buildTerrainTexture(const WorldMap& map);
    void buildSpriteTexture();
    void buildMinimapTexture(const WorldMap& map);
};
