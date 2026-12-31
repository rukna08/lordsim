#pragma once

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <cstdint>
#include <vector>
#include <mutex>
#include <atomic>

enum class SfxId : int {
    StepStone = 0,
    StepWood,
    StepGrass,
    StepCarpet,
    Piss,
    Shit,
    Wash,
    Eat,
    Drink,
    Bell,
    Platter,
    Coins,
    Anvil,
    Spar,
    Horn,
    Door,
    BedRustle,
    Parchment,
    UiClick,
    SaveSeal,
    Pig,
    Sheep,
    Cow,
    Harvest,
    CookSizzle,
    Brawl,
    Cheer,
    Scold,
    SwordDraw,
    SwordSlash,
    DeathCry,
    AxeChop,
    TreeFall,
    Pickaxe,
    FireStoke,
    HorseWhinny,
    WolfHowl,
    Thunder,
    Celebrate,
    COUNT
};

class AudioEngine {
public:
    bool enabled = true;
    float masterVolume = 0.72f;

    bool init();
    void shutdown();

    // Play a non-spatial UI/player foley sound
    void play(SfxId id, float volume = 1.0f, float pitch = 1.0f, float pan = 0.0f);

    // Play a spatialized sound in world coordinates relative to listener (camera/player)
    void playAt(SfxId id, float wx, float wy, float listenerX, float listenerY, float maxDist = 420.0f, float baseVol = 1.0f);

    // Update continuous atmospheric soundscape (wind, rain, birds, crickets, hearth crackle, fountain)
    void updateAmbience(float dt, float hour, bool playerIndoors, float hearthProximity, float fountainProximity, float rainIntensity = 0.0f);

private:
    static constexpr int SAMPLE_RATE = 44100;
    static constexpr int NUM_BUFFERS = 4;
    static constexpr int FRAMES_PER_BUF = 1024;

    struct SoundBuf {
        std::vector<float> samples; // mono float -1..1
    };

    struct ActiveVoice {
        int sfxIdx = 0;
        double pos = 0.0;
        double step = 1.0;
        float gainL = 0.5f;
        float gainR = 0.5f;
        bool active = false;
    };

    HWAVEOUT hWaveOut = nullptr;
    WAVEHDR headers[NUM_BUFFERS]{};
    std::vector<int16_t> pcmBufs[NUM_BUFFERS];
    HANDLE mixerThread = nullptr;
    std::atomic<bool> running{false};

    SoundBuf bank[static_cast<int>(SfxId::COUNT)];
    std::mutex voiceMtx;
    std::vector<ActiveVoice> voices;

    // Continuous ambient state (lock-free atomics updated from main thread)
    std::atomic<float> ambNight{0.0f};
    std::atomic<float> ambIndoor{0.0f};
    std::atomic<float> ambHearth{0.0f};
    std::atomic<float> ambFountain{0.0f};
    std::atomic<float> ambRain{0.0f};
    std::atomic<bool> ambMuted{false};

    // Real-time ambient synth state (mixer thread only)
    uint32_t rngState = 0x51a7f319u;
    float windLp = 0.0f, windLp2 = 0.0f, windModPhase = 0.0f;
    float waterLp = 0.0f, waterBp = 0.0f, rainLp = 0.0f;
    float cricketPhase = 0.0f, cricketEnv = 0.0f;
    float birdTimer = 2.0f, birdPhase = 0.0f, birdFreq = 2600.0f, birdEnv = 0.0f;
    float crackleTimer = 0.2f;
    float hearthRumble = 0.0f;

    void synthesizeAllFoley();
    static DWORD WINAPI mixerThreadProc(LPVOID param);
    void fillBuffer(int16_t* out, int frames);
    float fastRand();
};
