#include "atlas.h"
#include <cmath>
#include <cstring>
#include <algorithm>

namespace {

inline float smoothstep(float t) { return t * t * (3.0f - 2.0f * t); }

// Multi-octave 2D value noise for organic stone weathering, wood grain, soil mottling
float valueNoise(float x, float y, uint32_t seed) {
    int x0 = static_cast<int>(std::floor(x));
    int y0 = static_cast<int>(std::floor(y));
    float fx = smoothstep(x - x0);
    float fy = smoothstep(y - y0);
    float v00 = hash2Df(x0, y0, seed);
    float v10 = hash2Df(x0 + 1, y0, seed);
    float v01 = hash2Df(x0, y0 + 1, seed);
    float v11 = hash2Df(x0 + 1, y0 + 1, seed);
    float a = v00 + (v10 - v00) * fx;
    float b = v01 + (v11 - v01) * fx;
    return a + (b - a) * fy;
}

float fbm(float x, float y, uint32_t seed) {
    return valueNoise(x, y, seed) * 0.58f
         + valueNoise(x * 2.03f, y * 2.03f, seed + 17) * 0.28f
         + valueNoise(x * 4.07f, y * 4.07f, seed + 53) * 0.14f;
}

Color shadeColor(Color c, float factor) {
    return {
        static_cast<uint8_t>(std::clamp(int(c.r * factor), 0, 255)),
        static_cast<uint8_t>(std::clamp(int(c.g * factor), 0, 255)),
        static_cast<uint8_t>(std::clamp(int(c.b * factor), 0, 255)),
        c.a
    };
}

Color mixColor(Color a, Color b, float t) {
    float inv = 1.0f - t;
    return {
        static_cast<uint8_t>(std::clamp(int(a.r * inv + b.r * t), 0, 255)),
        static_cast<uint8_t>(std::clamp(int(a.g * inv + b.g * t), 0, 255)),
        static_cast<uint8_t>(std::clamp(int(a.b * inv + b.b * t), 0, 255)),
        static_cast<uint8_t>(std::clamp(int(a.a * inv + b.a * t), 0, 255))
    };
}

struct PixelCanvas {
    int w, h;
    std::vector<uint8_t> data;

    PixelCanvas(int width, int height) : w(width), h(height), data(width * height * 4, 0) {}

    void set(int x, int y, Color c) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        size_t i = static_cast<size_t>((y * w + x) * 4);
        if (c.a == 255) {
            data[i] = c.r; data[i + 1] = c.g; data[i + 2] = c.b; data[i + 3] = 255;
        } else if (c.a > 0) {
            float a = c.a / 255.0f;
            float inv = 1.0f - a;
            data[i]     = static_cast<uint8_t>(c.r * a + data[i] * inv);
            data[i + 1] = static_cast<uint8_t>(c.g * a + data[i + 1] * inv);
            data[i + 2] = static_cast<uint8_t>(c.b * a + data[i + 2] * inv);
            data[i + 3] = static_cast<uint8_t>(std::min(255, int(data[i + 3]) + int(c.a)));
        }
    }

    Color get(int x, int y) const {
        if (x < 0 || y < 0 || x >= w || y >= h) return {0, 0, 0, 0};
        size_t i = static_cast<size_t>((y * w + x) * 4);
        return {data[i], data[i + 1], data[i + 2], data[i + 3]};
    }

    void rect(int x, int y, int rw, int rh, Color c) {
        for (int yy = y; yy < y + rh; ++yy)
            for (int xx = x; xx < x + rw; ++xx)
                set(xx, yy, c);
    }

    void circle(int cx, int cy, int r, Color c) {
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx)
                if (dx * dx + dy * dy <= r * r) set(cx + dx, cy + dy, c);
    }
};

// Height-map + Albedo mini-canvas: bakes true 3D top-left directional normal shading + micro-grit!
// This is what gives Songs of Syx sprites their sculptural, realistic, non-cartoonish look!
struct SculptSprite {
    int w, h;
    std::vector<Color> albedo;
    std::vector<float> height;
    std::vector<uint8_t> metallic; // 1 = metallic specular sheen

    SculptSprite(int width, int height_)
        : w(width), h(height_), albedo(width * height_, {0,0,0,0}), height(width * height_, 0.0f), metallic(width * height_, 0) {}

    void put(int x, int y, Color c, float z, uint8_t met = 0) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        int i = y * w + x;
        albedo[i] = c;
        height[i] = z;
        metallic[i] = met;
    }

    void fillBox(int x0, int y0, int rw, int rh, Color c, float z, float bevel = 0.25f, uint8_t met = 0, uint32_t grainSeed = 77) {
        for (int y = y0; y < y0 + rh; ++y) {
            for (int x = x0; x < x0 + rw; ++x) {
                float dx = std::min(float(x - x0 + 1), float(x0 + rw - x));
                float dy = std::min(float(y - y0 + 1), float(y0 + rh - y));
                float edge = std::min(1.0f, std::min(dx, dy) / 2.2f);
                float gr = (hash2Df(x, y, grainSeed) - 0.5f) * 0.14f;
                put(x, y, shadeColor(c, 1.0f + gr), z - (1.0f - edge) * bevel, met);
            }
        }
    }

    void fillEllipse(float cx, float cy, float rx, float ry, Color c, float zBase, float domeH, uint8_t met = 0, uint32_t seed = 91) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                float nx = (x + 0.5f - cx) / rx;
                float ny = (y + 0.5f - cy) / ry;
                float d2 = nx * nx + ny * ny;
                if (d2 <= 1.0f) {
                    float dome = std::sqrt(std::max(0.0f, 1.0f - d2)) * domeH;
                    float gr = (hash2Df(x, y, seed) - 0.5f) * 0.15f;
                    put(x, y, shadeColor(c, 1.0f + gr), zBase + dome, met);
                }
            }
        }
    }

    void bakeInto(PixelCanvas& dst, int ox, int oy, bool darkOutline = true) const {
        // Directional top-left medieval sunlight vector
        const float lx = -0.58f, ly = -0.64f, lz = 0.50f;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                Color col = albedo[y * w + x];
                if (col.a == 0) continue;
                float hc = height[y * w + x];
                float hl = (x > 0 && albedo[y * w + x - 1].a)     ? height[y * w + x - 1] : hc - 0.55f;
                float hr = (x + 1 < w && albedo[y * w + x + 1].a) ? height[y * w + x + 1] : hc - 0.55f;
                float hu = (y > 0 && albedo[(y - 1) * w + x].a)   ? height[(y - 1) * w + x] : hc - 0.55f;
                float hd = (y + 1 < h && albedo[(y + 1) * w + x].a)? height[(y + 1) * w + x] : hc - 0.55f;

                float nx = (hl - hr) * 1.15f;
                float ny = (hu - hd) * 1.15f;
                float nz = 0.85f;
                float invL = 1.0f / std::sqrt(nx * nx + ny * ny + nz * nz);
                nx *= invL; ny *= invL; nz *= invL;

                float ndl = std::max(0.0f, nx * lx + ny * ly + nz * lz);
                float light = 0.44f + ndl * 0.82f;

                // Subtle specular glints on steel armor, helmets, halberds & crowns!
                if (metallic[y * w + x]) {
                    float spec = std::pow(std::max(0.0f, nx * -0.45f + ny * -0.50f + nz * 0.74f), 8.0f);
                    light += spec * 0.52f;
                }

                // Subtle edge darkening for crisp separation against weathered stone floors
                if (darkOutline) {
                    bool border = (x == 0 || y == 0 || x == w - 1 || y == h - 1 ||
                                   albedo[y * w + x - 1].a == 0 || albedo[y * w + x + 1].a == 0 ||
                                   albedo[(y - 1) * w + x].a == 0 || albedo[(y + 1) * w + x].a == 0);
                    if (border) light *= 0.62f;
                }

                dst.set(ox + x, oy + y, shadeColor(col, light));
            }
        }
    }
};

GLuint uploadTextureRGBA(int w, int h, const uint8_t* rgba, bool nearest) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return id;
}

} // namespace

// =========================================================================
// CRISP WIN32 TRUETYPE FONT ATLAS
// =========================================================================
bool FontAtlas::build(const char* faceName, int pixelHeight, bool bold) {
    lineHeight = pixelHeight + 3;
    texW = 512; texH = 512;
    HDC hdc = CreateCompatibleDC(nullptr);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = texW;
    bmi.bmiHeader.biHeight = -texH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) { DeleteDC(hdc); return false; }

    HGDIOBJ oldBmp = SelectObject(hdc, dib);
    HFONT hFont = CreateFontA(-pixelHeight, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL,
                              FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                              ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, faceName);
    HGDIOBJ oldFont = SelectObject(hdc, hFont);
    std::memset(bits, 0, texW * texH * 4);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));

    TEXTMETRICA tm{};
    GetTextMetricsA(hdc, &tm);
    lineHeight = tm.tmHeight;

    int penX = 2, penY = 2, cellH = tm.tmHeight + 3;
    for (int ch = 32; ch < 127; ++ch) {
        char str[2] = {static_cast<char>(ch), 0};
        SIZE sz{};
        GetTextExtentPoint32A(hdc, str, 1, &sz);
        int gw = std::max(1, static_cast<int>(sz.cx) + 2);
        int gh = std::max(1, static_cast<int>(sz.cy));
        if (penX + gw + 2 >= texW) { penX = 2; penY += cellH; }
        if (penY + gh + 2 >= texH) break;
        TextOutA(hdc, penX + 1, penY, str, 1);

        GlyphInfo& g = glyphs[ch];
        g.u0 = float(penX) / texW; g.v0 = float(penY) / texH;
        g.u1 = float(penX + gw) / texW; g.v1 = float(penY + gh) / texH;
        g.w = gw; g.h = gh; g.advance = sz.cx;
        penX += gw + 2;
    }

    GdiFlush();
    std::vector<uint8_t> rgba(texW * texH * 4, 0);
    const uint8_t* src = static_cast<const uint8_t*>(bits);
    for (int i = 0; i < texW * texH; ++i) {
        rgba[i * 4 + 0] = 255; rgba[i * 4 + 1] = 255; rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = src[i * 4 + 1];
    }
    texId = uploadTextureRGBA(texW, texH, rgba.data(), false);

    SelectObject(hdc, oldFont); SelectObject(hdc, oldBmp);
    DeleteObject(hFont); DeleteObject(dib); DeleteDC(hdc);
    return true;
}

void FontAtlas::destroy() { if (texId) { glDeleteTextures(1, &texId); texId = 0; } }

float FontAtlas::measureWidth(const std::string& text) const {
    float w = 0.0f;
    for (unsigned char c : text) if (c >= 32 && c < 127) w += glyphs[c].advance;
    return w;
}

void FontAtlas::drawText(float x, float y, const std::string& text, Color col, bool shadow) const {
    if (!texId || text.empty()) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texId);
    auto emit = [&](float ox, float oy, Color c) {
        glColor4ub(c.r, c.g, c.b, c.a);
        float px = std::floor(ox), py = std::floor(oy);
        glBegin(GL_QUADS);
        for (unsigned char ch : text) {
            if (ch < 32 || ch >= 127) continue;
            const GlyphInfo& g = glyphs[ch];
            glTexCoord2f(g.u0, g.v0); glVertex2f(px, py);
            glTexCoord2f(g.u1, g.v0); glVertex2f(px + g.w, py);
            glTexCoord2f(g.u1, g.v1); glVertex2f(px + g.w, py + g.h);
            glTexCoord2f(g.u0, g.v1); glVertex2f(px, py + g.h);
            px += g.advance;
        }
        glEnd();
    };
    if (shadow) emit(x + 1.0f, y + 1.0f, {6, 6, 8, static_cast<uint8_t>(col.a * 0.88f)});
    emit(x, y, col);
    glDisable(GL_TEXTURE_2D);
}

void FontAtlas::drawTextCentered(float cx, float y, const std::string& text, Color col, bool shadow) const {
    drawText(cx - measureWidth(text) * 0.5f, y, text, col, shadow);
}

bool GameAtlas::buildAll(const WorldMap& map) {
    fontSmall.build("Georgia", 15, false);
    fontMed.build("Georgia", 18, false);
    fontLarge.build("Georgia", 22, true);
    buildTerrainTexture(map);
    buildSpriteTexture();
    buildMinimapTexture(map);
    return true;
}

void GameAtlas::destroy() {
    if (terrainTex) { glDeleteTextures(1, &terrainTex); terrainTex = 0; }
    if (spriteTex)  { glDeleteTextures(1, &spriteTex);  spriteTex = 0; }
    if (minimapTex) { glDeleteTextures(1, &minimapTex); minimapTex = 0; }
    fontSmall.destroy(); fontMed.destroy(); fontLarge.destroy();
}

// =========================================================================
// REALISTIC WEATHERED SONGS OF SYX TERRAIN BAKER (FBM + MICRO-GRIT + AO)
// =========================================================================
void GameAtlas::buildTerrainTexture(const WorldMap& map) {
    PixelCanvas cv(terrainW, terrainH);

    for (int ty = 0; ty < map.h; ++ty) {
        for (int tx = 0; tx < map.w; ++tx) {
            TileType t = map.getTile(tx, ty);
            int ox = tx * TILE_SIZE, oy = ty * TILE_SIZE;

            if (t == TileType::Grass || t == TileType::GrassFlower) {
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float macro = fbm(wx * 0.035f, wy * 0.035f, 41);
                        float micro = hash2Df(wx, wy, 101);
                        Color base = mixColor({38, 52, 18, 255}, {76, 88, 36, 255}, macro);
                        if (macro < 0.30f) base = mixColor(base, {56, 46, 28, 255}, 0.45f); // organic earthy soil patch
                        cv.set(wx, wy, shadeColor(base, 0.80f + micro * 0.38f));
                    }
                }
                // Grass blade shadows & sparse realistic muted meadow flowers (Ref Img 2!)
                for (int i = 0; i < 6; ++i) {
                    int fx = 1 + (hash2Du(tx, ty * 11 + i, 211) % 13);
                    int fy = 1 + (hash2Du(tx * 7 + i, ty, 223) % 13);
                    cv.set(ox + fx, oy + fy, {24, 34, 12, 255});
                    cv.set(ox + fx + 1, oy + fy, {78, 96, 40, 255});
                }
                if (t == TileType::GrassFlower) {
                    for (int i = 0; i < 3; ++i) {
                        int fx = 2 + (hash2Du(tx + i * 5, ty, 307) % 12);
                        int fy = 2 + (hash2Du(tx, ty + i * 5, 311) % 12);
                        cv.set(ox + fx, oy + fy + 1, {24, 36, 12, 255});
                        cv.set(ox + fx, oy + fy, (i == 0) ? Color{216, 210, 188, 255} : Color{186, 178, 134, 255});
                    }
                }
            } else if (t == TileType::StoneFloor) {
                // Realistic aged Songs of Syx limestone/granite flagstones (Ref Img 3!)
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        int row = py / 4;
                        int localY = py % 4;
                        int shift = (row % 2) * 4;
                        int bCol = (px + shift) / 8;
                        int localX = (px + shift) % 8;

                        float macro = fbm(wx * 0.028f, wy * 0.028f, 601);
                        float grain = hash2Df(wx, wy, 617);
                        // Mortar seam
                        if (localY == 3 || localX == 7) {
                            Color m = shadeColor({38, 34, 29, 255}, 0.72f + grain * 0.45f);
                            cv.set(wx, wy, m);
                        } else {
                            float brickTone = hash2Df(tx * 2 + bCol, ty * 4 + row, 631);
                            Color stone = mixColor({104, 96, 84, 255}, {148, 138, 120, 255}, brickTone * 0.68f + macro * 0.32f);
                            // Subtle chipped top-left normal bevel & bottom-right shade
                            float relief = 1.0f;
                            if (localY == 0) relief += 0.13f;
                            if (localX == 0) relief += 0.08f;
                            if (localY == 2) relief -= 0.12f;
                            if (localX == 6) relief -= 0.08f;
                            // Weathering dirt/soot micro-specks
                            float grit = 0.87f + grain * 0.25f;
                            if (grain < 0.07f) grit *= 0.72f;
                            cv.set(wx, wy, shadeColor(stone, relief * grit * (0.86f + macro * 0.24f)));
                        }
                    }
                }
            } else if (t == TileType::Cobblestone) {
                // Weathered courtyard cobblestones with moss in crevices (Ref Img 2 & 3!)
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        int row = py / 4, ly = py % 4;
                        int shift = (row % 2) * 2;
                        int bCol = (px + shift) / 4, lx = (px + shift) % 4;
                        float macro = fbm(wx * 0.03f, wy * 0.03f, 503);
                        float grain = hash2Df(wx, wy, 521);

                        if (ly == 3 || lx == 3) {
                            Color mortar = (macro > 0.68f && grain > 0.4f) ? Color{46, 56, 30, 255} : Color{34, 31, 27, 255};
                            cv.set(wx, wy, shadeColor(mortar, 0.8f + grain * 0.35f));
                        } else {
                            float ct = hash2Df(tx * 4 + bCol, ty * 4 + row, 541);
                            Color cob = mixColor({84, 79, 71, 255}, {128, 120, 108, 255}, ct * 0.65f + macro * 0.35f);
                            float bevel = (ly == 0 ? 1.12f : (ly == 2 ? 0.86f : 1.0f)) * (lx == 0 ? 1.06f : 0.96f);
                            cv.set(wx, wy, shadeColor(cob, bevel * (0.86f + grain * 0.24f)));
                        }
                    }
                }
            } else if (t == TileType::WoodFloor) {
                // Deep smoky aged redwood/mahogany floorboards with fibrous grain & iron nails (Ref Img 2 & 3!)
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        int plank = px / 4, lx = px % 4;
                        float pTone = hash2Df(tx * 4 + plank, ty, 701);
                        int jointY = (hash2Du(tx * 4 + plank, ty, 719) % 13) + 1;
                        float macro = fbm(wx * 0.03f, wy * 0.03f, 733);
                        float fiber = valueNoise(wx * 0.9f, wy * 0.14f, 743);

                        if (lx == 3 || py == jointY) {
                            cv.set(wx, wy, {30, 15, 7, 255});
                        } else {
                            Color wood = mixColor({68, 36, 16, 255}, {104, 58, 26, 255}, pTone * 0.55f + fiber * 0.45f);
                            float edge = (lx == 0) ? 1.08f : (lx == 2 ? 0.90f : 1.0f);
                            // Tiny dark iron nail heads near plank joints
                            if ((py == jointY - 1 || py == jointY + 1) && lx == 1) {
                                cv.set(wx, wy, {36, 24, 16, 255});
                            } else {
                                cv.set(wx, wy, shadeColor(wood, edge * (0.82f + macro * 0.30f)));
                            }
                        }
                    }
                }
            } else if (t == TileType::MarbleFloor) {
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        bool seam = (px % 8 == 7 || py % 8 == 7);
                        float vein = std::fabs(std::sin((wx * 0.18f + wy * 0.11f) + fbm(wx * 0.08f, wy * 0.08f, 641) * 5.0f));
                        float g = hash2Df(wx, wy, 653);
                        if (seam) cv.set(wx, wy, {96, 90, 82, 255});
                        else {
                            Color marb = mixColor({158, 152, 140, 255}, {198, 192, 178, 255}, std::pow(vein, 0.35f));
                            cv.set(wx, wy, shadeColor(marb, 0.92f + g * 0.14f));
                        }
                    }
                }
            } else if (t == TileType::CarpetRed || t == TileType::CarpetGold) {
                // Aged madder-burgundy woven tapestry carpet (rich & historical, NOT bright cartoon red!)
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float weave = ((px + py) & 1) ? 1.05f : 0.92f;
                        float wear = fbm(wx * 0.06f, wy * 0.06f, 809);
                        float g = hash2Df(wx, wy, 821);
                        Color base = mixColor({86, 22, 22, 255}, {122, 32, 30, 255}, wear);
                        // Subtle woven diamond filigree
                        int dx = std::abs(px - 7), dy = std::abs((py % 8) - 3);
                        if (dx + dy == 3) base = mixColor(base, {146, 56, 44, 255}, 0.5f);
                        if (t == TileType::CarpetGold && (px < 2 || px >= 14 || py < 2 || py >= 14)) {
                            base = mixColor({132, 102, 38, 255}, {174, 138, 56, 255}, wear);
                        }
                        cv.set(wx, wy, shadeColor(base, weave * (0.88f + g * 0.22f)));
                    }
                }
            } else if (t == TileType::DirtPath) {
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float m = fbm(wx * 0.05f, wy * 0.05f, 401);
                        float g = hash2Df(wx, wy, 419);
                        Color c = mixColor({78, 64, 46, 255}, {112, 94, 68, 255}, m);
                        cv.set(wx, wy, shadeColor(c, 0.84f + g * 0.30f));
                    }
            } else if (t == TileType::SandPit) {
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float m = fbm(wx * 0.06f, wy * 0.06f, 1009);
                        float g = hash2Df(wx, wy, 1019);
                        Color c = mixColor({126, 110, 78, 255}, {158, 138, 98, 255}, m);
                        cv.set(wx, wy, shadeColor(c, 0.88f + g * 0.24f));
                    }
            } else if (t == TileType::GardenGravel) {
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float g = hash2Df(wx, wy, 1103);
                        uint8_t v = static_cast<uint8_t>(112 + g * 44);
                        cv.set(wx, wy, {v, static_cast<uint8_t>(v - 5), static_cast<uint8_t>(v - 14), 255});
                    }
            } else if (t == TileType::Water) {
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float m = fbm(wx * 0.07f, wy * 0.07f, 907);
                        Color c = mixColor({28, 56, 68, 255}, {48, 86, 102, 255}, m);
                        if ((py == 4 || py == 11) && ((wx + py * 3) % 13 < 4)) c = mixColor(c, {118, 160, 174, 255}, 0.35f);
                        cv.set(wx, wy, c);
                    }
            } else if (t == TileType::BridgeWood) {
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px) {
                        float g = hash2Df(ox + px, oy + py, 941);
                        if (px % 3 == 2) cv.set(ox + px, oy + py, {42, 26, 14, 255});
                        else cv.set(ox + px, oy + py, shadeColor({98, 66, 36, 255}, 0.85f + g * 0.28f));
                    }
                cv.rect(ox, oy, 16, 2, {56, 36, 20, 255});
                cv.rect(ox, oy + 14, 16, 2, {56, 36, 20, 255});
            } else if (t == TileType::TilledSoil) {
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px) {
                        float g = hash2Df(ox + px, oy + py, 1181);
                        Color c = (py % 4 == 0) ? Color{40, 28, 18, 255} : Color{68, 48, 30, 255};
                        cv.set(ox + px, oy + py, shadeColor(c, 0.85f + g * 0.28f));
                    }
                cv.rect(ox + 4, oy + 2, 2, 2, {68, 98, 40, 255});
                cv.rect(ox + 10, oy + 6, 2, 2, {78, 112, 46, 255});
                cv.rect(ox + 6, oy + 10, 2, 2, {60, 88, 34, 255});
            } else if (t == TileType::PrivyFloor) {
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px) {
                        float g = hash2Df(ox + px, oy + py, 1151);
                        bool seam = (px % 4 == 3 || py % 4 == 3);
                        cv.set(ox + px, oy + py, shadeColor(seam ? Color{40,38,34,255} : Color{82,78,70,255}, 0.85f + g * 0.26f));
                    }
            } else if (t == TileType::Hedge) {
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px) {
                        float g = hash2Df(ox + px, oy + py, 1301);
                        float edge = (px == 0 || py == 0 || px == 15 || py == 15) ? 0.55f : (py < 4 ? 1.18f : (py > 12 ? 0.72f : 1.0f));
                        Color h = mixColor({28, 46, 18, 255}, {56, 82, 32, 255}, g);
                        cv.set(ox + px, oy + py, shadeColor(h, edge));
                    }
            } else if (t == TileType::DoorWood || t == TileType::DoorIron) {
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px)
                        cv.set(ox + px, oy + py, shadeColor({98, 92, 80, 255}, 0.88f + hash2Df(ox + px, oy + py, 1409) * 0.22f));
                cv.rect(ox, oy, 3, 16, {24, 18, 14, 255});
                cv.rect(ox + 13, oy, 3, 16, {24, 18, 14, 255});
                Color plank = (t == TileType::DoorIron) ? Color{88, 54, 28, 255} : Color{112, 70, 36, 255};
                cv.rect(ox + 3, oy + 5, 10, 6, plank);
                cv.rect(ox + 3, oy + 6, 10, 1, (t == TileType::DoorIron) ? Color{54, 58, 64, 255} : Color{144, 94, 52, 255});
                cv.rect(ox + 3, oy + 9, 10, 1, {48, 30, 16, 255});
            } else if (t == TileType::GatePortcullis) {
                cv.rect(ox, oy, 16, 16, {88, 84, 76, 255});
                cv.rect(ox, oy + 5, 16, 6, {28, 28, 32, 255});
                for (int px = 1; px < 16; px += 3) cv.rect(ox + px, oy + 5, 2, 6, {88, 92, 100, 255});
            } else if (t == TileType::WheatCrop) {
                // Golden furrowed agricultural wheat rows with realistic dark soil crevices!
                for (int py = 0; py < 16; ++py) {
                    bool furrow = (py % 4 == 3);
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float m = fbm(wx * 0.08f, wy * 0.08f, 1511);
                        float g = hash2Df(wx, wy, 1523);
                        if (furrow) cv.set(wx, wy, shadeColor({56, 42, 22, 255}, 0.8f + g * 0.35f));
                        else {
                            Color stalk = mixColor({136, 108, 42, 255}, {182, 150, 62, 255}, m * 0.5f + g * 0.5f);
                            if (py % 4 == 0) stalk = shadeColor(stalk, 1.14f);
                            cv.set(wx, wy, stalk);
                        }
                    }
                }
            } else if (t == TileType::PastureGrass) {
                // Trampled livestock pasture grass with mud/straw patches
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float m = fbm(wx * 0.05f, wy * 0.05f, 1601);
                        float g = hash2Df(wx, wy, 1613);
                        Color base = mixColor({54, 62, 26, 255}, {84, 72, 42, 255}, m);
                        cv.set(wx, wy, shadeColor(base, 0.82f + g * 0.32f));
                    }
                }
            } else if (t == TileType::FenceWood) {
                // Rural pasture grass under rough-hewn split-rail timber fence!
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px)
                        cv.set(ox + px, oy + py, shadeColor({54, 66, 26, 255}, 0.84f + hash2Df(ox + px, oy + py, 1621) * 0.28f));
                bool fN = map.getTile(tx, ty - 1) == TileType::FenceWood;
                bool fS = map.getTile(tx, ty + 1) == TileType::FenceWood;
                bool fW = map.getTile(tx - 1, ty) == TileType::FenceWood;
                bool fE = map.getTile(tx + 1, ty) == TileType::FenceWood;
                if (fW || fE || (!fN && !fS)) { cv.rect(ox, oy + 6, 16, 4, {84, 54, 28, 255}); cv.rect(ox, oy + 6, 16, 1, {124, 84, 46, 255}); }
                if (fN || fS) { cv.rect(ox + 6, oy, 4, 16, {84, 54, 28, 255}); cv.rect(ox + 6, oy, 1, 16, {124, 84, 46, 255}); }
                cv.rect(ox + 5, oy + 5, 6, 6, {68, 42, 20, 255});
                cv.rect(ox + 6, oy + 6, 4, 4, {118, 78, 42, 255});
            } else if (t == TileType::RoadStone) {
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float m = fbm(wx * 0.045f, wy * 0.045f, 1667);
                        float g = hash2Df(wx, wy, 1693);
                        Color rd = mixColor({92, 82, 66, 255}, {126, 114, 94, 255}, m);
                        if (((px + py * 3) % 7 == 0) && g > 0.55f) rd = shadeColor(rd, 0.78f);
                        cv.set(wx, wy, shadeColor(rd, 0.86f + g * 0.26f));
                    }
                }
            } else if (t == TileType::RockOre) {
                // Craggy dark mountain rock with glinting iron ore veins!
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float m = fbm(wx * 0.09f, wy * 0.09f, 1751);
                        float g = hash2Df(wx, wy, 1777);
                        Color rock = mixColor({42, 40, 42, 255}, {84, 80, 82, 255}, m);
                        if (g > 0.93f) rock = {152, 134, 112, 255}; // iron ore glint
                        cv.set(wx, wy, shadeColor(rock, 0.82f + g * 0.32f));
                    }
                }
            } else if (t == TileType::PalisadeWall) {
                // Sharpened dark timber palisade stakes surrounding Syxhold Village!
                cv.rect(ox, oy, 16, 16, {24, 16, 10, 255});
                for (int i = 0; i < 4; ++i) {
                    cv.circle(ox + 2 + i * 4, oy + 8, 2, {96, 62, 34, 255});
                    cv.set(ox + 2 + i * 4, oy + 7, {136, 94, 54, 255});
                }
            } else if (t == TileType::StableFloor) {
                // Cobblestones strewn with golden hay straw inside Royal Stables!
                for (int py = 0; py < 16; ++py) {
                    for (int px = 0; px < 16; ++px) {
                        int wx = ox + px, wy = oy + py;
                        float g = hash2Df(wx, wy, 1811);
                        Color c = (g > 0.64f) ? Color{144, 116, 54, 255} : Color{86, 80, 70, 255};
                        cv.set(wx, wy, shadeColor(c, 0.84f + g * 0.28f));
                    }
                }
            } else if (map.isWallTile(t)) {
                // REALISTIC SONGS OF SYX DARK-CORE WALLS + CHISELED ASHLAR / ROUGH TIMBER TRIM!
                for (int py = 0; py < 16; ++py)
                    for (int px = 0; px < 16; ++px) {
                        uint8_t v = 12 + (hash2Du(ox + px, oy + py, 1901) % 8);
                        cv.set(ox + px, oy + py, {v, static_cast<uint8_t>(v - 1), static_cast<uint8_t>(v - 2), 255});
                    }

                bool nOpen = !map.isWallTile(map.getTile(tx, ty - 1));
                bool sOpen = !map.isWallTile(map.getTile(tx, ty + 1));
                bool wOpen = !map.isWallTile(map.getTile(tx - 1, ty));
                bool eOpen = !map.isWallTile(map.getTile(tx + 1, ty));

                if (t == TileType::WallStone || t == TileType::WallKeep) {
                    Color hi = (t == TileType::WallStone) ? Color{206, 200, 186, 255} : Color{178, 170, 154, 255};
                    Color md = (t == TileType::WallStone) ? Color{154, 148, 134, 255} : Color{128, 121, 108, 255};
                    auto drawAshlar = [&](int x0, int y0, int rw, int rh, bool horiz) {
                        for (int yy = 0; yy < rh; ++yy) {
                            for (int xx = 0; xx < rw; ++xx) {
                                int wx = ox + x0 + xx, wy = oy + y0 + yy;
                                int along = horiz ? xx : yy;
                                int depth = horiz ? yy : xx;
                                if (along % 4 == 0) { cv.set(wx, wy, {56, 51, 44, 255}); continue; }
                                float g = hash2Df(wx, wy, 1933);
                                Color b = (depth < 2) ? hi : md;
                                cv.set(wx, wy, shadeColor(b, 0.84f + g * 0.28f));
                            }
                        }
                    };
                    if (nOpen) drawAshlar(0, 0, 16, 4, true);
                    if (sOpen) drawAshlar(0, 12, 16, 4, true);
                    if (wOpen) drawAshlar(0, 0, 4, 16, false);
                    if (eOpen) drawAshlar(12, 0, 4, 16, false);
                } else {
                    // Weathered timber/brick barracks & house wall trim (Ref Img 2!)
                    Color hi{132, 80, 42, 255}, md{92, 52, 24, 255};
                    auto drawTimber = [&](int x0, int y0, int rw, int rh, bool horiz) {
                        for (int yy = 0; yy < rh; ++yy) {
                            for (int xx = 0; xx < rw; ++xx) {
                                int wx = ox + x0 + xx, wy = oy + y0 + yy;
                                int along = horiz ? xx : yy;
                                int depth = horiz ? yy : xx;
                                if (along % 3 == 0) { cv.set(wx, wy, {42, 24, 12, 255}); continue; }
                                float g = hash2Df(wx, wy, 1951);
                                cv.set(wx, wy, shadeColor(depth < 2 ? hi : md, 0.82f + g * 0.30f));
                            }
                        }
                    };
                    if (nOpen) drawTimber(0, 0, 16, 4, true);
                    if (sOpen) drawTimber(0, 12, 16, 4, true);
                    if (wOpen) drawTimber(0, 0, 4, 16, false);
                    if (eOpen) drawTimber(12, 0, 4, 16, false);
                }
            }
        }
    }

    // Soft 6-pixel ambient occlusion bleeding onto floor tiles touching walls (Ref Img 2 & 3 moody depth!)
    for (int ty = 1; ty < map.h - 1; ++ty) {
        for (int tx = 1; tx < map.w - 1; ++tx) {
            if (map.isWallTile(map.getTile(tx, ty))) continue;
            int ox = tx * TILE_SIZE, oy = ty * TILE_SIZE;
            bool wN = map.isWallTile(map.getTile(tx, ty - 1));
            bool wS = map.isWallTile(map.getTile(tx, ty + 1));
            bool wW = map.isWallTile(map.getTile(tx - 1, ty));
            bool wE = map.isWallTile(map.getTile(tx + 1, ty));
            for (int d = 0; d < 6; ++d) {
                uint8_t a = static_cast<uint8_t>((6 - d) * 14);
                if (wN) cv.rect(ox, oy + d, 16, 1, {0, 0, 0, a});
                if (wW) cv.rect(ox + d, oy, 1, 16, {0, 0, 0, static_cast<uint8_t>(a * 0.9f)});
                if (wS && d < 4) cv.rect(ox, oy + 15 - d, 16, 1, {0, 0, 0, static_cast<uint8_t>(a * 0.65f)});
                if (wE && d < 4) cv.rect(ox + 15 - d, oy, 1, 16, {0, 0, 0, static_cast<uint8_t>(a * 0.65f)});
            }
        }
    }

    terrainTex = uploadTextureRGBA(terrainW, terrainH, cv.data.data(), true);
}

// =========================================================================
// REALISTIC HEIGHT-SHADED PROPS & 24x24 SONGS OF SYX CHARACTER SPRITES
// =========================================================================
void GameAtlas::buildSpriteTexture() {
    PixelCanvas cv(spriteW, spriteH);
    int curX = 2, curY = 2, rowH = 0;

    auto alloc = [&](int w, int h, int& outX, int& outY) -> SpriteRect {
        if (curX + w + 2 >= spriteW) { curX = 2; curY += rowH + 2; rowH = 0; }
        outX = curX; outY = curY;
        curX += w + 2;
        rowH = std::max(rowH, h);
        return {float(outX) / spriteW, float(outY) / spriteH, float(outX + w) / spriteW, float(outY + h) / spriteH, w, h};
    };

    auto regSculpt = [&](ObjType t, int w, int h, auto fn) {
        int x, y;
        objSprites[static_cast<int>(t)] = alloc(w, h, x, y);
        SculptSprite sp(w, h);
        fn(sp);
        sp.bakeInto(cv, x, y, true);
    };

    // 1. Gilded Carved High Throne (32x32)
    regSculpt(ObjType::Throne, 32, 32, [](SculptSprite& sp) {
        sp.fillBox(2, 2, 28, 28, {118, 96, 48, 255}, 0.6f, 0.25f, 1, 11);
        sp.fillBox(4, 4, 24, 24, {92, 26, 26, 255}, 0.8f, 0.15f, 0, 12);
        sp.fillBox(6, 3, 20, 7, {86, 80, 72, 255}, 2.4f, 0.5f, 0, 13);
        sp.fillBox(8, 4, 16, 4, {178, 140, 56, 255}, 2.8f, 0.4f, 1, 14);
        sp.fillBox(14, 1, 4, 4, {208, 168, 72, 255}, 3.2f, 0.4f, 1, 15);
        sp.fillBox(6, 9, 4, 16, {94, 86, 76, 255}, 1.9f, 0.4f, 0, 16);
        sp.fillBox(22, 9, 4, 16, {94, 86, 76, 255}, 1.9f, 0.4f, 0, 17);
        sp.fillBox(7, 10, 2, 14, {178, 140, 56, 255}, 2.2f, 0.2f, 1, 18);
        sp.fillBox(23, 10, 2, 14, {178, 140, 56, 255}, 2.2f, 0.2f, 1, 19);
        sp.fillEllipse(16, 17, 6.2f, 6.5f, {124, 28, 28, 255}, 1.1f, 0.85f, 0, 20);
    });

    // 2. Lord's Canopy Bed (32x48) — creased linen & velvet wool
    regSculpt(ObjType::RoyalBed, 32, 48, [](SculptSprite& sp) {
        sp.fillBox(2, 2, 28, 44, {66, 38, 20, 255}, 1.2f, 0.4f, 0, 21);
        sp.fillBox(4, 4, 24, 40, {96, 58, 30, 255}, 1.4f, 0.25f, 0, 22);
        sp.fillEllipse(10.5f, 10.0f, 5.2f, 4.0f, {206, 198, 184, 255}, 1.5f, 0.9f, 0, 23);
        sp.fillEllipse(21.5f, 10.0f, 5.2f, 4.0f, {206, 198, 184, 255}, 1.5f, 0.9f, 0, 24);
        sp.fillBox(5, 14, 22, 5, {194, 186, 170, 255}, 1.6f, 0.2f, 0, 25);
        for (int y = 19; y < 43; ++y) {
            for (int x = 5; x < 27; ++x) {
                float fold = std::sin(x * 0.65f + y * 0.18f) * 0.28f;
                Color c = (y == 21 || y == 39) ? Color{176, 138, 54, 255} : Color{114, 28, 28, 255};
                sp.put(x, y, shadeColor(c, 0.92f + hash2Df(x, y, 26) * 0.16f), 1.85f + fold, (y == 21 || y == 39) ? 1 : 0);
            }
        }
        int posts[4][2] = {{2,2},{26,2},{2,42},{26,42}};
        for (auto& p : posts) {
            sp.fillBox(p[0], p[1], 4, 4, {52, 30, 14, 255}, 2.8f, 0.4f, 0, 27);
            sp.fillBox(p[0] + 1, p[1] + 1, 2, 2, {196, 158, 66, 255}, 3.3f, 0.2f, 1, 28);
        }
    });

    // 3. Weathered Quilted Medieval Bunks (4 muted dye variants matching Ref Img 2!)
    static const Color BUNK_DYES[4] = {
        {64, 96, 52, 255},   // Muted forest wool
        {56, 76, 108, 255},  // Indigo woad wool
        {118, 46, 42, 255},  // Madder crimson wool
        {138, 104, 48, 255}  // Raw ochre wool
    };
    for (int v = 0; v < 4; ++v) {
        int x, y;
        bunkVariants[v] = alloc(16, 32, x, y);
        SculptSprite sp(16, 32);
        sp.fillBox(1, 1, 14, 30, {66, 40, 20, 255}, 1.0f, 0.35f, 0, 30 + v);
        sp.fillEllipse(8.0f, 6.0f, 5.0f, 3.2f, {198, 192, 178, 255}, 1.2f, 0.75f, 0, 40 + v);
        sp.fillBox(3, 10, 10, 2, {184, 178, 164, 255}, 1.35f, 0.15f, 0, 50 + v);
        for (int yy = 12; yy < 28; ++yy) {
            for (int xx = 3; xx < 13; ++xx) {
                float crease = std::sin(xx * 0.8f + yy * 0.25f) * 0.22f;
                sp.put(xx, yy, shadeColor(BUNK_DYES[v], 0.9f + hash2Df(xx, yy, 60 + v) * 0.2f), 1.55f + crease, 0);
            }
        }
        sp.bakeInto(cv, x, y, true);
    }
    objSprites[static_cast<int>(ObjType::Bunk)] = bunkVariants[0];

    // 4. Aged Redwood Banquet Table (16x16 — realistic oak planks, linen runner, pewter platter, roast meat, tallow candle!)
    regSculpt(ObjType::DiningTable, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(0, 1, 16, 14, {118, 62, 28, 255}, 1.4f, 0.35f, 0, 71);
        // Dark plank wood lines
        for (int x = 0; x < 16; ++x) { sp.put(x, 5, {74, 38, 16, 255}, 1.2f); sp.put(x, 10, {74, 38, 16, 255}, 1.2f); }
        // Muted woven linen runner
        sp.fillBox(1, 5, 14, 6, {168, 158, 138, 255}, 1.5f, 0.08f, 0, 72);
        // Pewter platter + glazed roast + tarnished brass goblet
        sp.fillEllipse(5.5f, 8.0f, 3.3f, 2.8f, {136, 138, 142, 255}, 1.6f, 0.3f, 1, 73);
        sp.fillEllipse(5.5f, 8.0f, 2.1f, 1.7f, {126, 62, 30, 255}, 1.85f, 0.45f, 0, 74);
        sp.fillEllipse(12.0f, 7.5f, 1.6f, 1.6f, {178, 144, 58, 255}, 1.7f, 0.45f, 1, 75);
    });

    auto buildWoodTbl = [](SculptSprite& sp) {
        sp.fillBox(0, 1, 16, 14, {104, 58, 26, 255}, 1.35f, 0.35f, 0, 81);
        for (int x = 0; x < 16; ++x) { sp.put(x, 5, {64, 34, 15, 255}, 1.15f); sp.put(x, 10, {64, 34, 15, 255}, 1.15f); }
        sp.fillEllipse(5.0f, 7.5f, 1.8f, 1.8f, {158, 130, 62, 255}, 1.65f, 0.35f, 1, 82);
        sp.fillBox(10, 6, 4, 3, {146, 112, 68, 255}, 1.6f, 0.2f, 0, 83);
    };
    regSculpt(ObjType::MessTable, 16, 16, buildWoodTbl);
    regSculpt(ObjType::TavernTable, 16, 16, buildWoodTbl);
    regSculpt(ObjType::PrepTable, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(0, 1, 16, 14, {112, 74, 42, 255}, 1.35f, 0.3f, 0, 84);
        sp.fillEllipse(5.0f, 7.5f, 3.0f, 2.3f, {168, 122, 58, 255}, 1.65f, 0.55f, 0, 85);
        sp.fillEllipse(11.5f, 8.0f, 2.6f, 2.2f, {136, 48, 38, 255}, 1.65f, 0.5f, 0, 86);
    });

    regSculpt(ObjType::Chair, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(4, 4, 8, 8, {108, 62, 28, 255}, 1.1f, 0.35f, 0, 87);
    });

    // 5. Realistic Stone Privies & Washbasin
    regSculpt(ObjType::PrivyRoyal, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 1, 14, 13, {102, 72, 42, 255}, 1.35f, 0.35f, 0, 88);
        sp.fillEllipse(8.0f, 7.5f, 3.1f, 3.4f, {18, 15, 13, 255}, 0.25f, 0.0f, 0, 89);
        sp.fillBox(2, 12, 12, 1, {178, 148, 64, 255}, 1.55f, 0.1f, 1, 90);
    });
    regSculpt(ObjType::PrivyCommon, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 1, 14, 13, {84, 58, 34, 255}, 1.25f, 0.35f, 0, 91);
        sp.fillEllipse(8.0f, 7.5f, 3.1f, 3.4f, {16, 14, 12, 255}, 0.25f, 0.0f, 0, 92);
    });
    regSculpt(ObjType::Washbasin, 16, 16, [](SculptSprite& sp) {
        sp.fillEllipse(8.0f, 8.0f, 6.2f, 6.2f, {126, 120, 108, 255}, 1.2f, 0.65f, 0, 93);
        sp.fillEllipse(8.0f, 8.0f, 4.2f, 4.2f, {42, 92, 112, 255}, 0.9f, 0.15f, 0, 94);
        sp.fillBox(11, 3, 3, 6, {196, 190, 176, 255}, 1.75f, 0.25f, 0, 95);
    });

    // 6. REALISTIC SCULPTED SONGS OF SYX SANDSTONE BRAZIER (32x32 — charred rim + irregular glowing embers!)
    regSculpt(ObjType::Brazier, 32, 32, [](SculptSprite& sp) {
        for (int y = 0; y < 32; ++y) {
            for (int x = 0; x < 32; ++x) {
                float dx = x + 0.5f - 16.0f, dy = y + 0.5f - 16.0f;
                float r = std::hypot(dx, dy);
                if (r > 13.2f) continue;
                float g = hash2Df(x, y, 111);
                if (r > 8.2f) {
                    // Carved weathered sandstone bowl rim
                    float rimH = std::sin(((r - 8.2f) / 5.0f) * 3.14159f) * 1.4f + 1.0f;
                    Color stone = mixColor({142, 86, 46, 255}, {178, 116, 66, 255}, g);
                    // Radial carved stone seams
                    float ang = std::atan2(dy, dx);
                    if (std::fabs(std::sin(ang * 4.0f)) < 0.08f) rimH -= 0.35f;
                    sp.put(x, y, stone, rimH, 0);
                } else if (r > 5.0f) {
                    // Charred soot & dark ash interior slope
                    sp.put(x, y, shadeColor({52, 34, 24, 255}, 0.75f + g * 0.45f), 0.7f + (r - 5.0f) * 0.12f, 0);
                } else {
                    // Irregular glowing wood coals & hot ember center!
                    Color coal = (r < 2.4f) ? Color{255, 198, 72, 255}
                               : (g > 0.38f ? Color{212, 74, 20, 255} : Color{42, 24, 18, 255});
                    sp.put(x, y, coal, 0.9f + g * 0.3f, 0);
                }
            }
        }
    });

    // 7. REALISTIC CARVED STONE GUARDIAN STATUE (32x32 — Ref Img 3!)
    regSculpt(ObjType::Statue, 32, 32, [](SculptSprite& sp) {
        sp.fillEllipse(16, 16, 10.5f, 10.5f, {118, 112, 98, 255}, 0.7f, 0.45f, 0, 121);
        sp.fillEllipse(16, 15, 7.2f, 9.5f, {158, 152, 138, 255}, 1.4f, 1.35f, 0, 122);
        sp.fillEllipse(16, 13, 4.4f, 4.6f, {182, 176, 162, 255}, 2.4f, 1.15f, 0, 123);
        // Draped shield/weapon relief
        sp.fillBox(10, 16, 4, 8, {146, 140, 126, 255}, 2.1f, 0.4f, 0, 124);
    });

    // 8. Hearths, Forges, Market Stalls, Tavern Bar, Fountain, Trees
    auto buildHearth = [](SculptSprite& sp) {
        sp.fillBox(1, 1, 30, 14, {84, 78, 70, 255}, 1.6f, 0.45f, 0, 131);
        sp.fillBox(4, 3, 11, 10, {34, 22, 18, 255}, 0.5f, 0.1f, 0, 132);
        sp.fillEllipse(9.5f, 8.0f, 4.2f, 3.2f, {218, 76, 20, 255}, 0.8f, 0.5f, 0, 133);
        sp.fillEllipse(9.5f, 8.0f, 2.0f, 1.6f, {255, 204, 72, 255}, 1.1f, 0.4f, 0, 134);
        sp.fillEllipse(23.5f, 8.0f, 4.8f, 4.8f, {48, 48, 52, 255}, 1.5f, 0.7f, 1, 135);
        sp.fillEllipse(23.5f, 8.0f, 3.2f, 3.2f, {124, 86, 44, 255}, 1.4f, 0.25f, 0, 136);
    };
    regSculpt(ObjType::Hearth, 32, 16, buildHearth);
    regSculpt(ObjType::KitchenHearth, 32, 16, buildHearth);

    regSculpt(ObjType::WeaponRack, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 4, 14, 8, {92, 60, 32, 255}, 1.2f, 0.35f, 0, 141);
        for (int x = 3; x <= 12; x += 3) {
            sp.fillBox(x, 1, 2, 4, {158, 168, 180, 255}, 1.8f, 0.2f, 1, 142);
            sp.fillBox(x, 5, 1, 10, {118, 82, 46, 255}, 1.5f, 0.1f, 0, 143);
        }
    });
    regSculpt(ObjType::TrainingDummy, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(3, 6, 10, 3, {96, 64, 34, 255}, 1.2f, 0.3f, 0, 144);
        sp.fillEllipse(8.0f, 8.0f, 3.4f, 4.5f, {164, 138, 88, 255}, 1.5f, 0.85f, 0, 145);
        sp.fillEllipse(8.0f, 4.5f, 2.3f, 2.3f, {178, 152, 102, 255}, 2.1f, 0.7f, 0, 146);
    });
    regSculpt(ObjType::ArcheryTarget, 16, 16, [](SculptSprite& sp) {
        sp.fillEllipse(8.0f, 8.0f, 5.5f, 5.5f, {174, 160, 128, 255}, 1.2f, 0.5f, 0, 147);
        sp.fillEllipse(8.0f, 8.0f, 3.8f, 3.8f, {52, 74, 104, 255}, 1.35f, 0.3f, 0, 148);
        sp.fillEllipse(8.0f, 8.0f, 2.3f, 2.3f, {146, 44, 38, 255}, 1.5f, 0.2f, 0, 149);
        sp.fillEllipse(8.0f, 8.0f, 1.0f, 1.0f, {196, 162, 62, 255}, 1.65f, 0.1f, 0, 150);
    });
    regSculpt(ObjType::MarketStall, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 5, 30, 10, {104, 68, 36, 255}, 1.2f, 0.3f, 0, 151);
        for (int x = 1; x < 31; ++x) {
            Color aw = ((x / 3) % 2 == 0) ? Color{134, 42, 36, 255} : Color{186, 176, 154, 255};
            for (int y = 0; y < 6; ++y) sp.put(x, y, shadeColor(aw, 0.92f + hash2Df(x, y, 152) * 0.16f), 2.2f - y * 0.12f, 0);
        }
        sp.fillEllipse(6.5f, 10.0f, 3.2f, 2.2f, {172, 126, 62, 255}, 1.5f, 0.5f, 0, 153);
        sp.fillEllipse(13.5f, 10.0f, 2.8f, 2.2f, {164, 118, 56, 255}, 1.5f, 0.5f, 0, 154);
        sp.fillEllipse(20.5f, 10.0f, 2.6f, 2.2f, {138, 48, 40, 255}, 1.5f, 0.45f, 0, 155);
        sp.fillEllipse(26.5f, 10.0f, 2.4f, 2.1f, {86, 114, 52, 255}, 1.5f, 0.45f, 0, 156);
    });
    regSculpt(ObjType::Forge, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 1, 14, 14, {64, 60, 58, 255}, 1.6f, 0.45f, 0, 161);
        sp.fillEllipse(8.0f, 8.0f, 4.4f, 4.4f, {218, 72, 18, 255}, 0.9f, 0.4f, 0, 162);
        sp.fillEllipse(8.0f, 8.0f, 2.0f, 2.0f, {255, 210, 76, 255}, 1.2f, 0.3f, 0, 163);
        sp.fillBox(19, 5, 10, 6, {74, 78, 86, 255}, 1.6f, 0.35f, 1, 164);
        sp.fillBox(17, 7, 13, 3, {96, 102, 112, 255}, 1.85f, 0.3f, 1, 165);
    });
    regSculpt(ObjType::TavernBar, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(0, 2, 32, 12, {98, 60, 30, 255}, 1.4f, 0.35f, 0, 166);
        sp.fillEllipse(6.5f, 8.0f, 3.8f, 4.4f, {84, 52, 26, 255}, 1.7f, 0.7f, 0, 167);
        sp.fillEllipse(15.5f, 8.0f, 3.8f, 4.4f, {84, 52, 26, 255}, 1.7f, 0.7f, 0, 168);
        sp.fillEllipse(25.0f, 8.0f, 1.8f, 1.8f, {178, 146, 62, 255}, 1.8f, 0.4f, 1, 169);
    });
    regSculpt(ObjType::Fountain, 48, 48, [](SculptSprite& sp) {
        sp.fillEllipse(24, 24, 21.5f, 21.5f, {126, 120, 108, 255}, 1.4f, 0.75f, 0, 171);
        sp.fillEllipse(24, 24, 16.5f, 16.5f, {38, 86, 106, 255}, 0.9f, 0.25f, 0, 172);
        sp.fillEllipse(24, 24, 6.2f, 6.2f, {148, 142, 130, 255}, 2.0f, 1.15f, 0, 173);
        sp.fillEllipse(24, 24, 2.5f, 2.5f, {124, 186, 206, 255}, 2.9f, 0.5f, 0, 174);
    });
    regSculpt(ObjType::TreeOak, 48, 48, [](SculptSprite& sp) {
        struct Cl { float cx, cy, r; Color c; float z; };
        Cl cls[8] = {
            {24,24,18.5f,{32,52,20,255},1.0f},{17,18,12.0f,{42,66,24,255},1.6f},
            {31,20,12.0f,{36,58,22,255},1.5f},{22,31,11.5f,{28,46,18,255},1.3f},
            {27,16,9.5f,{50,78,28,255},2.2f},{18,24,8.5f,{54,84,30,255},2.3f},
            {24,14,7.0f,{64,96,36,255},2.8f},{22,21,6.5f,{58,88,32,255},2.9f}
        };
        for (const auto& cl : cls) {
            for (int y = 0; y < 48; ++y) {
                for (int x = 0; x < 48; ++x) {
                    float dx = x - cl.cx, dy = y - cl.cy;
                    float n = (fbm(x * 0.22f, y * 0.22f, 1701) - 0.5f) * 5.2f;
                    float d = std::hypot(dx, dy) + n;
                    if (d <= cl.r) {
                        float z = cl.z + (1.0f - std::max(0.0f, d / cl.r)) * 1.4f;
                        if (z > sp.height[y * 48 + x]) {
                            sp.put(x, y, shadeColor(cl.c, 0.85f + hash2Df(x, y, 1721) * 0.30f), z, 0);
                        }
                    }
                }
            }
        }
    });
    regSculpt(ObjType::Bench, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(3, 4, 26, 8, {146, 140, 128, 255}, 1.3f, 0.4f, 0, 181);
    });
    auto buildRose = [](SculptSprite& sp) {
        sp.fillEllipse(8, 8, 6.2f, 6.2f, {36, 60, 22, 255}, 1.0f, 0.9f, 0, 182);
        sp.put(5, 5, {168, 42, 48, 255}, 2.1f); sp.put(6, 5, {186, 54, 58, 255}, 2.1f);
        sp.put(10, 6, {174, 46, 52, 255}, 2.0f); sp.put(7, 10, {168, 42, 48, 255}, 2.0f);
        sp.put(10, 10, {196, 164, 68, 255}, 2.0f);
    };
    regSculpt(ObjType::RoseBush, 16, 16, buildRose);
    regSculpt(ObjType::GardenWork, 16, 16, buildRose);
    regSculpt(ObjType::Desk, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 2, 30, 12, {96, 56, 28, 255}, 1.4f, 0.35f, 0, 183);
        sp.fillBox(8, 5, 10, 6, {198, 188, 162, 255}, 1.6f, 0.1f, 0, 184);
        sp.fillBox(22, 5, 2, 2, {34, 34, 38, 255}, 1.75f, 0.1f, 1, 185);
        sp.fillBox(25, 4, 2, 2, {196, 162, 64, 255}, 1.85f, 0.1f, 1, 186);
    });
    regSculpt(ObjType::Pillar, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(3, 3, 10, 10, {136, 130, 118, 255}, 2.2f, 0.55f, 0, 187);
    });
    regSculpt(ObjType::Crates, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 2, 7, 7, {112, 74, 40, 255}, 1.4f, 0.35f, 0, 188);
        sp.fillBox(8, 6, 7, 8, {122, 82, 46, 255}, 1.5f, 0.35f, 0, 189);
    });
    // New systemic farm, ranch, kitchen & village props!
    regSculpt(ObjType::GranaryBin, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 1, 30, 14, {92, 62, 32, 255}, 1.5f, 0.35f, 0, 191);
        sp.fillEllipse(8, 8, 5.2f, 4.4f, {178, 146, 68, 255}, 1.8f, 0.85f, 0, 192); // Golden grain mound
        sp.fillEllipse(22, 8, 5.4f, 4.4f, {164, 134, 62, 255}, 1.8f, 0.85f, 0, 193);
    });
    regSculpt(ObjType::ButcherBlock, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 2, 30, 12, {104, 66, 36, 255}, 1.45f, 0.35f, 0, 194);
        sp.fillEllipse(9, 8, 4.2f, 3.2f, {144, 44, 38, 255}, 1.75f, 0.65f, 0, 195); // Fresh raw meat cuts
        sp.fillEllipse(21, 8, 4.0f, 3.0f, {158, 52, 44, 255}, 1.75f, 0.65f, 0, 196);
        sp.fillBox(14, 4, 2, 7, {176, 184, 196, 255}, 1.9f, 0.15f, 1, 197); // Cleaver
    });
    regSculpt(ObjType::LarderRack, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 1, 30, 14, {84, 54, 28, 255}, 1.5f, 0.35f, 0, 198);
        sp.fillEllipse(7, 8, 3.4f, 3.4f, {174, 142, 64, 255}, 1.85f, 0.65f, 0, 199); // Grain sack
        sp.fillEllipse(16, 8, 3.2f, 3.0f, {78, 114, 48, 255}, 1.85f, 0.65f, 0, 200); // Veg basket
        sp.fillEllipse(25, 8, 3.5f, 3.0f, {146, 46, 38, 255}, 1.85f, 0.65f, 0, 201); // Meat haunch
    });
    regSculpt(ObjType::Windmill, 48, 48, [](SculptSprite& sp) {
        sp.fillEllipse(24, 24, 15.0f, 15.0f, {136, 128, 114, 255}, 1.6f, 1.4f, 0, 202);
        sp.fillEllipse(24, 24, 11.0f, 11.0f, {92, 54, 28, 255}, 2.4f, 1.2f, 0, 203);
        // Crossed wooden & canvas windmill sails!
        sp.fillBox(22, 2, 4, 44, {168, 158, 134, 255}, 3.6f, 0.25f, 0, 204);
        sp.fillBox(2, 22, 44, 4, {168, 158, 134, 255}, 3.6f, 0.25f, 0, 205);
        sp.fillEllipse(24, 24, 3.5f, 3.5f, {72, 44, 22, 255}, 4.1f, 0.5f, 0, 206);
    });
    regSculpt(ObjType::Well, 32, 32, [](SculptSprite& sp) {
        sp.fillEllipse(16, 16, 12.0f, 12.0f, {122, 116, 104, 255}, 1.5f, 0.85f, 0, 207);
        sp.fillEllipse(16, 16, 7.2f, 7.2f, {30, 62, 78, 255}, 0.5f, 0.1f, 0, 208);
        sp.fillBox(5, 14, 22, 4, {96, 62, 32, 255}, 2.5f, 0.35f, 0, 209); // Crossbeam
    });
    regSculpt(ObjType::HayBale, 16, 16, [](SculptSprite& sp) {
        sp.fillBox(2, 3, 12, 10, {168, 138, 58, 255}, 1.3f, 0.45f, 0, 210);
        sp.fillBox(6, 3, 1, 10, {96, 74, 32, 255}, 1.45f, 0.05f, 0, 211);
        sp.fillBox(10, 3, 1, 10, {96, 74, 32, 255}, 1.45f, 0.05f, 0, 212);
    });
    regSculpt(ObjType::IronVein, 32, 16, [](SculptSprite& sp) {
        sp.fillEllipse(10, 8, 8.5f, 6.2f, {64, 62, 66, 255}, 1.3f, 1.1f, 0, 213);
        sp.fillEllipse(22, 9, 8.0f, 5.8f, {58, 56, 60, 255}, 1.2f, 1.0f, 0, 214);
        sp.fillEllipse(12, 7, 3.2f, 2.2f, {146, 124, 96, 255}, 2.2f, 0.45f, 1, 215); // metallic iron ore seam
        sp.fillEllipse(21, 8, 3.0f, 2.0f, {158, 134, 102, 255}, 2.1f, 0.45f, 1, 216);
    });
    regSculpt(ObjType::CharcoalKiln, 32, 32, [](SculptSprite& sp) {
        sp.fillEllipse(16, 16, 13.0f, 13.0f, {54, 48, 42, 255}, 1.0f, 1.8f, 0, 217);
        sp.fillEllipse(16, 16, 6.5f, 6.5f, {32, 28, 26, 255}, 2.5f, 0.6f, 0, 218);
        sp.fillEllipse(16, 16, 3.0f, 3.0f, {218, 78, 22, 255}, 2.9f, 0.3f, 0, 219);
    });
    regSculpt(ObjType::StoragePile, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(1, 2, 10, 12, {96, 62, 32, 255}, 1.5f, 0.35f, 0, 220); // Timber logs
        sp.fillBox(12, 2, 9, 12, {40, 38, 40, 255}, 1.5f, 0.35f, 0, 221); // Coal heap
        sp.fillBox(22, 2, 9, 12, {136, 114, 78, 255}, 1.5f, 0.35f, 1, 222); // Ore & luxury casks
    });
    regSculpt(ObjType::HorseTrough, 32, 16, [](SculptSprite& sp) {
        sp.fillBox(2, 3, 28, 10, {84, 54, 28, 255}, 1.3f, 0.3f, 0, 223);
        sp.fillBox(4, 5, 11, 6, {44, 92, 114, 255}, 1.1f, 0.1f, 0, 224); // Fresh water
        sp.fillBox(17, 5, 11, 6, {168, 138, 58, 255}, 1.2f, 0.15f, 0, 225); // Oats
    });
    regSculpt(ObjType::TimberRack, 32, 16, [](SculptSprite& sp) {
        for (int y = 2; y <= 11; y += 3) sp.fillBox(2, y, 28, 3, {104, 68, 34, 255}, 1.5f, 0.25f, 0, 226 + y);
    });

    // Felled Tree Stump Sprite (16x16)
    {
        int sx, sy; stumpSprite = alloc(16, 16, sx, sy);
        SculptSprite sp(16, 16);
        sp.fillEllipse(8, 8, 5.2f, 5.2f, {82, 54, 28, 255}, 0.9f, 0.6f, 0, 230);
        sp.fillEllipse(8, 8, 3.6f, 3.6f, {154, 124, 76, 255}, 1.35f, 0.2f, 0, 231);
        sp.bakeInto(cv, sx, sy, true);
    }

    // Sculpted Top-Down Animals (16x16: Pig, Sheep, Cow, Horse, Deer, Wolf!)
    for (int k = 0; k < 6; ++k) {
        int ax, ay;
        animalSprites[k] = alloc(16, 16, ax, ay);
        SculptSprite sp(16, 16);
        if (k == 0) { // Pig
            sp.fillEllipse(8.0f, 9.0f, 4.0f, 5.2f, {178, 126, 114, 255}, 1.1f, 1.0f, 0, 301);
            sp.fillEllipse(8.0f, 3.6f, 2.5f, 2.2f, {188, 132, 118, 255}, 1.2f, 0.7f, 0, 302);
        } else if (k == 1) { // Sheep
            sp.fillEllipse(8.0f, 9.2f, 4.6f, 5.4f, {196, 190, 174, 255}, 1.2f, 1.15f, 0, 304);
            sp.fillEllipse(8.0f, 3.8f, 2.2f, 2.3f, {62, 56, 50, 255}, 1.4f, 0.7f, 0, 305);
        } else if (k == 2) { // Cow
            sp.fillEllipse(8.0f, 9.2f, 5.0f, 6.2f, {104, 68, 42, 255}, 1.3f, 1.25f, 0, 306);
            sp.fillEllipse(9.5f, 10.5f, 2.8f, 2.4f, {198, 192, 178, 255}, 2.1f, 0.35f, 0, 307);
            sp.fillEllipse(8.0f, 3.4f, 2.8f, 2.6f, {92, 58, 36, 255}, 1.5f, 0.8f, 0, 308);
        } else if (k == 3) { // Royal Stabled Horse (sleek chestnut bay + dark mane & saddle!)
            sp.fillEllipse(8.0f, 9.5f, 3.8f, 6.4f, {112, 62, 32, 255}, 1.4f, 1.2f, 0, 311);
            sp.fillEllipse(8.0f, 3.2f, 2.1f, 3.0f, {102, 56, 28, 255}, 1.6f, 0.8f, 0, 312);
            sp.fillBox(7, 3, 2, 10, {38, 24, 14, 255}, 2.4f, 0.1f, 0, 313); // dark mane & tail
            sp.fillBox(6, 7, 4, 4, {132, 32, 34, 255}, 2.5f, 0.15f, 0, 314); // crimson royal saddlecloth
        } else if (k == 4) { // Wild Deer (slender tawny brown + pale antlers!)
            sp.fillEllipse(8.0f, 9.5f, 2.8f, 5.2f, {142, 102, 64, 255}, 1.2f, 0.95f, 0, 315);
            sp.fillEllipse(8.0f, 3.8f, 1.8f, 2.4f, {134, 94, 56, 255}, 1.4f, 0.7f, 0, 316);
            sp.fillBox(4, 1, 2, 3, {186, 172, 142, 255}, 2.0f, 0.1f, 0, 317); // antlers
            sp.fillBox(10, 1, 2, 3, {186, 172, 142, 255}, 2.0f, 0.1f, 0, 318);
        } else { // Wild Wolf (lean ash-grey predator + dark muzzle!)
            sp.fillEllipse(8.0f, 9.4f, 2.8f, 5.4f, {84, 86, 92, 255}, 1.2f, 0.95f, 0, 319);
            sp.fillEllipse(8.0f, 3.4f, 2.0f, 2.5f, {68, 70, 76, 255}, 1.4f, 0.75f, 0, 320);
            sp.fillBox(7, 13, 2, 3, {58, 60, 66, 255}, 1.1f, 0.1f, 0, 321); // tail
        }
        sp.bakeInto(cv, ax, ay, true);
    }

    // =========================================================================
    // REALISTIC 24x24 TOP-DOWN SONGS OF SYX CHARACTER SPRITES (Ref Img 1!)
    // Facing UP (-Y) in atlas so renderer rotates cleanly by (dir + PI/2)!
    // =========================================================================
    struct RoleStyle {
        Color shoulder, cloak, trim, head, skin;
        bool armored, hasCloak, hasSpear, hasHalberd, hasShield, hasCrown, hasPlume, chefHat, hammer;
    };
    const RoleStyle styles[ROLE_COUNT] = {
        /* Lord */        {{124,28,30,255}, {108,22,26,255}, {198,162,62,255}, {62,42,26,255},   {214,174,140,255}, true,  true,  false, false, false, true,  false, false, false},
        /* Bodyguard */   {{118,126,138,255},{104,24,28,255},{194,158,64,255}, {136,144,156,255},{210,170,136,255}, true,  true,  false, true,  false, false, true,  false, false},
        /* Captain */     {{52,66,86,255},  {42,56,78,255},  {196,162,64,255}, {122,130,142,255},{208,168,134,255}, true,  true,  true,  false, true,  false, false, false, false},
        /* Soldier */     {{44,50,60,255},  {38,44,54,255},  {168,144,68,255}, {114,122,134,255},{204,164,130,255}, true,  false, true,  false, true,  false, false, false, false},
        /* Steward */     {{72,48,82,255},  {58,38,68,255},  {178,148,68,255}, {84,78,72,255},   {214,176,142,255}, false, true,  false, false, false, false, false, false, false},
        /* Cook */        {{178,170,154,255},{140,134,122,255},{118,62,48,255},{214,208,196,255},{216,178,144,255}, false, false, false, false, false, false, false, true,  false},
        /* Servant */     {{106,54,54,255}, {92,46,46,255},  {184,168,134,255},{76,50,32,255},  {212,174,140,255}, false, false, false, false, false, false, false, false, false},
        /* Gardener */    {{58,82,44,255},  {48,68,36,255},  {122,146,74,255}, {96,68,38,255},  {202,162,126,255}, false, false, false, false, false, false, false, false, false},
        /* Blacksmith */  {{56,50,46,255},  {44,38,34,255},  {156,88,44,255},  {48,38,30,255},  {196,154,118,255}, false, false, false, false, false, false, false, false, true},
        /* Merchant */    {{128,96,60,255}, {108,78,48,255}, {184,158,108,255},{74,52,34,255},  {212,174,140,255}, false, false, false, false, false, false, false, false, false},
        /* Tavernkeeper */{{96,66,40,255},  {78,52,32,255},  {172,138,68,255}, {88,58,34,255},  {208,168,132,255}, false, false, false, false, false, false, false, false, false},
        /* Laborer */     {{92,82,68,255},  {76,68,56,255},  {136,122,98,255}, {68,48,32,255},  {202,162,128,255}, false, false, false, false, false, false, false, false, false},
        /* Farmer */      {{108,92,52,255}, {88,74,40,255},  {168,144,68,255}, {174,148,78,255},{204,164,126,255}, false, false, false, false, false, false, false, false, false},
        /* Herdsman */    {{88,68,46,255},  {72,54,36,255},  {148,118,74,255}, {64,46,30,255},  {198,158,122,255}, false, false, false, false, false, false, false, false, false},
        /* Hauler */      {{96,74,56,255},  {78,60,44,255},  {162,132,82,255}, {76,54,36,255},  {204,164,128,255}, false, false, false, false, false, false, false, false, false},
        /* Villager */    {{84,78,64,255},  {70,64,52,255},  {134,122,98,255}, {82,58,36,255},  {210,172,138,255}, false, false, false, false, false, false, false, false, false},
        /* Woodcutter */  {{72,90,46,255},  {58,72,36,255},  {142,108,60,255}, {72,48,28,255},  {202,162,126,255}, false, false, false, false, false, false, false, false, true},
        /* Miner */       {{62,64,70,255},  {48,50,56,255},  {146,136,116,255},{54,48,44,255},  {194,154,118,255}, false, false, false, false, false, false, false, false, true},
        /* Collier */     {{46,44,44,255},  {36,34,34,255},  {166,102,48,255}, {40,36,34,255},  {182,144,112,255}, false, false, false, false, false, false, false, false, false},
        /* Stablemaster */{{96,68,42,255},  {78,54,34,255},  {172,138,72,255}, {68,46,28,255},  {206,166,130,255}, false, false, false, false, false, false, false, false, false},
        /* Caravan */     {{92,48,88,255},  {76,38,72,255},  {204,168,72,255}, {58,42,30,255},  {210,172,138,255}, false, true,  false, false, false, false, false, false, false}
    };

    for (int r = 0; r < ROLE_COUNT; ++r) {
        const auto& st = styles[r];
        for (int f = 0; f < 4; ++f) {
            int ox, oy;
            charSprites[r][f] = alloc(24, 24, ox, oy);
            SculptSprite sp(24, 24);
            float stepL = (f == 1) ? -2.2f : (f == 2 ? 2.2f : 0.0f);
            float stepR = -stepL;

            // Boots peeking forward/back during stride
            if (f == 1 || f == 2) {
                sp.fillBox(8, int(11 + stepL), 3, 4, {42, 30, 20, 255}, 0.6f, 0.2f, 0, 200 + r);
                sp.fillBox(13, int(11 + stepR), 3, 4, {42, 30, 20, 255}, 0.6f, 0.2f, 0, 201 + r);
            }

            // Flowing creased wool cloak behind shoulders
            if (st.hasCloak) {
                int cLen = (r == 0) ? 8 : 6;
                for (int y = 13; y < 13 + cLen; ++y) {
                    for (int x = 6; x < 18; ++x) {
                        float fold = std::sin(x * 1.1f) * 0.28f;
                        Color c = (y == 12 + cLen) ? st.trim : st.cloak;
                        sp.put(x, y, shadeColor(c, 0.9f + hash2Df(x, y, 210 + r) * 0.2f), 1.15f + fold, (y == 12 + cLen) ? 1 : 0);
                    }
                }
            }

            // Chunky anatomically rounded top-down Songs of Syx shoulders & pauldrons!
            sp.fillEllipse(12.0f, 12.2f, 7.2f, 4.1f, st.shoulder, 1.35f, 1.0f, st.armored ? 1 : 0, 220 + r);
            sp.fillEllipse(6.8f,  12.0f, 2.8f, 3.0f, st.trim,     1.65f, 0.85f, st.armored ? 1 : 0, 221 + r);
            sp.fillEllipse(17.2f, 12.0f, 2.8f, 3.0f, st.trim,     1.65f, 0.85f, st.armored ? 1 : 0, 222 + r);

            // Hands
            sp.fillEllipse(5.5f,  9.8f + stepL * 0.45f, 1.6f, 1.8f, st.skin, 1.4f, 0.5f, 0, 223 + r);
            sp.fillEllipse(18.5f, 9.8f + stepR * 0.45f, 1.6f, 1.8f, st.skin, 1.4f, 0.5f, 0, 224 + r);

            // Weapons / Shields / Tools / Silver Platter
            if (st.hasHalberd) {
                sp.fillBox(18, 2, 1, 18, {92, 62, 34, 255}, 1.9f, 0.1f, 0, 230);
                sp.fillBox(17, 1, 4, 5, {178, 188, 200, 255}, 2.4f, 0.25f, 1, 231);
                sp.fillBox(20, 2, 2, 3, {158, 170, 184, 255}, 2.3f, 0.2f, 1, 232);
            } else if (st.hasSpear) {
                sp.fillBox(18, 3, 1, 16, {98, 66, 38, 255}, 1.8f, 0.1f, 0, 233);
                sp.fillBox(18, 0, 2, 4, {186, 198, 212, 255}, 2.4f, 0.2f, 1, 234);
            }
            if (st.hasShield) {
                Color sh = (r == 2) ? Color{134, 38, 38, 255} : Color{54, 76, 104, 255};
                sp.fillBox(3, 6, 3, 8, sh, 2.0f, 0.35f, 1, 235);
                sp.fillBox(3, 9, 3, 2, {174, 166, 146, 255}, 2.3f, 0.1f, 1, 236);
            }
            if (st.hammer) {
                sp.fillBox(18, 5, 1, 6, {92, 60, 34, 255}, 1.8f, 0.1f, 0, 237);
                sp.fillBox(17, 4, 4, 2, {104, 110, 120, 255}, 2.2f, 0.2f, 1, 238);
            }
            if (f == 3) {
                // Carrying gleaming silver platter with roast & goblet!
                sp.fillEllipse(12.0f, 5.5f, 5.2f, 3.2f, {188, 194, 202, 255}, 2.2f, 0.45f, 1, 240);
                sp.fillEllipse(10.5f, 5.5f, 2.5f, 1.8f, {138, 64, 30, 255}, 2.6f, 0.55f, 0, 241);
                sp.fillEllipse(14.5f, 5.5f, 1.4f, 1.4f, {206, 168, 64, 255}, 2.65f, 0.5f, 1, 242);
            }

            // Head / Steel Helm / Crown / Plume
            sp.fillEllipse(12.0f, 11.4f, 3.9f, 3.9f, st.armored && !st.hasCrown ? st.head : st.skin, 2.3f, 1.35f, (st.armored && !st.hasCrown) ? 1 : 0, 250 + r);
            if (st.hasCrown) {
                sp.fillEllipse(12.0f, 12.6f, 3.6f, 2.8f, st.head, 2.9f, 0.8f, 0, 251);
                sp.fillBox(9, 8, 6, 3, {214, 174, 62, 255}, 3.6f, 0.25f, 1, 252);
                sp.put(11, 8, {168, 32, 32, 255}, 3.8f, 1);
                sp.put(12, 8, {168, 32, 32, 255}, 3.8f, 1);
            } else if (st.hasPlume) {
                sp.fillBox(11, 9, 2, 7, {168, 36, 40, 255}, 3.8f, 0.3f, 0, 253);
            } else if (r == 2) {
                sp.fillBox(11, 10, 2, 5, {206, 168, 62, 255}, 3.7f, 0.25f, 1, 254);
            } else if (st.chefHat) {
                sp.fillEllipse(12.0f, 11.2f, 3.6f, 3.4f, {206, 200, 188, 255}, 2.9f, 1.0f, 0, 255);
            } else if (!st.armored) {
                sp.fillEllipse(12.0f, 12.4f, 3.6f, 2.9f, st.head, 2.8f, 0.9f, 0, 256 + r);
            }

            sp.bakeInto(cv, ox, oy, true);
        }
    }

    spriteTex = uploadTextureRGBA(spriteW, spriteH, cv.data.data(), true);
}

void GameAtlas::buildMinimapTexture(const WorldMap& map) {
    PixelCanvas cv(miniW, miniH);
    for (int y = 0; y < map.h; ++y) {
        for (int x = 0; x < map.w; ++x) {
            Color c{56, 72, 28, 255};
            switch (map.getTile(x, y)) {
            case TileType::Grass: case TileType::GrassFlower: c = {54, 70, 26, 255}; break;
            case TileType::DirtPath: c = {96, 80, 58, 255}; break;
            case TileType::Cobblestone: c = {104, 98, 88, 255}; break;
            case TileType::StoneFloor: c = {124, 116, 102, 255}; break;
            case TileType::MarbleFloor: c = {178, 172, 158, 255}; break;
            case TileType::WoodFloor: c = {86, 48, 22, 255}; break;
            case TileType::CarpetRed: c = {108, 28, 28, 255}; break;
            case TileType::CarpetGold: c = {158, 124, 48, 255}; break;
            case TileType::Water: c = {38, 76, 94, 255}; break;
            case TileType::SandPit: c = {144, 126, 90, 255}; break;
            case TileType::GardenGravel: c = {132, 126, 112, 255}; break;
            case TileType::WallStone: case TileType::WallKeep: c = {20, 19, 18, 255}; break;
            case TileType::WallWood: c = {46, 28, 14, 255}; break;
            case TileType::Hedge: c = {30, 50, 18, 255}; break;
            case TileType::DoorWood: case TileType::DoorIron: c = {144, 102, 58, 255}; break;
            case TileType::GatePortcullis: c = {176, 142, 62, 255}; break;
            case TileType::TilledSoil: c = {68, 48, 30, 255}; break;
            case TileType::PrivyFloor: c = {86, 80, 72, 255}; break;
            case TileType::BridgeWood: c = {110, 74, 40, 255}; break;
            case TileType::WheatCrop: c = {168, 138, 56, 255}; break;
            case TileType::PastureGrass: c = {78, 80, 40, 255}; break;
            case TileType::FenceWood: c = {104, 68, 36, 255}; break;
            case TileType::RoadStone: c = {116, 104, 84, 255}; break;
            case TileType::RockOre: c = {68, 66, 70, 255}; break;
            case TileType::PalisadeWall: c = {76, 48, 24, 255}; break;
            case TileType::StableFloor: c = {124, 102, 56, 255}; break;
            default: break;
            }
            cv.rect(x * 2, y * 2, 2, 2, c);
        }
    }
    minimapTex = uploadTextureRGBA(miniW, miniH, cv.data.data(), true);
}
