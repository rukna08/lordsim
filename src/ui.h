#pragma once

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <string>
#include <vector>
#include "types.h"
#include "sim.h"
#include "atlas.h"
#include "renderer.h"
#include "audio.h"

struct Rect {
    float x, y, w, h;
    bool contains(float px, float py) const {
        return px >= x && py >= y && px <= x + w && py <= y + h;
    }
};

struct UIButton {
    Rect rect;
    std::string label;
    std::string action;
    bool active = false;
    bool gold = false;
    int badge = 0;
};

class GameUI {
public:
    bool showHelp = false;
    bool requestSave = false;
    bool requestNewGame = false;
    float toastTimer = 0.0f;
    std::string toastText;
    int selectedAgentId = 1; // Defaults to Lord Aldric
    Rect minimapRect{};
    std::vector<Rect> blockingRects;
    std::vector<UIButton> buttons;

    void showToast(const std::string& msg, float dur = 2.6f) { toastText = msg; toastTimer = dur; }
    bool isMouseOverUI(float mx, float my) const;
    bool handleClick(float mx, float my, Simulation& sim, Renderer& renderer, AudioEngine& audio);
    void handleMinimapDrag(float mx, float my, Renderer& renderer, const WorldMap& map);

    void render(const Simulation& sim, const GameAtlas& atlas, const Renderer& renderer,
                const AudioEngine& audio, const Agent* hoverAgent, const WorldObject* hoverObj,
                int viewW, int viewH, float mouseX, float mouseY);

private:
    void drawPanel(const Rect& r, bool ornateHeader = false) const;
    void drawButton(const UIButton& b, const FontAtlas& font, float mx, float my) const;
    void drawNeedBar(float x, float y, float w, const std::string& label, float val, bool invert, const FontAtlas& font) const;
    void drawFilledRect(float x, float y, float w, float h, Color c) const;
    void drawOutlineRect(float x, float y, float w, float h, Color c, float lw = 1.0f) const;
    void drawWrappedText(float x, float y, float maxW, const std::string& text, const FontAtlas& font, Color col) const;
    std::string formatHour(float h) const;
    std::string phaseName(float h) const;
};
