#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <GL/gl.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <set>

#include "types.h"
#include "map.h"
#include "sim.h"
#include "atlas.h"
#include "renderer.h"
#include "ui.h"
#include "audio.h"
#include "save.h"

struct AppState {
    WorldMap map;
    AudioEngine audio;
    Simulation sim;
    GameAtlas atlas;
    Renderer renderer;
    GameUI ui;

    int viewW = 1520;
    int viewH = 900;
    float mouseX = 760.0f;
    float mouseY = 450.0f;
    bool draggingCam = false;
    bool draggingMinimap = false;
    float dragLastX = 0.0f;
    float dragLastY = 0.0f;
    float autoSaveTimer = 0.0f;
    bool running = true;

    AppState() : map(), audio(), sim(map, &audio) {}
};

static AppState* g_app = nullptr;

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (!g_app) return DefWindowProcA(hwnd, msg, wp, lp);
    AppState& app = *g_app;

    switch (msg) {
    case WM_SIZE:
        app.viewW = std::max(320, static_cast<int>(LOWORD(lp)));
        app.viewH = std::max(240, static_cast<int>(HIWORD(lp)));
        return 0;

    case WM_CLOSE:
    case WM_DESTROY:
        app.running = false;
        PostQuitMessage(0);
        return 0;

    case WM_KEYDOWN:
        if (wp == VK_SPACE) {
            app.sim.timeScale = (app.sim.timeScale == 0) ? 1 : 0;
        } else if (wp == 'C') {
            app.renderer.followPlayer = true;
        } else if (wp == '1') {
            app.sim.timeScale = 1;
        } else if (wp == '2') {
            app.sim.timeScale = 2;
        } else if (wp == '3' || wp == '4') {
            app.sim.timeScale = 4;
        } else if (wp == 'E') {
            app.sim.togglePlayerSword();
        } else if (wp == 'F') {
            app.sim.playerAttackAgent(app.ui.selectedAgentId);
        } else if (wp == VK_ESCAPE) {
            app.ui.showHelp = false;
        }
        return 0;

    case WM_MOUSEWHEEL: {
        short delta = GET_WHEEL_DELTA_WPARAM(wp);
        float factor = (delta > 0) ? 1.15f : 0.87f;
        app.renderer.targetZoom = clampf(app.renderer.targetZoom * factor, 0.85f, 4.8f);
        return 0;
    }

    case WM_MOUSEMOVE:
        app.mouseX = static_cast<float>(GET_X_LPARAM(lp));
        app.mouseY = static_cast<float>(GET_Y_LPARAM(lp));
        if (app.draggingCam) {
            float dx = app.mouseX - app.dragLastX;
            float dy = app.mouseY - app.dragLastY;
            app.dragLastX = app.mouseX;
            app.dragLastY = app.mouseY;
            app.renderer.camX -= dx / app.renderer.zoom;
            app.renderer.camY -= dy / app.renderer.zoom;
        } else if (app.draggingMinimap) {
            app.ui.handleMinimapDrag(app.mouseX, app.mouseY, app.renderer, app.map);
        }
        return 0;

    case WM_MBUTTONDOWN:
        app.draggingCam = true;
        app.dragLastX = static_cast<float>(GET_X_LPARAM(lp));
        app.dragLastY = static_cast<float>(GET_Y_LPARAM(lp));
        app.renderer.followPlayer = false;
        SetCapture(hwnd);
        return 0;

    case WM_MBUTTONUP:
        app.draggingCam = false;
        ReleaseCapture();
        return 0;

    case WM_LBUTTONDOWN: {
        float mx = static_cast<float>(GET_X_LPARAM(lp));
        float my = static_cast<float>(GET_Y_LPARAM(lp));
        app.mouseX = mx; app.mouseY = my;

        if (app.ui.minimapRect.contains(mx, my)) {
            app.draggingMinimap = true;
            app.ui.handleMinimapDrag(mx, my, app.renderer, app.map);
            SetCapture(hwnd);
            return 0;
        }
        if (app.ui.handleClick(mx, my, app.sim, app.renderer, app.audio)) {
            return 0;
        }
        if (GetKeyState(VK_SHIFT) & 0x8000) {
            app.draggingCam = true;
            app.dragLastX = mx; app.dragLastY = my;
            app.renderer.followPlayer = false;
            SetCapture(hwnd);
            return 0;
        }

        Vec2 w = app.renderer.screenToWorld(mx, my, app.viewW, app.viewH);
        if (Agent* a = app.sim.findAgentAt(w.x, w.y)) {
            app.ui.selectedAgentId = a->id;
            if (app.sim.player().swordDrawn && !a->isPlayer && a->alive) {
                app.sim.playerAttackAgent(a->id);
            } else {
                app.audio.play(SfxId::UiClick, 0.55f);
            }
            return 0;
        }
        if (WorldObject* o = app.map.getObjectAtWorld(w.x, w.y)) {
            if (o->type == ObjType::Throne || o->type == ObjType::RoyalBed || o->type == ObjType::PrivyRoyal ||
                o->type == ObjType::PrivyCommon || o->type == ObjType::Washbasin || o->type == ObjType::DiningTable ||
                o->type == ObjType::Chair || o->type == ObjType::Bench) {
                app.sim.interactPlayerWithObject(*o);
                app.audio.play(SfxId::UiClick, 0.55f);
                return 0;
            }
        }
        app.sim.walkPlayerTo(w.x, w.y);
        app.audio.play(SfxId::UiClick, 0.45f);
        return 0;
    }

    case WM_LBUTTONUP:
        app.draggingCam = false;
        app.draggingMinimap = false;
        ReleaseCapture();
        return 0;

    case WM_RBUTTONDOWN: {
        float mx = static_cast<float>(GET_X_LPARAM(lp));
        float my = static_cast<float>(GET_Y_LPARAM(lp));
        if (app.ui.isMouseOverUI(mx, my)) return 0;
        Vec2 w = app.renderer.screenToWorld(mx, my, app.viewW, app.viewH);
        if (WorldObject* o = app.map.getObjectAtWorld(w.x, w.y)) {
            app.sim.interactPlayerWithObject(*o);
        } else {
            app.sim.walkPlayerTo(w.x, w.y);
        }
        return 0;
    }
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static int runSmokeTest() {
    WorldMap map;
    AudioEngine audio;
    bool audioOk = audio.init();
    Simulation sim(map, &audio);
    Renderer renderer;
    int guards = 0, army = 0, armyBunks = 0;
    for (const auto& a : sim.agents) {
        if (a.role == Role::Bodyguard) guards++;
        if (a.role == Role::Soldier || a.role == Role::Captain) {
            army++;
            if (auto* b = map.getObjectById(a.homeBedId); b && b->roomId == "barracks") armyBunks++;
        }
    }
    sim.summonServantToPlayer("roast & wine");
    sim.timeScale = 4;
    std::set<int> states;
    int pkHarv = 0, pkSlau = 0, pkHaul = 0, pkCook = 0, pkWood = 0, pkCoal = 0, pkOre = 0, pkForged = 0, pkFire = 0;
    for (int i = 0; i < 3600; ++i) {
        sim.update(0.05f);
        pkHarv   = std::max(pkHarv,   sim.eco.harvestedToday);
        pkSlau   = std::max(pkSlau,   sim.eco.slaughteredToday);
        pkHaul   = std::max(pkHaul,   sim.eco.hauledToday);
        pkCook   = std::max(pkCook,   sim.eco.cookedToday);
        pkWood   = std::max(pkWood,   sim.eco.woodCutToday);
        pkCoal   = std::max(pkCoal,   sim.eco.coalBurnedToday);
        pkOre    = std::max(pkOre,    sim.eco.oreMinedToday);
        pkForged = std::max(pkForged, sim.eco.forgedToday);
        pkFire   = std::max(pkFire,   sim.eco.firesStokedToday);
        for (const auto& a : sim.agents) states.insert(static_cast<int>(a.state));
    }

    // Verify Sword Draw, Execution/Kill, Reputation shift & V3 Save/Load Round-trip!
    sim.togglePlayerSword();
    int victimId = sim.agents.back().id;
    sim.player().x = sim.agents.back().x - 10.0f;
    sim.player().y = sim.agents.back().y;
    sim.playerAttackAgent(victimId);
    bool killWorked = (!sim.agents.back().alive && sim.lordTerror > 20.0f && sim.murdersCount > 0);

    const std::string testSave = "build/test_roundtrip_v3.sav";
    int savedDay = sim.day, savedWood = sim.eco.storeWood;
    float savedTerror = sim.lordTerror;
    int selId = 5;
    bool saveOk = SaveSystem::saveToFile(testSave, sim, renderer, selId);
    sim.resetFresh();
    int loadedSelId = 1;
    bool loadOk = SaveSystem::loadFromFile(testSave, sim, renderer, loadedSelId);
    bool roundTripOk = saveOk && loadOk && sim.day == savedDay && sim.eco.storeWood == savedWood &&
                       std::fabs(sim.lordTerror - savedTerror) < 0.01f && !sim.getAgentById(victimId)->alive;
    audio.shutdown();

    std::printf("Syxhold Full Systemic Test: Rooms=%zu Objs=%zu Agents=%zu Trees=%zu Animals=%zu Harv=%d Slau=%d Wood=%d Coal=%d Ore=%d Forged=%d FireStoked=%d Haul=%d Cook=%d Caravans=%d Kill=%s SaveV3=%s Audio=%s\n",
                map.rooms.size(), map.objects.size(), sim.agents.size(), sim.forestTrees.size(), sim.animals.size(),
                pkHarv, pkSlau, pkWood, pkCoal, pkOre, pkForged, pkFire, pkHaul, pkCook, sim.eco.caravanDeliveries,
                killWorked ? "OK" : "FAIL", roundTripOk ? "OK" : "FAIL", audioOk ? "OK" : "NO_DEV");
    bool ok = (guards == 2 && army == 20 && armyBunks == 20 && killWorked && roundTripOk &&
               pkHarv > 0 && pkSlau > 0 && pkWood > 0 && pkCoal > 0 && pkOre > 0 && pkHaul > 0 && pkCook > 0);
    if (!ok) { std::printf("SMOKE TEST FAILED!\n"); return 1; }
    std::printf("ALL FULL-SHIRE SYSTEMIC CHECKS PASSED!\n");
    return 0;
}

static void saveGLScreenshotBMP(const char* path, int w, int h) {
    std::vector<uint8_t> pixels(w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_BGR_EXT, GL_UNSIGNED_BYTE, pixels.data());
    int rowStride = (w * 3 + 3) & ~3;
    int imgSize = rowStride * h;
    uint8_t header[54]{};
    header[0] = 'B'; header[1] = 'M';
    int fileSize = 54 + imgSize;
    std::memcpy(header + 2, &fileSize, 4);
    int dataOff = 54;
    std::memcpy(header + 10, &dataOff, 4);
    int dibSize = 40;
    std::memcpy(header + 14, &dibSize, 4);
    std::memcpy(header + 18, &w, 4);
    std::memcpy(header + 22, &h, 4);
    uint16_t planes = 1, bpp = 24;
    std::memcpy(header + 26, &planes, 2);
    std::memcpy(header + 28, &bpp, 2);
    std::memcpy(header + 34, &imgSize, 4);
    std::ofstream ofs(path, std::ios::binary);
    ofs.write(reinterpret_cast<const char*>(header), 54);
    std::vector<uint8_t> pad(rowStride - w * 3, 0);
    for (int y = 0; y < h; ++y) {
        ofs.write(reinterpret_cast<const char*>(pixels.data() + y * w * 3), w * 3);
        if (!pad.empty()) ofs.write(reinterpret_cast<const char*>(pad.data()), pad.size());
    }
}

int main(int argc, char** argv) {
    const char* screenshotPath = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--test") == 0) return runSmokeTest();
        if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) screenshotPath = argv[++i];
    }

    SetProcessDPIAware();

    HINSTANCE hInst = GetModuleHandleA(nullptr);
    WNDCLASSA wc{};
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "SyxholdOpenGLWnd";
    RegisterClassA(&wc);

    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    int winW = std::min(1560, screenW - 60);
    int winH = std::min(920, screenH - 80);
    int posX = std::max(0, (screenW - winW) / 2);
    int posY = std::max(0, (screenH - winH) / 2);

    HWND hwnd = CreateWindowExA(
        0, wc.lpszClassName, "Castle Syxhold - Lord of the Keep (C++ / OpenGL)",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        posX, posY, winW, winH, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return 1;

    HDC hdc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cAlphaBits = 8;
    pfd.cDepthBits = 0;
    pfd.iLayerType = PFD_MAIN_PLANE;

    int pf = ChoosePixelFormat(hdc, &pfd);
    SetPixelFormat(hdc, pf, &pfd);
    HGLRC hglrc = wglCreateContext(hdc);
    wglMakeCurrent(hdc, hglrc);

    AppState app;
    g_app = &app;

    RECT rc{};
    GetClientRect(hwnd, &rc);
    app.viewW = std::max(320, int(rc.right - rc.left));
    app.viewH = std::max(240, int(rc.bottom - rc.top));

    app.atlas.buildAll(app.map);

    if (screenshotPath) {
        // Advance 90 ticks so farmers, herdsmen, haulers, soldiers & animals are all actively moving!
        for (int i = 0; i < 90; ++i) app.sim.update(0.05f);
        app.renderer.followPlayer = false;
        // Zoomed-out Shire overview showing Castle South Gate, King's Road, Syxhold Village, West Farms & East Animal Pastures!
        app.renderer.camX = 72.0f * TILE_SIZE;
        app.renderer.camY = 66.0f * TILE_SIZE;
        app.renderer.zoom = 1.05f;
        app.renderer.targetZoom = 1.05f;
        app.renderer.renderWorld(app.sim, app.atlas, app.ui.selectedAgentId, nullptr, app.viewW, app.viewH, 1.5f);
        app.ui.render(app.sim, app.atlas, app.renderer, app.audio, nullptr, nullptr, app.viewW, app.viewH, 0.0f, 0.0f);
        glFinish();
        saveGLScreenshotBMP(screenshotPath, app.viewW, app.viewH);
        app.atlas.destroy();
        g_app = nullptr;
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(hglrc);
        ReleaseDC(hwnd, hdc);
        DestroyWindow(hwnd);
        return 0;
    }

    // Initialize realistic procedural foley & ambient audio
    app.audio.init();

    // Auto-load saved castle chronicle if present!
    if (SaveSystem::exists(SaveSystem::DEFAULT_PATH)) {
        if (SaveSystem::loadFromFile(SaveSystem::DEFAULT_PATH, app.sim, app.renderer, app.ui.selectedAgentId)) {
            app.ui.showToast("Saved Castle Chronicle Restored", 3.0f);
        }
    }

    LARGE_INTEGER freq{}, prev{}, now{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);
    float totalSec = 0.0f;

    MSG msg{};
    while (app.running) {
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { app.running = false; break; }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!app.running) break;

        QueryPerformanceCounter(&now);
        float dt = static_cast<float>(double(now.QuadPart - prev.QuadPart) / double(freq.QuadPart));
        prev = now;
        if (dt > 0.05f) dt = 0.05f;
        totalSec += dt;

        // Handle UI Save / New Game requests & periodic auto-save
        if (app.ui.toastTimer > 0.0f) app.ui.toastTimer -= dt;
        app.autoSaveTimer += dt;
        if (app.ui.requestSave || app.sim.autoSaveRequested || app.autoSaveTimer >= 60.0f) {
            bool manual = app.ui.requestSave;
            app.ui.requestSave = false;
            app.sim.autoSaveRequested = false;
            app.autoSaveTimer = 0.0f;
            if (SaveSystem::saveToFile(SaveSystem::DEFAULT_PATH, app.sim, app.renderer, app.ui.selectedAgentId)) {
                if (manual) {
                    app.audio.play(SfxId::SaveSeal, 0.82f);
                    app.sim.log("Castle Syxhold chronicle saved to disk.");
                    app.ui.showToast("Chronicle Saved!", 2.4f);
                }
            }
        }
        if (app.ui.requestNewGame) {
            app.ui.requestNewGame = false;
            app.sim.resetFresh();
            app.ui.selectedAgentId = app.sim.player().id;
            app.renderer.camX = app.sim.player().x;
            app.renderer.camY = app.sim.player().y;
            app.renderer.followPlayer = true;
            SaveSystem::saveToFile(SaveSystem::DEFAULT_PATH, app.sim, app.renderer, app.ui.selectedAgentId);
            app.ui.showToast("New Reign Started!", 2.6f);
        }

        // Smooth WASD / Arrow movement for Lord Aldric
        float mx = 0.0f, my = 0.0f;
        if (GetForegroundWindow() == hwnd) {
            if ((GetAsyncKeyState('W') & 0x8000) || (GetAsyncKeyState(VK_UP) & 0x8000))    my -= 1.0f;
            if ((GetAsyncKeyState('S') & 0x8000) || (GetAsyncKeyState(VK_DOWN) & 0x8000))  my += 1.0f;
            if ((GetAsyncKeyState('A') & 0x8000) || (GetAsyncKeyState(VK_LEFT) & 0x8000))  mx -= 1.0f;
            if ((GetAsyncKeyState('D') & 0x8000) || (GetAsyncKeyState(VK_RIGHT) & 0x8000)) mx += 1.0f;
        }
        if (mx != 0.0f || my != 0.0f) {
            app.sim.movePlayerManual(mx, my, dt);
        }

        // Update spatial listener & living medieval ambient soundscape
        app.sim.listenerX = app.renderer.camX;
        app.sim.listenerY = app.renderer.camY;
        int ltx = static_cast<int>(app.renderer.camX / TILE_SIZE);
        int lty = static_cast<int>(app.renderer.camY / TILE_SIZE);
        bool indoors = app.map.inBounds(ltx, lty) && app.map.indoor[app.map.idx(ltx, lty)] != 0;
        float hearthProx = 0.0f;
        for (const auto& ls : app.map.lightSources) {
            float d = std::hypot(ls.x - app.renderer.camX, ls.y - app.renderer.camY);
            hearthProx = std::max(hearthProx, clampf(1.0f - d / 190.0f, 0.0f, 1.0f));
        }
        float fntDist = std::hypot((CASTLE_OX + 46.5f) * TILE_SIZE - app.renderer.camX, (CASTLE_OY + 39.5f) * TILE_SIZE - app.renderer.camY);
        float fntProx = clampf(1.0f - fntDist / 220.0f, 0.0f, 1.0f);
        app.audio.updateAmbience(dt, app.sim.hour, indoors, hearthProx, fntProx, app.sim.rainIntensity);

        app.sim.update(dt);

        // Hover detection
        const Agent* hoverAgent = nullptr;
        const WorldObject* hoverObj = nullptr;
        if (!app.ui.isMouseOverUI(app.mouseX, app.mouseY)) {
            Vec2 w = app.renderer.screenToWorld(app.mouseX, app.mouseY, app.viewW, app.viewH);
            hoverAgent = app.sim.findAgentAt(w.x, w.y);
            hoverObj = app.map.getObjectAtWorld(w.x, w.y);
        }

        app.renderer.renderWorld(app.sim, app.atlas, app.ui.selectedAgentId, hoverObj, app.viewW, app.viewH, totalSec);
        app.ui.render(app.sim, app.atlas, app.renderer, app.audio, hoverAgent, hoverObj, app.viewW, app.viewH, app.mouseX, app.mouseY);

        SwapBuffers(hdc);
        Sleep(1);
    }

    // Automatic save on graceful exit!
    SaveSystem::saveToFile(SaveSystem::DEFAULT_PATH, app.sim, app.renderer, app.ui.selectedAgentId);
    app.audio.shutdown();
    app.atlas.destroy();
    g_app = nullptr;
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(hglrc);
    ReleaseDC(hwnd, hdc);
    return 0;
}
