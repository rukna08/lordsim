#include "ui.h"
#include <cstdio>
#include <cmath>
#include <sstream>
#include <algorithm>

void GameUI::drawFilledRect(float x, float y, float w, float h, Color c) const {
    glColor4ub(c.r, c.g, c.b, c.a);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}

void GameUI::drawOutlineRect(float x, float y, float w, float h, Color c, float lw) const {
    glLineWidth(lw);
    glColor4ub(c.r, c.g, c.b, c.a);
    glBegin(GL_LINE_LOOP);
    glVertex2f(x + 0.5f, y + 0.5f);
    glVertex2f(x + w - 0.5f, y + 0.5f);
    glVertex2f(x + w - 0.5f, y + h - 0.5f);
    glVertex2f(x + 0.5f, y + h - 0.5f);
    glEnd();
}

// Authentic Songs of Syx dark-slate metallic double-bevel panel (Ref Img 1-3!)
void GameUI::drawPanel(const Rect& r, bool ornateHeader) const {
    // Drop shadow
    drawFilledRect(r.x + 3, r.y + 3, r.w, r.h, {0, 0, 0, 120});
    // Charcoal-slate base
    drawFilledRect(r.x, r.y, r.w, r.h, {23, 24, 27, 238});
    // Metallic outer bevel border
    drawOutlineRect(r.x, r.y, r.w, r.h, {136, 142, 150, 235}, 1.5f);
    drawOutlineRect(r.x + 2, r.y + 2, r.w - 4, r.h - 4, {56, 60, 66, 220}, 1.0f);
    // Corner rivets (subtle brass/steel dots)
    Color rv{178, 166, 134, 210};
    drawFilledRect(r.x + 3, r.y + 3, 3, 3, rv);
    drawFilledRect(r.x + r.w - 6, r.y + 3, 3, 3, rv);
    drawFilledRect(r.x + 3, r.y + r.h - 6, 3, 3, rv);
    drawFilledRect(r.x + r.w - 6, r.y + r.h - 6, 3, 3, rv);
    if (ornateHeader) {
        drawFilledRect(r.x + 3, r.y + 3, r.w - 6, 28, {34, 36, 40, 235});
        drawFilledRect(r.x + 3, r.y + 31, r.w - 6, 1, {118, 122, 128, 180});
    }
}

void GameUI::drawButton(const UIButton& b, const FontAtlas& font, float mx, float my) const {
    bool hov = b.rect.contains(mx, my);
    Color bg = {38, 40, 44, 240};
    Color bd = {112, 118, 126, 235};
    Color txt = {232, 224, 206, 255};

    if (b.gold) {
        bg = hov ? Color{118, 86, 34, 245} : Color{92, 66, 26, 242};
        bd = {224, 188, 92, 255};
        txt = {255, 242, 204, 255};
    } else if (b.active) {
        bg = hov ? Color{86, 70, 42, 245} : Color{68, 56, 34, 242};
        bd = {218, 184, 96, 255};
        txt = {252, 236, 186, 255};
    } else if (hov) {
        bg = {58, 60, 66, 245};
        bd = {206, 182, 118, 255};
        txt = {252, 246, 232, 255};
    }

    drawFilledRect(b.rect.x, b.rect.y, b.rect.w, b.rect.h, bg);
    // Subtle top sheen
    drawFilledRect(b.rect.x + 1, b.rect.y + 1, b.rect.w - 2, b.rect.h * 0.42f, {255, 255, 255, 16});
    drawOutlineRect(b.rect.x, b.rect.y, b.rect.w, b.rect.h, bd, 1.5f);

    float ty = b.rect.y + (b.rect.h - font.lineHeight) * 0.5f - 1.0f;
    font.drawTextCentered(b.rect.x + b.rect.w * 0.5f, ty, b.label, txt, true);

    if (b.badge > 0) {
        float bx = b.rect.x + b.rect.w - 18.0f;
        float by = b.rect.y - 6.0f;
        drawFilledRect(bx, by, 20, 18, {184, 42, 42, 255});
        drawOutlineRect(bx, by, 20, 18, {236, 198, 92, 255}, 1.0f);
        font.drawTextCentered(bx + 10.0f, by, std::to_string(b.badge), {255, 255, 255, 255}, true);
    }
}

void GameUI::drawNeedBar(float x, float y, float w, const std::string& label, float val, bool invert, const FontAtlas& font) const {
    int pct = static_cast<int>(std::round(clampf(val)));
    Color fill = {104, 168, 78, 255};
    if (invert) {
        if (pct >= 78) fill = {206, 66, 56, 255};
        else if (pct >= 52) fill = {216, 152, 56, 255};
        else fill = {86, 158, 188, 255};
    } else {
        if (pct <= 25) fill = {206, 66, 56, 255};
        else if (pct <= 50) fill = {216, 152, 56, 255};
        else fill = {104, 168, 78, 255};
    }

    font.drawText(x, y, label, {218, 210, 192, 255}, true);
    std::string ps = std::to_string(pct) + "%";
    font.drawText(x + w - font.measureWidth(ps), y, ps, {178, 172, 158, 255}, true);

    float by = y + font.lineHeight + 1.0f;
    drawFilledRect(x, by, w, 9.0f, {12, 13, 15, 240});
    drawFilledRect(x + 1, by + 1, std::max(0.0f, (w - 2.0f) * (pct / 100.0f)), 7.0f, fill);
    drawOutlineRect(x, by, w, 9.0f, {74, 78, 84, 220}, 1.0f);
}

void GameUI::drawWrappedText(float x, float y, float maxW, const std::string& text, const FontAtlas& font, Color col) const {
    std::istringstream iss(text);
    std::string word, line;
    float cy = y;
    while (iss >> word) {
        std::string cand = line.empty() ? word : (line + " " + word);
        if (font.measureWidth(cand) > maxW && !line.empty()) {
            font.drawText(x, cy, line, col, true);
            cy += font.lineHeight + 2.0f;
            line = word;
        } else {
            line = cand;
        }
    }
    if (!line.empty()) font.drawText(x, cy, line, col, true);
}

std::string GameUI::formatHour(float h) const {
    int hh = static_cast<int>(h) % 24;
    int mm = static_cast<int>((h - std::floor(h)) * 60.0f);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", hh, mm);
    return buf;
}

std::string GameUI::phaseName(float h) const {
    if (h >= 5.0f && h < 7.5f) return "Dawn";
    if (h >= 7.5f && h < 12.0f) return "Morning";
    if (h >= 12.0f && h < 17.0f) return "Afternoon";
    if (h >= 17.0f && h < 20.0f) return "Dusk";
    return "Night";
}

bool GameUI::isMouseOverUI(float mx, float my) const {
    for (const auto& r : blockingRects) {
        if (r.contains(mx, my)) return true;
    }
    return false;
}

void GameUI::handleMinimapDrag(float mx, float my, Renderer& renderer, const WorldMap& map) {
    if (!minimapRect.contains(mx, my)) return;
    float rx = clampf((mx - minimapRect.x) / minimapRect.w, 0.0f, 1.0f);
    float ry = clampf((my - minimapRect.y) / minimapRect.h, 0.0f, 1.0f);
    renderer.followPlayer = false;
    renderer.camX = rx * map.w * TILE_SIZE;
    renderer.camY = ry * map.h * TILE_SIZE;
}

bool GameUI::handleClick(float mx, float my, Simulation& sim, Renderer& renderer, AudioEngine& audio) {
    if (minimapRect.contains(mx, my)) {
        handleMinimapDrag(mx, my, renderer, sim.map);
        return true;
    }
    for (const auto& b : buttons) {
        if (!b.rect.contains(mx, my)) continue;
        const std::string& act = b.action;
        if (act == "save_game") { requestSave = true; return true; }
        if (act == "new_game")  { requestNewGame = true; audio.play(SfxId::Parchment, 0.75f); return true; }
        if (act == "toggle_sfx") {
            audio.enabled = !audio.enabled;
            if (audio.enabled) audio.play(SfxId::UiClick, 0.75f);
            return true;
        }
        audio.play(SfxId::UiClick, 0.65f);
        if (act == "speed_0") sim.timeScale = 0;
        else if (act == "speed_1") sim.timeScale = 1;
        else if (act == "speed_2") sim.timeScale = 2;
        else if (act == "speed_4") sim.timeScale = 4;
        else if (act == "toggle_follow") renderer.followPlayer = !renderer.followPlayer;
        else if (act == "toggle_labels") renderer.showRoomLabels = !renderer.showRoomLabels;
        else if (act == "toggle_help") { showHelp = !showHelp; if (showHelp) audio.play(SfxId::Parchment, 0.7f); }
        else if (act == "close_help") showHelp = false;
        else if (act == "insp_lord") selectedAgentId = sim.player().id;
        else if (act == "cam_lord")     { renderer.camX = sim.player().x; renderer.camY = sim.player().y; renderer.followPlayer = true; }
        else if (act == "cam_throne")   { renderer.camX = (CASTLE_OX + 47) * TILE_SIZE; renderer.camY = (CASTLE_OY + 15) * TILE_SIZE; renderer.followPlayer = false; }
        else if (act == "cam_barracks") { renderer.camX = (CASTLE_OX + 76) * TILE_SIZE; renderer.camY = (CASTLE_OY + 54) * TILE_SIZE; renderer.followPlayer = false; }
        else if (act == "cam_farms")    { renderer.camX = 11 * TILE_SIZE; renderer.camY = 38 * TILE_SIZE; renderer.followPlayer = false; }
        else if (act == "cam_mine")     { renderer.camX = 128 * TILE_SIZE; renderer.camY = 12 * TILE_SIZE; renderer.followPlayer = false; }
        else if (act == "cam_village")  { renderer.camX = 70 * TILE_SIZE; renderer.camY = 92 * TILE_SIZE; renderer.followPlayer = false; }
        else if (act == "praise_npc" || act == "scold_npc" || act == "kill_npc" || act == "toggle_sword") {
            sim.commandPlayerAction(act, selectedAgentId);
        }
        else if (act.rfind("pet_", 0) == 0) {
            int effId = std::stoi(act.substr(4));
            sim.applyPetitionChoice(effId);
        } else {
            sim.commandPlayerAction(act, selectedAgentId);
            renderer.followPlayer = true;
        }
        return true;
    }
    return isMouseOverUI(mx, my);
}

void GameUI::render(const Simulation& sim, const GameAtlas& atlas, const Renderer& renderer,
                    const AudioEngine& audio, const Agent* hoverAgent, const WorldObject* hoverObj,
                    int viewW, int viewH, float mouseX, float mouseY) {
    blockingRects.clear();
    buttons.clear();

    const float pad = 8.0f;
    const float topH = 54.0f;
    const float dockH = 82.0f;
    const float leftW = 276.0f;
    const float rightW = 286.0f;

    // =========================================================================
    // 1. TOP BAR (Songs of Syx Dark Slate + Speed Controls + Royal Stats)
    // =========================================================================
    Rect topBar{pad, pad, viewW - pad * 2.0f, topH};
    blockingRects.push_back(topBar);
    drawPanel(topBar, false);

    const Room* pRoom = sim.map.getRoomAt(int(sim.player().x / TILE_SIZE), int(sim.player().y / TILE_SIZE));
    atlas.fontLarge.drawText(topBar.x + 14, topBar.y + 6, "CASTLE SYXHOLD", {234, 198, 94, 255}, true);
    atlas.fontSmall.drawText(topBar.x + 14, topBar.y + 30, pRoom ? pRoom->name : "Castle Grounds", {184, 178, 162, 255}, true);

    // Center-left: Clock & Songs of Syx Speed Controls (|| > >> >>>)
    float clkX = topBar.x + 258.0f;
    std::string clkStr = "Day " + std::to_string(sim.day) + " | " + formatHour(sim.hour) + " | " + sim.weatherName();
    atlas.fontMed.drawText(clkX, topBar.y + 6, clkStr, {242, 234, 214, 255}, true);

    const char* spLbl[4] = {"||", ">", ">>", ">>>"};
    const char* spAct[4] = {"speed_0", "speed_1", "speed_2", "speed_4"};
    const int spVal[4]   = {0, 1, 2, 4};
    for (int i = 0; i < 4; ++i) {
        UIButton b{{clkX + i * 44.0f, topBar.y + 27.0f, 40.0f, 22.0f}, spLbl[i], spAct[i], sim.timeScale == spVal[i], false, 0};
        buttons.push_back(b);
        drawButton(b, atlas.fontSmall, mouseX, mouseY);
    }

    // Royal Stats (Treasury, Castle Morale, Garrison Morale, Souls)
    float stX = clkX + 242.0f;
    auto drawStat = [&](float x, float w, const std::string& k, const std::string& v, Color vc) {
        drawFilledRect(x, topBar.y + 7, w, 40, {14, 15, 17, 225});
        drawOutlineRect(x, topBar.y + 7, w, 40, {76, 80, 86, 220}, 1.0f);
        atlas.fontSmall.drawTextCentered(x + w * 0.5f, topBar.y + 9, k, {158, 154, 144, 255}, true);
        atlas.fontMed.drawTextCentered(x + w * 0.5f, topBar.y + 25, v, vc, true);
    };
    if (viewW > 1060) {
        int meals = sim.eco.royalMeals + sim.eco.marketMeals + sim.eco.tavernMeals + sim.eco.barracksMeals;
        drawStat(stX,       90,  "Treasury",    std::to_string(sim.treasury) + " Ag", {238, 200, 88, 255});
        drawStat(stX + 94,  92,  "Awe | Dread", std::to_string(int(sim.lordAwe)) + " | " + std::to_string(int(sim.lordTerror)),
                 sim.lordTerror > sim.lordAwe ? Color{226, 98, 86, 255} : Color{234, 206, 118, 255});
        drawStat(stX + 190, 114, "W / C / Fe",  std::to_string(sim.eco.storeWood) + "/" + std::to_string(sim.eco.storeCoal) + "/" + std::to_string(sim.eco.ironIngots), {196, 188, 174, 255});
        drawStat(stX + 308, 88,  "Meals",       std::to_string(meals), meals < 8 ? Color{224, 92, 76, 255} : Color{154, 208, 126, 255});
    }

    // Top-right toggle tools (Save, New, SFX, Follow, Labels, Guide)
    float toolX = topBar.x + topBar.w - 384.0f;
    UIButton bSav{{toolX,       topBar.y + 11, 56, 32}, "Save",   "save_game",     false, true, 0};
    UIButton bNew{{toolX + 60,  topBar.y + 11, 50, 32}, "New",    "new_game",      false, false, 0};
    UIButton bSfx{{toolX + 114, topBar.y + 11, 54, 32}, audio.enabled ? "SFX" : "Mute", "toggle_sfx", audio.enabled, false, 0};
    UIButton bFol{{toolX + 172, topBar.y + 11, 68, 32}, "Follow", "toggle_follow", renderer.followPlayer, false, 0};
    UIButton bLbl{{toolX + 244, topBar.y + 11, 66, 32}, "Labels", "toggle_labels", renderer.showRoomLabels, false, 0};
    UIButton bHlp{{toolX + 314, topBar.y + 11, 60, 32}, "Guide",  "toggle_help",   showHelp, false, 0};
    buttons.push_back(bSav); drawButton(bSav, atlas.fontSmall, mouseX, mouseY);
    buttons.push_back(bNew); drawButton(bNew, atlas.fontSmall, mouseX, mouseY);
    buttons.push_back(bSfx); drawButton(bSfx, atlas.fontSmall, mouseX, mouseY);
    buttons.push_back(bFol); drawButton(bFol, atlas.fontSmall, mouseX, mouseY);
    buttons.push_back(bLbl); drawButton(bLbl, atlas.fontSmall, mouseX, mouseY);
    buttons.push_back(bHlp); drawButton(bHlp, atlas.fontSmall, mouseX, mouseY);

    // Subtle toast notification (e.g. "Chronicle Saved")
    if (toastTimer > 0.0f && !toastText.empty()) {
        float tw = atlas.fontMed.measureWidth(toastText) + 34.0f;
        Rect tr{(viewW - tw) * 0.5f, topBar.y + topBar.h + 12.0f, tw, 34.0f};
        drawPanel(tr, false);
        atlas.fontMed.drawTextCentered(tr.x + tr.w * 0.5f, tr.y + 7.0f, toastText, {242, 212, 108, 255}, true);
    }

    // =========================================================================
    // 2. LEFT PANEL: LORD ALDRIC'S NEEDS & OPTIONAL ROYAL SCHEDULE
    // =========================================================================
    Rect leftPanel{pad, topBar.y + topBar.h + pad, leftW, viewH - topH - dockH - pad * 4.0f};
    blockingRects.push_back(leftPanel);
    drawPanel(leftPanel, true);

    atlas.fontMed.drawText(leftPanel.x + 12, leftPanel.y + 7, "Lord Aldric", {238, 200, 92, 255}, true);
    atlas.fontSmall.drawText(leftPanel.x + 12, leftPanel.y + 36, sim.player().stateLabel, {186, 180, 166, 255}, true);

    float ny = leftPanel.y + 58.0f;
    const Needs& ln = sim.player().needs;
    const float barW = leftW - 24.0f;
    drawNeedBar(leftPanel.x + 12, ny, barW, "Hunger (Food)",  ln.hunger,  false, atlas.fontSmall); ny += 31.0f;
    drawNeedBar(leftPanel.x + 12, ny, barW, "Thirst (Drink)", ln.thirst,  false, atlas.fontSmall); ny += 31.0f;
    drawNeedBar(leftPanel.x + 12, ny, barW, "Bladder (Piss)", ln.bladder, true,  atlas.fontSmall); ny += 31.0f;
    drawNeedBar(leftPanel.x + 12, ny, barW, "Bowels (Shit)",  ln.bowel,   true,  atlas.fontSmall); ny += 31.0f;
    drawNeedBar(leftPanel.x + 12, ny, barW, "Energy (Sleep)", ln.energy,  false, atlas.fontSmall); ny += 31.0f;
    drawNeedBar(leftPanel.x + 12, ny, barW, "Hygiene",        ln.hygiene, false, atlas.fontSmall); ny += 31.0f;
    drawNeedBar(leftPanel.x + 12, ny, barW, "Mood",           ln.mood,    false, atlas.fontSmall); ny += 35.0f;

    // Divider + Optional Royal Schedule
    drawFilledRect(leftPanel.x + 10, ny, leftW - 20, 1, {96, 100, 108, 180});
    ny += 8.0f;
    atlas.fontMed.drawText(leftPanel.x + 12, ny, "Royal Schedule", {234, 198, 92, 255}, true);
    atlas.fontSmall.drawText(leftPanel.x + leftW - 74, ny + 2, "Optional", {156, 152, 142, 255}, true);
    ny += 26.0f;

    const ScheduleEvent* curEv = sim.getCurrentScheduleActivity();
    for (const auto& ev : sim.schedule) {
        if (ny + 36.0f > leftPanel.y + leftPanel.h - 6.0f) break;
        bool isAct = (curEv && curEv->id == ev.id);
        bool done = (sim.attendedToday.count(ev.id) > 0);
        Rect sr{leftPanel.x + 10, ny, leftW - 20, 34.0f};
        bool hov = sr.contains(mouseX, mouseY);

        Color bg = isAct ? Color{74, 60, 32, 225} : (hov ? Color{44, 46, 52, 230} : Color{16, 17, 20, 215});
        Color bd = isAct ? Color{226, 188, 86, 255} : (hov ? Color{158, 152, 134, 220} : Color{64, 68, 74, 210});
        drawFilledRect(sr.x, sr.y, sr.w, sr.h, bg);
        drawOutlineRect(sr.x, sr.y, sr.w, sr.h, bd, 1.0f);

        std::string title = (done ? "[Done] " : "") + ev.name;
        atlas.fontSmall.drawText(sr.x + 6, sr.y + 3, title, done ? Color{160, 178, 148, 255} : Color{234, 226, 206, 255}, true);
        float endH = ev.endHour >= 24.0f ? ev.endHour - 24.0f : ev.endHour;
        std::string tStr = formatHour(ev.startHour) + "-" + formatHour(endH);
        atlas.fontSmall.drawText(sr.x + sr.w - atlas.fontSmall.measureWidth(tStr) - 6, sr.y + 16, tStr, {220, 188, 92, 255}, true);

        // Register clickable schedule button
        buttons.push_back({sr, "", ev.actionId, false, false, 0});
        ny += 38.0f;
    }

    // =========================================================================
    // 3. RIGHT PANEL: SONGS OF SYX MINIMAP + SOUL INSPECTOR + CHRONICLE
    // =========================================================================
    Rect rightPanel{viewW - rightW - pad, topBar.y + topBar.h + pad, rightW, viewH - topH - dockH - pad * 4.0f};
    blockingRects.push_back(rightPanel);
    drawPanel(rightPanel, false);

    // Minimap
    minimapRect = {rightPanel.x + 11.0f, rightPanel.y + 10.0f, rightW - 22.0f, 166.0f};
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, atlas.minimapTex);
    glColor4ub(255, 255, 255, 255);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(minimapRect.x, minimapRect.y);
    glTexCoord2f(1, 0); glVertex2f(minimapRect.x + minimapRect.w, minimapRect.y);
    glTexCoord2f(1, 1); glVertex2f(minimapRect.x + minimapRect.w, minimapRect.y + minimapRect.h);
    glTexCoord2f(0, 1); glVertex2f(minimapRect.x, minimapRect.y + minimapRect.h);
    glEnd();
    glDisable(GL_TEXTURE_2D);

    // Plot all 36 agents onto minimap
    for (const auto& a : sim.agents) {
        float mx = minimapRect.x + (a.x / (MAP_W * TILE_SIZE)) * minimapRect.w;
        float my = minimapRect.y + (a.y / (MAP_H * TILE_SIZE)) * minimapRect.h;
        if (a.isPlayer) drawFilledRect(mx - 2.5f, my - 2.5f, 5, 5, {255, 214, 72, 255});
        else if (a.role == Role::Bodyguard) drawFilledRect(mx - 2.0f, my - 2.0f, 4, 4, {226, 68, 68, 255});
        else if (a.role == Role::Soldier || a.role == Role::Captain) drawFilledRect(mx - 1.5f, my - 1.5f, 3, 3, {104, 174, 242, 255});
        else drawFilledRect(mx - 1.2f, my - 1.2f, 2.5f, 2.5f, {226, 214, 184, 255});
    }
    // Viewport box on minimap
    float vLeft = (renderer.camX - viewW / (2.0f * renderer.zoom)) / (MAP_W * TILE_SIZE);
    float vTop  = (renderer.camY - viewH / (2.0f * renderer.zoom)) / (MAP_H * TILE_SIZE);
    float vW    = (viewW / renderer.zoom) / (MAP_W * TILE_SIZE);
    float vH    = (viewH / renderer.zoom) / (MAP_H * TILE_SIZE);
    drawOutlineRect(minimapRect.x + vLeft * minimapRect.w, minimapRect.y + vTop * minimapRect.h,
                    vW * minimapRect.w, vH * minimapRect.h, {242, 212, 118, 235}, 1.0f);
    drawOutlineRect(minimapRect.x, minimapRect.y, minimapRect.w, minimapRect.h, {158, 162, 170, 245}, 1.5f);

    // Quick camera buttons across Castle, Farms, Mine/Kiln & Village
    float qy = minimapRect.y + minimapRect.h + 6.0f;
    const char* qLbl[6] = {"Lord", "Throne", "Barracks", "Farms", "Mine/Kiln", "Village"};
    const char* qAct[6] = {"cam_lord", "cam_throne", "cam_barracks", "cam_farms", "cam_mine", "cam_village"};
    float qw = (rightW - 22.0f - 8.0f) / 3.0f;
    for (int i = 0; i < 6; ++i) {
        int col = i % 3, row = i / 3;
        UIButton qb{{rightPanel.x + 11.0f + col * (qw + 4.0f), qy + row * 28.0f, qw, 24.0f}, qLbl[i], qAct[i], false, false, 0};
        buttons.push_back(qb);
        drawButton(qb, atlas.fontSmall, mouseX, mouseY);
    }

    // Soul Inspector (modeled after Ref Img 1 Division #7 box!)
    float iy = qy + 62.0f;
    drawFilledRect(rightPanel.x + 10, iy, rightW - 20, 1, {96, 100, 108, 180});
    iy += 7.0f;

    const Agent* insp = &sim.player();
    for (const auto& a : sim.agents) if (a.id == selectedAgentId) { insp = &a; break; }

    atlas.fontMed.drawText(rightPanel.x + 12, iy, insp->isPlayer ? "Inspecting Lord" : "Soul Inspector", {234, 198, 92, 255}, true);
    UIButton bLord{{rightPanel.x + rightW - 64.0f, iy - 1.0f, 52.0f, 22.0f}, "Lord", "insp_lord", insp->isPlayer, false, 0};
    buttons.push_back(bLord); drawButton(bLord, atlas.fontSmall, mouseX, mouseY);
    iy += 26.0f;

    Rect inspBox{rightPanel.x + 10, iy, rightW - 20, 260.0f};
    drawFilledRect(inspBox.x, inspBox.y, inspBox.w, inspBox.h, {15, 16, 19, 232});
    drawOutlineRect(inspBox.x, inspBox.y, inspBox.w, inspBox.h, {92, 96, 104, 225}, 1.0f);

    float tx = inspBox.x + 8, ty = inspBox.y + 6;
    atlas.fontMed.drawText(tx, ty, insp->name, {242, 206, 98, 255}, true); ty += 21.0f;
    std::string meta = insp->title + " | " + std::to_string(insp->coins) + " Ag | Food:" + std::to_string(insp->foodStock);
    atlas.fontSmall.drawText(tx, ty, meta, {192, 184, 166, 255}, true); ty += 18.0f;
    // Emotions & Indirect Demeanor (hidden loyalty is NEVER shown as a number!)
    std::string emoLine = "Mood: " + sim.describeDominantEmotion(*insp) + " | " + sim.describeVisibleDemeanor(*insp);
    atlas.fontSmall.drawText(tx, ty, emoLine, {218, 190, 124, 255}, true); ty += 18.0f;
    atlas.fontSmall.drawText(tx, ty, "Now: " + insp->stateLabel, {154, 208, 164, 255}, true); ty += 19.0f;

    float hw = (inspBox.w - 24.0f) * 0.5f;
    drawNeedBar(tx, ty, hw, "Hunger",  insp->needs.hunger,  false, atlas.fontSmall);
    drawNeedBar(tx + hw + 8, ty, hw, "Thirst", insp->needs.thirst, false, atlas.fontSmall); ty += 29.0f;
    drawNeedBar(tx, ty, hw, "Bladder", insp->needs.bladder, true,  atlas.fontSmall);
    drawNeedBar(tx + hw + 8, ty, hw, "Bowels", insp->needs.bowel,  true,  atlas.fontSmall); ty += 29.0f;
    drawNeedBar(tx, ty, hw, "Energy",  insp->needs.energy,  false, atlas.fontSmall);
    drawNeedBar(tx + hw + 8, ty, hw, "Mood",   insp->needs.mood,   false, atlas.fontSmall); ty += 30.0f;

    // Direct Lordly Emotional / Execution Buttons on inspected NPC!
    if (!insp->isPlayer && insp->alive) {
        float tw3 = (inspBox.w - 28.0f) / 3.0f;
        UIButton bPr{{tx, ty, tw3, 24.0f}, "Praise", "praise_npc", false, true, 0};
        UIButton bSc{{tx + tw3 + 6, ty, tw3, 24.0f}, "Scold", "scold_npc", false, false, 0};
        UIButton bKl{{tx + (tw3 + 6) * 2, ty, tw3, 24.0f}, "Execute", "kill_npc", sim.player().swordDrawn, false, 0};
        buttons.push_back(bPr); drawButton(bPr, atlas.fontSmall, mouseX, mouseY);
        buttons.push_back(bSc); drawButton(bSc, atlas.fontSmall, mouseX, mouseY);
        buttons.push_back(bKl); drawButton(bKl, atlas.fontSmall, mouseX, mouseY);
        ty += 28.0f;
    } else if (insp->isPlayer) {
        std::string fLine = "Larder:" + std::to_string(sim.eco.kitchenGrain) + "G " + std::to_string(sim.eco.kitchenMeat) + "M | Wine:" +
                            std::to_string(sim.eco.fineWine) + " Spc:" + std::to_string(sim.eco.spices);
        atlas.fontSmall.drawText(tx, ty + 2, fLine, {178, 206, 152, 255}, true);
        ty += 24.0f;
    }

    drawWrappedText(tx, ty, inspBox.w - 16, "\"" + insp->thought + "\"", atlas.fontSmall, {206, 194, 164, 255});

    // Chronicle Event Log (remaining space in right panel)
    float cy = inspBox.y + inspBox.h + 10.0f;
    if (cy + 50.0f < rightPanel.y + rightPanel.h) {
        atlas.fontMed.drawText(rightPanel.x + 12, cy, "Castle Chronicle", {234, 198, 92, 255}, true);
        cy += 24.0f;
        for (const auto& le : sim.eventLog) {
            if (cy + 52.0f > rightPanel.y + rightPanel.h - 6.0f) break;
            drawFilledRect(rightPanel.x + 10, cy, rightW - 20, 50.0f, {15, 16, 19, 195});
            drawFilledRect(rightPanel.x + 10, cy, 3, 50.0f, {146, 126, 82, 220});
            atlas.fontSmall.drawText(rightPanel.x + 17, cy + 2, le.stamp, {220, 188, 92, 255}, true);
            std::string shortTxt = le.text;
            if (shortTxt.size() > 74) shortTxt = shortTxt.substr(0, 72) + "..";
            drawWrappedText(rightPanel.x + 17, cy + 17, rightW - 34, shortTxt, atlas.fontSmall, {212, 206, 192, 255});
            cy += 54.0f;
        }
    }

    // =========================================================================
    // 4. BOTTOM ROYAL COMMAND DOCK (Very Readable, Generous Sized Buttons!)
    // =========================================================================
    Rect dock{pad, viewH - dockH - pad, viewW - pad * 2.0f, dockH};
    blockingRects.push_back(dock);
    drawPanel(dock, false);

    struct CmdDef { std::string lbl; std::string act; bool gold; int badge; };
    std::string sleepLbl = (sim.player().state == AgentState::Sleeping) ? "Wake Up" : "Bedchamber";
    std::string swordLbl = sim.player().swordDrawn ? "Sheathe Sword [E]" : "Draw Sword [E]";
    std::vector<CmdDef> row1 = {
        {"Summon Food",        "summon_food",   true,  0},
        {"Dining Hall",        "go_dining",     false, 0},
        {"Privy: Piss",        "go_privy_piss", false, 0},
        {"Privy: Shit",        "go_privy_shit", false, 0},
        {"Wash Hands",         "go_wash",       false, 0},
        {sleepLbl,             "go_sleep",      false, 0},
        {swordLbl,             "toggle_sword",  sim.player().swordDrawn, 0}
    };
    std::vector<CmdDef> row2 = {
        {"Throne Court",       "go_throne",     !sim.pendingPetitions.empty(), static_cast<int>(sim.pendingPetitions.size())},
        {"Barracks (20)",      "go_barracks",   false, 0},
        {"West Farms",         "go_farms",      false, 0},
        {"Syxhold Village",    "go_village",    false, 0},
        {"Order Drill",        "order_drill",   false, 0},
        {"Grand Feast (65Ag)", "decree_feast",  false, 0},
        {"Bonus Pay (100Ag)",  "pay_bonus",     false, 0}
    };

    auto drawDockRow = [&](const std::vector<CmdDef>& row, float y) {
        float gap = 8.0f;
        float maxW = std::min(dock.w - 28.0f, 1140.0f);
        float bw = (maxW - gap * (row.size() - 1)) / float(row.size());
        float startX = dock.x + (dock.w - maxW) * 0.5f;
        for (size_t i = 0; i < row.size(); ++i) {
            UIButton b{{startX + i * (bw + gap), y, bw, 31.0f}, row[i].lbl, row[i].act, false, row[i].gold, row[i].badge};
            buttons.push_back(b);
            drawButton(b, atlas.fontSmall, mouseX, mouseY);
        }
    };
    drawDockRow(row1, dock.y + 8.0f);
    drawDockRow(row2, dock.y + 44.0f);

    // =========================================================================
    // 5. HOVER TOOLTIP (Songs of Syx dark slate box)
    // =========================================================================
    if (!isMouseOverUI(mouseX, mouseY) && !sim.hasActivePetition && !showHelp) {
        std::string tip;
        if (hoverAgent) tip = hoverAgent->name + " (" + hoverAgent->title + ") - " + hoverAgent->stateLabel;
        else if (hoverObj) tip = hoverObj->label + "  [Click to use]";
        if (!tip.empty()) {
            float tw = atlas.fontSmall.measureWidth(tip) + 18.0f;
            float tx2 = std::min(mouseX + 16.0f, viewW - tw - 10.0f);
            float ty2 = std::min(mouseY + 14.0f, viewH - 34.0f);
            drawFilledRect(tx2, ty2, tw, 24.0f, {20, 21, 24, 242});
            drawOutlineRect(tx2, ty2, tw, 24.0f, {202, 174, 96, 245}, 1.5f);
            atlas.fontSmall.drawText(tx2 + 9.0f, ty2 + 3.0f, tip, {242, 234, 214, 255}, true);
        }
    }

    // =========================================================================
    // 6. ROYAL COURT PETITION MODAL
    // =========================================================================
    if (sim.hasActivePetition) {
        drawFilledRect(0, 0, float(viewW), float(viewH), {8, 8, 10, 175});
        Rect modal{(viewW - 560.0f) * 0.5f, (viewH - 330.0f) * 0.5f, 560.0f, 330.0f};
        blockingRects.push_back({0, 0, float(viewW), float(viewH)});
        drawPanel(modal, true);

        atlas.fontMed.drawTextCentered(modal.x + modal.w * 0.5f, modal.y + 6, "ROYAL COURT PETITION", {236, 198, 92, 255}, true);
        atlas.fontLarge.drawTextCentered(modal.x + modal.w * 0.5f, modal.y + 44, sim.activePetition.title, {252, 244, 224, 255}, true);

        drawFilledRect(modal.x + 22, modal.y + 82, modal.w - 44, 112, {14, 15, 18, 230});
        drawOutlineRect(modal.x + 22, modal.y + 82, modal.w - 44, 112, {82, 86, 94, 220}, 1.0f);
        drawWrappedText(modal.x + 34, modal.y + 92, modal.w - 68, "\"" + sim.activePetition.text + "\"", atlas.fontMed, {234, 226, 206, 255});

        float by = modal.y + 210.0f;
        for (const auto& ch : sim.activePetition.choices) {
            UIButton cb{{modal.x + 22, by, modal.w - 44, 44.0f}, ch.label, "pet_" + std::to_string(ch.effectId), false, false, 0};
            buttons.push_back(cb);
            drawButton(cb, atlas.fontMed, mouseX, mouseY);
            by += 52.0f;
        }
    }

    // =========================================================================
    // 7. HELP / GUIDE MODAL
    // =========================================================================
    if (showHelp) {
        drawFilledRect(0, 0, float(viewW), float(viewH), {8, 8, 10, 175});
        Rect modal{(viewW - 600.0f) * 0.5f, (viewH - 420.0f) * 0.5f, 600.0f, 420.0f};
        blockingRects.push_back({0, 0, float(viewW), float(viewH)});
        drawPanel(modal, true);

        atlas.fontMed.drawTextCentered(modal.x + modal.w * 0.5f, modal.y + 6, "GUIDE TO CASTLE SYXHOLD", {236, 198, 92, 255}, true);
        float hy = modal.y + 46.0f;
        const std::vector<std::string> lines = {
            "Move Lord Aldric: Use WASD / Arrow Keys, or Click anywhere on the castle floor or furniture.",
            "Inspect Anyone: Left-Click any of your 2 Bodyguards, 20 Soldiers, Cooks, Servants, Merchants, Blacksmith, or Laborers to inspect their live survival needs & coins.",
            "Camera: Scroll Wheel to zoom in/out; Middle-Drag (or Shift+Left-Drag) to pan; Press C to lock camera on Lord Aldric; Space to Pause.",
            "Feel Like a Lord: Click 'Summon Food & Wine' and a servant runs to the Kitchen to fetch a silver platter directly to you! Your 2 Bodyguards shadow you and respectfully guard outside the door when you use the Royal Privy or sleep.",
            "Living Garrison (20) & Economy: Visit the Barracks Hall on the east wing to see all 20 soldier bunks. Watch them piss/shit at the Latrines, drill in the Training Yard, earn silver wages, buy food at Market Stalls, and drink at the Tavern!"
        };
        for (const auto& ln2 : lines) {
            drawWrappedText(modal.x + 24, hy, modal.w - 48, "- " + ln2, atlas.fontSmall, {232, 224, 206, 255});
            hy += 58.0f;
        }
        UIButton closeB{{modal.x + 170, modal.y + modal.h - 52, modal.w - 340, 38}, "Return to Syxhold", "close_help", false, true, 0};
        buttons.push_back(closeB);
        drawButton(closeB, atlas.fontMed, mouseX, mouseY);
    }
}
