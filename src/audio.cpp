#include "audio.h"
#include <cmath>
#include <algorithm>
#include <cstring>

static constexpr double PI_D = 3.14159265358979323846;

namespace {
struct LocalRng {
    uint32_t s = 123456789u;
    explicit LocalRng(uint32_t seed) : s(seed ? seed : 1u) {}
    float next() {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (static_cast<float>(s) / 4294967295.0f) * 2.0f - 1.0f;
    }
    float next01() { return next() * 0.5f + 0.5f; }
};

// Simple 2-pole state-variable filter for realistic foley shaping
struct SVF {
    float low = 0.0f, band = 0.0f;
    void step(float in, float cutoffHz, float q, float sr) {
        float f = std::min(0.85f, 2.0f * std::sin(float(PI_D) * cutoffHz / sr));
        float high = in - low - q * band;
        band += f * high;
        low += f * band;
    }
};

void normalize(std::vector<float>& buf, float targetPeak = 0.88f) {
    float pk = 0.0001f;
    for (float v : buf) pk = std::max(pk, std::fabs(v));
    float g = targetPeak / pk;
    for (float& v : buf) v = std::clamp(v * g, -0.98f, 0.98f);
}

void fadeOut(std::vector<float>& buf, int samples) {
    int n = static_cast<int>(buf.size());
    int s = std::min(n, samples);
    for (int i = 0; i < s; ++i) {
        float k = 1.0f - float(i) / float(s);
        buf[n - s + i] *= k;
    }
}
} // namespace

float AudioEngine::fastRand() {
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return (static_cast<float>(rngState) / 4294967295.0f) * 2.0f - 1.0f;
}

bool AudioEngine::init() {
    synthesizeAllFoley();

    WAVEFORMATEX wf{};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = SAMPLE_RATE;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = wf.nChannels * (wf.wBitsPerSample / 8);
    wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;

    if (waveOutOpen(&hWaveOut, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        hWaveOut = nullptr;
        return false;
    }

    for (int i = 0; i < NUM_BUFFERS; ++i) {
        pcmBufs[i].assign(FRAMES_PER_BUF * 2, 0);
        std::memset(&headers[i], 0, sizeof(WAVEHDR));
        headers[i].lpData = reinterpret_cast<LPSTR>(pcmBufs[i].data());
        headers[i].dwBufferLength = static_cast<DWORD>(pcmBufs[i].size() * sizeof(int16_t));
        waveOutPrepareHeader(hWaveOut, &headers[i], sizeof(WAVEHDR));
        headers[i].dwFlags |= WHDR_DONE;
    }

    running = true;
    mixerThread = CreateThread(nullptr, 0, mixerThreadProc, this, 0, nullptr);
    return true;
}

void AudioEngine::shutdown() {
    running = false;
    if (mixerThread) {
        WaitForSingleObject(mixerThread, 1500);
        CloseHandle(mixerThread);
        mixerThread = nullptr;
    }
    if (hWaveOut) {
        waveOutReset(hWaveOut);
        for (int i = 0; i < NUM_BUFFERS; ++i) {
            waveOutUnprepareHeader(hWaveOut, &headers[i], sizeof(WAVEHDR));
        }
        waveOutClose(hWaveOut);
        hWaveOut = nullptr;
    }
}

void AudioEngine::play(SfxId id, float volume, float pitch, float pan) {
    if (!enabled || !hWaveOut) return;
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= static_cast<int>(SfxId::COUNT) || bank[idx].samples.empty()) return;

    float p = std::clamp(pan, -1.0f, 1.0f);
    float gainL = volume * std::sqrt(0.5f * (1.0f - p));
    float gainR = volume * std::sqrt(0.5f * (1.0f + p));

    std::lock_guard<std::mutex> lk(voiceMtx);
    if (voices.size() > 36) voices.erase(voices.begin());
    voices.push_back({idx, 0.0, std::clamp(double(pitch), 0.65, 1.5), gainL, gainR, true});
}

void AudioEngine::playAt(SfxId id, float wx, float wy, float listenerX, float listenerY, float maxDist, float baseVol) {
    if (!enabled || !hWaveOut) return;
    float dx = wx - listenerX;
    float dy = wy - listenerY;
    float dist = std::hypot(dx, dy);
    if (dist > maxDist) return;
    float atten = 1.0f - (dist / maxDist);
    atten = atten * atten; // realistic inverse-square-like distance rolloff
    float pan = std::clamp(dx / (maxDist * 0.6f), -0.85f, 0.85f);
    float pitchJitter = 0.93f + 0.14f * ((static_cast<int>(wx * 13 + wy * 7) & 255) / 255.0f);
    play(id, baseVol * atten, pitchJitter, pan);
}

void AudioEngine::updateAmbience(float, float hour, bool playerIndoors, float hearthProximity, float fountainProximity, float rainIntensity) {
    ambMuted.store(!enabled);
    float night = 0.0f;
    if (hour >= 20.0f || hour < 5.5f) night = 1.0f;
    else if (hour >= 17.5f) night = (hour - 17.5f) / 2.5f;
    else if (hour < 7.0f) night = 1.0f - (hour - 5.5f) / 1.5f;
    ambNight.store(std::clamp(night, 0.0f, 1.0f));
    ambIndoor.store(playerIndoors ? 1.0f : 0.0f);
    ambHearth.store(std::clamp(hearthProximity, 0.0f, 1.0f));
    ambFountain.store(std::clamp(fountainProximity, 0.0f, 1.0f));
    ambRain.store(std::clamp(rainIntensity, 0.0f, 1.0f));
}

DWORD WINAPI AudioEngine::mixerThreadProc(LPVOID param) {
    AudioEngine* self = static_cast<AudioEngine*>(param);
    while (self->running.load()) {
        bool queuedAny = false;
        for (int i = 0; i < NUM_BUFFERS; ++i) {
            if (self->headers[i].dwFlags & WHDR_DONE) {
                self->fillBuffer(self->pcmBufs[i].data(), FRAMES_PER_BUF);
                waveOutWrite(self->hWaveOut, &self->headers[i], sizeof(WAVEHDR));
                queuedAny = true;
            }
        }
        if (!queuedAny) Sleep(4);
    }
    return 0;
}

void AudioEngine::fillBuffer(int16_t* out, int frames) {
    if (ambMuted.load()) {
        std::memset(out, 0, frames * 2 * sizeof(int16_t));
        return;
    }

    const float night = ambNight.load();
    const float indoor = ambIndoor.load();
    const float hearth = ambHearth.load();
    const float fountain = ambFountain.load();
    const float rain = ambRain.load();
    const float master = masterVolume;

    std::vector<float> mixL(frames, 0.0f), mixR(frames, 0.0f);

    // 1. Mix active foley voices
    {
        std::lock_guard<std::mutex> lk(voiceMtx);
        for (auto& v : voices) {
            if (!v.active) continue;
            const auto& smp = bank[v.sfxIdx].samples;
            const size_t len = smp.size();
            for (int i = 0; i < frames; ++i) {
                size_t i0 = static_cast<size_t>(v.pos);
                if (i0 + 1 >= len) { v.active = false; break; }
                float frac = static_cast<float>(v.pos - double(i0));
                float s = smp[i0] * (1.0f - frac) + smp[i0 + 1] * frac;
                mixL[i] += s * v.gainL;
                mixR[i] += s * v.gainR;
                v.pos += v.step;
            }
        }
        voices.erase(std::remove_if(voices.begin(), voices.end(), [](const ActiveVoice& v) { return !v.active; }), voices.end());
    }

    // 2. Continuous realistic medieval ambient soundscape
    const float invSr = 1.0f / float(SAMPLE_RATE);
    for (int i = 0; i < frames; ++i) {
        float n = fastRand();

        // Soft castle breeze (outdoors louder, muffled indoors)
        windModPhase += invSr * 0.22f;
        float windCut = 0.012f + 0.010f * std::sin(windModPhase * 6.283f);
        windLp += windCut * (n - windLp);
        windLp2 += (windCut * 0.7f) * (windLp - windLp2);
        float windGain = (1.0f - indoor * 0.72f) * 0.055f;
        float ambL = windLp2 * windGain;
        float ambR = windLp2 * windGain * 0.94f;

        // Warm hearth/brazier fire crackle + low wood-fire rumble
        if (hearth > 0.02f) {
            hearthRumble += 0.008f * (n - hearthRumble);
            float fire = hearthRumble * 0.08f;
            crackleTimer -= invSr;
            if (crackleTimer <= 0.0f) {
                crackleTimer = 0.04f + std::fabs(fastRand()) * 0.38f;
                fire += fastRand() * 0.32f; // sharp crisp ember pop!
            }
            ambL += fire * hearth * 0.35f;
            ambR += fire * hearth * 0.35f;
        }

        // Courtyard fountain water trickle
        if (fountain > 0.02f) {
            float wn = fastRand();
            waterLp += 0.14f * (wn - waterLp);
            waterBp += 0.05f * (waterLp - waterBp);
            float trickle = (waterLp - waterBp) * 0.14f * fountain;
            ambL += trickle;
            ambR += trickle * 0.9f;
        }

        // Dynamic Shire Rainstorm ambience (crisp outdoors, muffled roof patter indoors!)
        if (rain > 0.02f) {
            float rn = fastRand();
            float rCut = (indoor > 0.5f) ? 0.09f : 0.34f;
            rainLp += rCut * (rn - rainLp);
            float rGain = rain * ((indoor > 0.5f) ? 0.065f : 0.115f);
            ambL += rainLp * rGain;
            ambR += (rainLp * 0.92f + fastRand() * 0.08f * rCut) * rGain;
        }

        // Nighttime rhythmic meadow crickets (outdoors)
        if (night > 0.25f && indoor < 0.7f) {
            cricketPhase += invSr * 4350.0f * 6.28318f;
            float pulse = std::sin(windModPhase * 28.0f) > 0.35f ? 1.0f : 0.0f;
            float chirp = std::sin(windModPhase * 260.0f) > 0.0f ? 1.0f : 0.0f;
            float cSig = std::sin(cricketPhase) * pulse * chirp * 0.011f * night * (1.0f - indoor * 0.7f);
            ambL += cSig * 0.8f;
            ambR += cSig * 1.1f;
        }

        // Daytime distant birdsong (outdoors)
        if (night < 0.3f && indoor < 0.5f) {
            birdTimer -= invSr;
            if (birdTimer <= 0.0f) {
                birdTimer = 3.5f + std::fabs(fastRand()) * 7.5f;
                birdEnv = 0.14f;
                birdFreq = 2300.0f + std::fabs(fastRand()) * 1400.0f;
            }
            if (birdEnv > 0.001f) {
                birdEnv *= 0.99945f;
                float fm = birdFreq + std::sin(birdEnv * 110.0f) * 420.0f;
                birdPhase += invSr * fm * 6.28318f;
                float bSig = std::sin(birdPhase) * birdEnv * 0.09f * (1.0f - night) * (1.0f - indoor);
                ambL += bSig * 1.1f;
                ambR += bSig * 0.7f;
            }
        }

        // Soft tanh limiter for warm, distortion-free headroom
        float L = std::tanh((mixL[i] + ambL) * master);
        float R = std::tanh((mixR[i] + ambR) * master);
        out[i * 2 + 0] = static_cast<int16_t>(L * 32000.0f);
        out[i * 2 + 1] = static_cast<int16_t>(R * 32000.0f);
    }
}

// =========================================================================
// PHYSICALLY MODELED MEDIEVAL FOLEY SYNTHESIZER (NO GENERIC BEEPS!)
// =========================================================================
void AudioEngine::synthesizeAllFoley() {
    const float sr = float(SAMPLE_RATE);

    // 1. Stone / Cobblestone Footstep (leather heel tap + fine stone grit scuff)
    {
        auto& b = bank[int(SfxId::StepStone)].samples;
        int len = int(sr * 0.13f);
        b.assign(len, 0.0f);
        LocalRng r(101); SVF grit, body;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env1 = std::exp(-t * 58.0f);
            float env2 = (t > 0.022f) ? std::exp(-(t - 0.022f) * 42.0f) : 0.0f;
            float n = r.next();
            grit.step(n, 2400.0f, 0.65f, sr);
            body.step(n, 380.0f, 0.55f, sr);
            float tap = std::sin(2.0 * PI_D * (190.0 - t * 650.0) * t) * std::exp(-t * 90.0f) * 0.55f;
            b[i] = tap + body.low * env1 * 0.9f + grit.band * (env1 * 0.6f + env2 * 0.55f);
        }
        normalize(b, 0.72f);
    }

    // 2. Oak / Redwood Floorboard Footstep (hollow wooden thud + plank resonance)
    {
        auto& b = bank[int(SfxId::StepWood)].samples;
        int len = int(sr * 0.15f);
        b.assign(len, 0.0f);
        LocalRng r(102); SVF f;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            f.step(r.next(), 650.0f, 0.7f, sr);
            float thud = std::sin(2.0 * PI_D * (128.0 - t * 240.0) * t) * std::exp(-t * 42.0f);
            float knock = std::sin(2.0 * PI_D * 310.0 * t) * std::exp(-t * 72.0f) * 0.45f;
            float creak = std::sin(2.0 * PI_D * (480.0 + t * 180.0) * t) * std::exp(-t * 24.0f) * 0.08f;
            b[i] = thud * 0.8f + knock + creak + f.band * std::exp(-t * 48.0f) * 0.45f;
        }
        normalize(b, 0.70f);
    }

    // 3. Grass / Gravel / Sand Footstep (granular crunch & brush rustle)
    {
        auto& b = bank[int(SfxId::StepGrass)].samples;
        int len = int(sr * 0.16f);
        b.assign(len, 0.0f);
        LocalRng r(103); SVF hi, mid;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::sin(std::min(1.0f, t / 0.03f) * 1.57f) * std::exp(-t * 22.0f);
            float grain = (r.next01() > 0.82f) ? r.next() * 1.8f : r.next() * 0.5f;
            hi.step(grain, 3600.0f, 0.6f, sr);
            mid.step(r.next(), 950.0f, 0.8f, sr);
            b[i] = (hi.band * 0.85f + mid.band * 0.45f) * env;
        }
        normalize(b, 0.62f);
    }

    // 4. Carpet Footstep (soft muffled low-pass thump)
    {
        auto& b = bank[int(SfxId::StepCarpet)].samples;
        int len = int(sr * 0.11f);
        b.assign(len, 0.0f);
        LocalRng r(104); SVF lo;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            lo.step(r.next(), 240.0f, 0.9f, sr);
            b[i] = lo.low * std::exp(-t * 36.0f);
        }
        normalize(b, 0.46f);
    }

    // 5. Realistic Pissing Foley (modulated liquid stream hitting stone trough + tiny splash bubbles)
    {
        auto& b = bank[int(SfxId::Piss)].samples;
        int len = int(sr * 2.1f);
        b.assign(len, 0.0f);
        LocalRng r(201); SVF streamF, splashF;
        float bubblePhase = 0.0f, bubbleEnv = 0.0f, bubbleFreq = 900.0f;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float att = std::min(1.0f, t / 0.18f);
            float rel = (t > 1.65f) ? std::max(0.0f, 1.0f - (t - 1.65f) / 0.45f) : 1.0f;
            float flowMod = 0.78f + 0.22f * std::sin(t * 7.5f) + 0.10f * std::sin(t * 19.0f);
            float n = r.next();
            streamF.step(n, 1650.0f + std::sin(t * 5.2f) * 380.0f, 0.45f, sr);
            splashF.step(r.next(), 3800.0f + std::sin(t * 13.0f) * 700.0f, 0.65f, sr);

            if (r.next01() < 0.0018f) { bubbleEnv = 0.55f; bubbleFreq = 720.0f + r.next01() * 820.0f; }
            bubbleEnv *= 0.9965f;
            bubbleFreq *= 1.00025f;
            bubblePhase += float(2.0 * PI_D) * bubbleFreq / sr;
            float bub = std::sin(bubblePhase) * bubbleEnv * 0.25f;

            b[i] = (streamF.band * 0.75f + splashF.band * 0.52f + bub) * att * rel * flowMod;
        }
        fadeOut(b, 2000);
        normalize(b, 0.66f);
    }

    // 6. Realistic Shitting Foley (muffled stone garderobe relief + heavy water plop & splash)
    {
        auto& b = bank[int(SfxId::Shit)].samples;
        int len = int(sr * 1.45f);
        b.assign(len, 0.0f);
        LocalRng r(202); SVF f1, f2;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float sig = 0.0f;
            // Subtle low stone-chamber relief air before drop (0.0 - 0.45s)
            if (t < 0.55f) {
                float e = std::sin(t / 0.55f * float(PI_D));
                f1.step(r.next(), 160.0f + std::sin(t * 18.0f) * 45.0f, 0.35f, sr);
                sig += f1.band * e * 0.42f;
            }
            // Realistic heavy water plop at t = 0.58s & smaller second plop at t = 1.02s!
            auto addPlop = [&](float t0, float baseF, float amp) {
                if (t < t0) return 0.0f;
                float dt = t - t0;
                // Authentic Minnaert bubble rising pitch!
                float freq = baseF * (1.0f + 2.4f * (1.0f - std::exp(-dt * 24.0f)));
                float bloop = std::sin(2.0 * PI_D * freq * dt) * std::exp(-dt * 22.0f);
                f2.step(r.next(), 1800.0f, 0.7f, sr);
                float splash = f2.band * std::exp(-dt * 18.0f) * 0.55f;
                return (bloop * 0.85f + splash) * amp;
            };
            sig += addPlop(0.56f, 145.0f, 1.0f);
            sig += addPlop(0.98f, 190.0f, 0.62f);
            b[i] = sig;
        }
        fadeOut(b, 2000);
        normalize(b, 0.70f);
    }

    // 7. Wash Hands (lively stone basin water sloshes & droplets)
    {
        auto& b = bank[int(SfxId::Wash)].samples;
        int len = int(sr * 1.15f);
        b.assign(len, 0.0f);
        LocalRng r(203); SVF slosh;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float wave = std::pow(std::max(0.0f, std::sin(t * 9.5f)), 1.5f);
            float env = std::min(1.0f, t / 0.08f) * std::min(1.0f, (1.15f - t) / 0.25f);
            slosh.step(r.next(), 1100.0f + wave * 1700.0f, 0.5f, sr);
            b[i] = slosh.band * (0.35f + 0.65f * wave) * env;
        }
        normalize(b, 0.68f);
    }

    // 8. Eating Roast & Bread (realistic layered crunch/chews + subtle cutlery clink)
    {
        auto& b = bank[int(SfxId::Eat)].samples;
        int len = int(sr * 0.95f);
        b.assign(len, 0.0f);
        LocalRng r(204); SVF crunch;
        float bites[3] = {0.05f, 0.34f, 0.62f};
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = 0.0f;
            for (float bt : bites) {
                if (t >= bt && t < bt + 0.20f) {
                    float dt = t - bt;
                    env += std::sin(dt / 0.20f * float(PI_D)) * (0.6f + 0.4f * std::fabs(std::sin(dt * 85.0f)));
                }
            }
            float gr = (r.next01() > 0.72f) ? r.next() * 2.0f : r.next() * 0.5f;
            crunch.step(gr, 1900.0f, 0.55f, sr);
            // Tiny silver fork/knife tap on pewter plate at t=0.02
            float clink = (t > 0.01f) ? (std::sin(2.0 * PI_D * 3420.0 * t) + 0.6f * std::sin(2.0 * PI_D * 5180.0 * t)) * std::exp(-(t - 0.01f) * 38.0f) * 0.25f : 0.0f;
            b[i] = crunch.band * env + clink;
        }
        normalize(b, 0.68f);
    }

    // 9. Drinking Wine/Ale (rising liquid pour + gulp)
    {
        auto& b = bank[int(SfxId::Drink)].samples;
        int len = int(sr * 0.85f);
        b.assign(len, 0.0f);
        LocalRng r(205); SVF f;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float gurgle = 0.5f + 0.5f * std::sin(t * 42.0f);
            f.step(r.next(), 650.0f + t * 900.0f + gurgle * 260.0f, 0.35f, sr);
            float env = std::min(1.0f, t / 0.05f) * std::max(0.0f, 1.0f - std::max(0.0f, t - 0.55f) / 0.30f);
            b[i] = f.band * env * (0.45f + 0.55f * gurgle);
        }
        normalize(b, 0.66f);
    }

    // 10. Authentic Cast-Brass Servant Handbell (real inharmonic bronze modal ratios!)
    {
        auto& b = bank[int(SfxId::Bell)].samples;
        int len = int(sr * 1.4f);
        b.assign(len, 0.0f);
        const float f0 = 784.0f;
        const float ratios[5] = {1.0f, 2.0f, 2.756f, 4.07f, 5.43f};
        const float amps[5]   = {1.0f, 0.62f, 0.44f, 0.26f, 0.16f};
        const float dec[5]    = {2.6f, 3.8f,  5.5f,  8.0f,  12.0f};
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float s = 0.0f;
            for (int k = 0; k < 5; ++k) {
                s += std::sin(2.0 * PI_D * f0 * ratios[k] * t) * amps[k] * std::exp(-t * dec[k]);
            }
            // Second gentle ring at 0.24s
            if (t > 0.24f) {
                float dt = t - 0.24f;
                for (int k = 0; k < 5; ++k)
                    s += std::sin(2.0 * PI_D * f0 * 1.01f * ratios[k] * dt) * amps[k] * 0.72f * std::exp(-dt * dec[k]);
            }
            b[i] = s;
        }
        fadeOut(b, 2000);
        normalize(b, 0.76f);
    }

    // 11. Silver Platter & Goblet Served
    {
        auto& b = bank[int(SfxId::Platter)].samples;
        int len = int(sr * 0.55f);
        b.assign(len, 0.0f);
        LocalRng r(206); SVF wood;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            wood.step(r.next(), 260.0f, 0.6f, sr);
            float thump = wood.low * std::exp(-t * 34.0f) * 1.1f;
            float silver = (std::sin(2.0 * PI_D * 2180.0 * t) * 0.5f + std::sin(2.0 * PI_D * 3690.0 * t) * 0.35f +
                            std::sin(2.0 * PI_D * 5410.0 * t) * 0.22f) * std::exp(-t * 14.0f);
            float goblet = (t > 0.11f) ? std::sin(2.0 * PI_D * 1460.0 * (t - 0.11f)) * std::exp(-(t - 0.11f) * 11.0f) * 0.45f : 0.0f;
            b[i] = thump + silver + goblet;
        }
        normalize(b, 0.72f);
    }

    // 12. Realistic Silver Coins Clinking Into Purse (staggered metallic disc chinks!)
    {
        auto& b = bank[int(SfxId::Coins)].samples;
        int len = int(sr * 0.65f);
        b.assign(len, 0.0f);
        const float starts[4] = {0.0f, 0.075f, 0.145f, 0.23f};
        const float freqs[4]  = {4620.0f, 5280.0f, 4890.0f, 5610.0f};
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float s = 0.0f;
            for (int c = 0; c < 4; ++c) {
                if (t < starts[c]) continue;
                float dt = t - starts[c];
                float f = freqs[c];
                s += (std::sin(2.0 * PI_D * f * dt) + 0.65f * std::sin(2.0 * PI_D * f * 1.41f * dt) +
                      0.4f * std::sin(2.0 * PI_D * f * 2.13f * dt)) * std::exp(-dt * 26.0f) * (1.0f - c * 0.14f);
            }
            b[i] = s;
        }
        normalize(b, 0.70f);
    }

    // 13. Blacksmith Hammer on Steel Anvil (crisp transient + ringing high-Q steel modes!)
    {
        auto& b = bank[int(SfxId::Anvil)].samples;
        int len = int(sr * 1.15f);
        b.assign(len, 0.0f);
        LocalRng r(207); SVF impact;
        const float modes[5] = {1380.0f, 2490.0f, 3810.0f, 5240.0f, 6820.0f};
        const float amps[5]  = {0.85f,   1.0f,    0.68f,   0.42f,   0.22f};
        const float decs[5]  = {4.2f,    5.1f,    7.4f,    10.5f,   15.0f};
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            impact.step(r.next(), 3200.0f, 0.6f, sr);
            float strike = impact.band * std::exp(-t * 120.0f) * 1.4f;
            float ring = 0.0f;
            for (int m = 0; m < 5; ++m) ring += std::sin(2.0 * PI_D * modes[m] * t) * amps[m] * std::exp(-t * decs[m]);
            b[i] = strike + ring;
        }
        fadeOut(b, 1500);
        normalize(b, 0.80f);
    }

    // 14. Garrison Sparring (steel blade scrape/clatter + heavy straw dummy thwack)
    {
        auto& b = bank[int(SfxId::Spar)].samples;
        int len = int(sr * 0.42f);
        b.assign(len, 0.0f);
        LocalRng r(208); SVF straw;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            straw.step(r.next(), 750.0f, 0.7f, sr);
            float thwack = straw.low * std::exp(-t * 32.0f) * 1.2f + straw.band * std::exp(-t * 45.0f) * 0.6f;
            float steel = (std::sin(2.0 * PI_D * 1840.0 * t) * 0.5f + std::sin(2.0 * PI_D * 3190.0 * t) * 0.4f +
                           std::sin(2.0 * PI_D * 4720.0 * t) * 0.25f) * std::exp(-t * 18.0f);
            b[i] = thwack + steel * 0.75f;
        }
        normalize(b, 0.72f);
    }

    // 15. Deep Medieval War / Royal Horn (rich brassy harmonics + breath noise + vibrato + courtyard echo!)
    {
        auto& b = bank[int(SfxId::Horn)].samples;
        int len = int(sr * 2.35f);
        b.assign(len, 0.0f);
        LocalRng r(209); SVF brass, breath;
        double ph = 0.0;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = 0.0f;
            float pitch = 146.83f; // Deep D3 horn
            if (t < 0.75f) {
                env = std::min(1.0f, t / 0.14f) * (t > 0.60f ? std::max(0.0f, 1.0f - (t - 0.60f) / 0.15f) : 1.0f);
                pitch = 146.83f * (1.0f + 0.006f * std::sin(t * 30.0f));
            } else if (t >= 0.80f && t < 2.15f) {
                float dt = t - 0.80f;
                env = std::min(1.0f, dt / 0.16f) * (dt > 0.95f ? std::max(0.0f, 1.0f - (dt - 0.95f) / 0.40f) : 1.0f);
                pitch = 220.0f * (1.0f + 0.008f * std::sin(dt * 32.0f)); // A3 fifth!
            }
            ph += 2.0 * PI_D * pitch / sr;
            // Rich brass waveform (fundamental + strong 2nd, 3rd, 4th, 5th harmonics)
            float raw = float(std::sin(ph) * 0.55 + std::sin(ph * 2.0) * 0.45 + std::sin(ph * 3.0) * 0.34 +
                              std::sin(ph * 4.0) * 0.22 + std::sin(ph * 5.0) * 0.14 + std::sin(ph * 6.0) * 0.08);
            brass.step(raw, 780.0f + env * 520.0f, 0.75f, sr);
            breath.step(r.next(), 1200.0f, 0.8f, sr);
            b[i] = (brass.low * 0.85f + breath.band * 0.09f) * env;
        }
        // Add subtle stone courtyard slapback echo (0.28s delay)
        int dSmp = int(sr * 0.28f);
        for (int i = dSmp; i < len; ++i) b[i] += b[i - dSmp] * 0.26f;
        fadeOut(b, 3000);
        normalize(b, 0.78f);
    }

    // 16. Heavy Keep Oak Door Creak & Iron Latch
    {
        auto& b = bank[int(SfxId::Door)].samples;
        int len = int(sr * 0.45f);
        b.assign(len, 0.0f);
        LocalRng r(210); SVF f;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float creak = std::sin(2.0 * PI_D * (220.0 + std::sin(t * 28.0) * 40.0 + t * 140.0) * t) *
                          std::sin(std::min(1.0f, t / 0.28f) * float(PI_D)) * 0.38f;
            float latch = (t > 0.28f) ? (std::sin(2.0 * PI_D * 145.0 * (t - 0.28f)) * std::exp(-(t - 0.28f) * 44.0f) +
                          std::sin(2.0 * PI_D * 920.0 * (t - 0.28f)) * std::exp(-(t - 0.28f) * 65.0f) * 0.4f) : 0.0f;
            f.step(r.next(), 480.0f, 0.7f, sr);
            b[i] = creak + latch + f.band * std::exp(-t * 14.0f) * 0.25f;
        }
        normalize(b, 0.66f);
    }

    // 17. Linen Sheets / Bedchamber Rustle
    {
        auto& b = bank[int(SfxId::BedRustle)].samples;
        int len = int(sr * 0.65f);
        b.assign(len, 0.0f);
        LocalRng r(211); SVF cloth;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::sin(t / 0.65f * float(PI_D)) * (0.65f + 0.35f * std::sin(t * 14.0f));
            cloth.step(r.next(), 950.0f + std::sin(t * 7.0f) * 350.0f, 0.7f, sr);
            b[i] = cloth.band * env;
        }
        normalize(b, 0.56f);
    }

    // 18. Dry Parchment Unroll / Scroll Rustle
    {
        auto& b = bank[int(SfxId::Parchment)].samples;
        int len = int(sr * 0.38f);
        b.assign(len, 0.0f);
        LocalRng r(212); SVF paper;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::sin(t / 0.38f * float(PI_D));
            paper.step(r.next(), 2900.0f + std::sin(t * 25.0f) * 800.0f, 0.55f, sr);
            b[i] = paper.band * env;
        }
        normalize(b, 0.60f);
    }

    // 19. Crisp Carved Stone / Wood UI Click (tactile medieval mechanical click!)
    {
        auto& b = bank[int(SfxId::UiClick)].samples;
        int len = int(sr * 0.055f);
        b.assign(len, 0.0f);
        LocalRng r(213); SVF f;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            f.step(r.next(), 1800.0f, 0.6f, sr);
            float clk = std::sin(2.0 * PI_D * (620.0 - t * 4200.0) * t) * std::exp(-t * 130.0f);
            b[i] = clk * 0.75f + f.band * std::exp(-t * 110.0f) * 0.5f;
        }
        normalize(b, 0.52f);
    }

    // 20. Royal Wax Seal Stamp & Parchment Save Sound
    {
        auto& b = bank[int(SfxId::SaveSeal)].samples;
        int len = int(sr * 0.42f);
        b.assign(len, 0.0f);
        LocalRng r(214); SVF f;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            f.step(r.next(), 2400.0f, 0.6f, sr);
            float rustle = (t < 0.22f) ? f.band * std::sin(t / 0.22f * float(PI_D)) * 0.55f : 0.0f;
            float stamp = (t >= 0.18f) ? float(std::sin(2.0 * PI_D * 140.0 * (t - 0.18f)) * std::exp(-(t - 0.18f) * 42.0f) * 0.9 +
                          std::sin(2.0 * PI_D * 1120.0 * (t - 0.18f)) * std::exp(-(t - 0.18f) * 32.0f) * 0.35) : 0.0f;
            b[i] = rustle + stamp;
        }
        normalize(b, 0.68f);
    }

    // 21. Realistic Pig Oink / Snort Grunt (East Livestock Pen!)
    {
        auto& b = bank[int(SfxId::Pig)].samples;
        int len = int(sr * 0.48f);
        b.assign(len, 0.0f);
        LocalRng r(301); SVF nasal;
        double ph = 0.0;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = 0.0f;
            if (t < 0.18f) env = std::sin(t / 0.18f * float(PI_D));
            else if (t > 0.23f && t < 0.44f) env = std::sin((t - 0.23f) / 0.21f * float(PI_D)) * 0.85f;
            float f0 = 130.0f + 70.0f * std::sin(t * 24.0f);
            ph += 2.0 * PI_D * f0 / sr;
            float raw = float(std::sin(ph) + 0.6 * std::sin(ph * 2.0) + 0.4 * std::sin(ph * 3.0)) + r.next() * 0.35f;
            nasal.step(raw, 420.0f + env * 320.0f, 0.42f, sr);
            b[i] = nasal.band * env;
        }
        normalize(b, 0.62f);
    }

    // 22. Realistic Sheep Bleat (vibrato nasal formant)
    {
        auto& b = bank[int(SfxId::Sheep)].samples;
        int len = int(sr * 0.72f);
        b.assign(len, 0.0f);
        LocalRng r(302); SVF f1, f2;
        double ph = 0.0;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::min(1.0f, t / 0.06f) * std::max(0.0f, 1.0f - std::max(0.0f, t - 0.48f) / 0.24f);
            float trem = 0.65f + 0.35f * std::sin(t * 58.0f);
            float freq = 340.0f - t * 65.0f + std::sin(t * 58.0f) * 26.0f;
            ph += 2.0 * PI_D * freq / sr;
            float saw = float(std::fmod(ph / (2.0 * PI_D), 1.0) * 2.0 - 1.0) + r.next() * 0.12f;
            f1.step(saw, 980.0f, 0.35f, sr);
            f2.step(saw, 1950.0f, 0.45f, sr);
            b[i] = (f1.band * 0.7f + f2.band * 0.45f) * env * trem;
        }
        normalize(b, 0.58f);
    }

    // 23. Realistic Cow Moo (deep warm resonant bellow)
    {
        auto& b = bank[int(SfxId::Cow)].samples;
        int len = int(sr * 1.25f);
        b.assign(len, 0.0f);
        LocalRng r(303); SVF f1, f2;
        double ph = 0.0;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::min(1.0f, t / 0.16f) * std::max(0.0f, 1.0f - std::max(0.0f, t - 0.85f) / 0.40f);
            float freq = 108.0f + 22.0f * std::sin(t * 2.6f) - t * 14.0f;
            ph += 2.0 * PI_D * freq / sr;
            float buzz = float(std::sin(ph) * 0.6 + std::sin(ph * 2.0) * 0.48 + std::sin(ph * 3.0) * 0.34 + std::sin(ph * 4.0) * 0.2);
            f1.step(buzz, 320.0f + env * 140.0f, 0.4f, sr);
            f2.step(buzz + r.next() * 0.06f, 780.0f, 0.5f, sr);
            b[i] = (f1.band * 0.85f + f2.band * 0.4f) * env;
        }
        normalize(b, 0.60f);
    }

    // 24. Scythe Wheat Harvest Swish (crisp steel sweep + dry stalk rustle)
    {
        auto& b = bank[int(SfxId::Harvest)].samples;
        int len = int(sr * 0.38f);
        b.assign(len, 0.0f);
        LocalRng r(304); SVF swish;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::sin(t / 0.38f * float(PI_D));
            swish.step(r.next(), 1600.0f + t * 4800.0f, 0.45f, sr);
            b[i] = swish.band * env;
        }
        normalize(b, 0.56f);
    }

    // 25. Kitchen Hearth Cooking Sizzle (roasting meat & sputtering fat!)
    {
        auto& b = bank[int(SfxId::CookSizzle)].samples;
        int len = int(sr * 0.85f);
        b.assign(len, 0.0f);
        LocalRng r(305); SVF hi;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::min(1.0f, t / 0.12f) * std::min(1.0f, (0.85f - t) / 0.25f);
            float pop = (r.next01() > 0.96f) ? r.next() * 2.4f : r.next() * 0.65f;
            hi.step(pop, 5200.0f, 0.6f, sr);
            b[i] = hi.band * env;
        }
        normalize(b, 0.54f);
    }

    // 26. Brawl / Fistfight Heavy Impact & Scuffle
    {
        auto& b = bank[int(SfxId::Brawl)].samples;
        int len = int(sr * 0.32f);
        b.assign(len, 0.0f);
        LocalRng r(306); SVF meat;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            meat.step(r.next(), 420.0f, 0.6f, sr);
            float thud = float(std::sin(2.0 * PI_D * (115.0 - t * 280.0) * t)) * std::exp(-t * 36.0f);
            float slap = meat.band * std::exp(-t * 50.0f) * 0.9f;
            b[i] = thud + slap;
        }
        normalize(b, 0.80f);
    }

    // 27. Warm Praise / Loyal Cheer Murmur
    {
        auto& b = bank[int(SfxId::Cheer)].samples;
        int len = int(sr * 0.85f);
        b.assign(len, 0.0f);
        LocalRng r(307); SVF v1, v2;
        double p1 = 0, p2 = 0, p3 = 0;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::sin(t / 0.85f * float(PI_D));
            p1 += 2.0 * PI_D * (155.0 + t * 25.0) / sr;
            p2 += 2.0 * PI_D * (215.0 + t * 30.0) / sr;
            p3 += 2.0 * PI_D * (285.0 + t * 18.0) / sr;
            float vox = float(std::sin(p1) + std::sin(p2) * 0.8 + std::sin(p3) * 0.6) + r.next() * 0.35f;
            v1.step(vox, 650.0f, 0.45f, sr);
            v2.step(vox, 1350.0f, 0.55f, sr);
            b[i] = (v1.band * 0.7f + v2.band * 0.4f) * env;
        }
        normalize(b, 0.62f);
    }

    // 28. Harsh Scold / Table Slam
    {
        auto& b = bank[int(SfxId::Scold)].samples;
        int len = int(sr * 0.36f);
        b.assign(len, 0.0f);
        LocalRng r(308); SVF slam;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            slam.step(r.next(), 240.0f, 0.5f, sr);
            float boom = float(std::sin(2.0 * PI_D * (95.0 - t * 140.0) * t)) * std::exp(-t * 22.0f);
            b[i] = boom * 0.9f + slam.low * std::exp(-t * 28.0f) * 0.8f;
        }
        normalize(b, 0.78f);
    }

    // 29. Steel Longsword Unsheathe (metallic scrape + rising singing steel ring!)
    {
        auto& b = bank[int(SfxId::SwordDraw)].samples;
        int len = int(sr * 0.62f);
        b.assign(len, 0.0f);
        LocalRng r(309); SVF scrape;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::min(1.0f, t / 0.04f) * std::exp(-std::max(0.0f, t - 0.14f) * 7.0f);
            scrape.step(r.next(), 2400.0f + t * 5200.0f, 0.25f, sr);
            float ring = float(std::sin(2.0 * PI_D * (2150.0 + t * 420.0) * t) * 0.55 +
                               std::sin(2.0 * PI_D * (3980.0 + t * 650.0) * t) * 0.38 +
                               std::sin(2.0 * PI_D * 6120.0 * t) * 0.22);
            b[i] = (scrape.band * 0.75f + ring * 0.65f) * env;
        }
        normalize(b, 0.82f);
    }

    // 30. Sword Slash & Lethal Cleave
    {
        auto& b = bank[int(SfxId::SwordSlash)].samples;
        int len = int(sr * 0.42f);
        b.assign(len, 0.0f);
        LocalRng r(310); SVF air, meat;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            air.step(r.next(), 1800.0f - t * 2800.0f, 0.5f, sr);
            float whoosh = (t < 0.16f) ? air.band * std::sin(t / 0.16f * float(PI_D)) * 0.8f : 0.0f;
            float hit = 0.0f;
            if (t >= 0.12f) {
                float dt = t - 0.12f;
                meat.step(r.next(), 480.0f, 0.6f, sr);
                float steel = float(std::sin(2.0 * PI_D * 2840.0 * dt) * 0.4 + std::sin(2.0 * PI_D * 4410.0 * dt) * 0.25) * std::exp(-dt * 26.0f);
                hit = meat.low * std::exp(-dt * 30.0f) * 1.4f + meat.band * std::exp(-dt * 42.0f) * 0.8f + steel;
            }
            b[i] = whoosh + hit;
        }
        normalize(b, 0.85f);
    }

    // 31. Guttural Medieval Death Cry & Ground Collapse
    {
        auto& b = bank[int(SfxId::DeathCry)].samples;
        int len = int(sr * 0.78f);
        b.assign(len, 0.0f);
        LocalRng r(311); SVF vox, fall;
        double ph = 0.0;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float f0 = 168.0f - t * 95.0f;
            ph += 2.0 * PI_D * std::max(55.0f, f0) / sr;
            float vEnv = std::min(1.0f, t / 0.04f) * std::exp(-t * 3.8f);
            vox.step(float(std::sin(ph) + 0.6 * std::sin(ph * 2.0)) + r.next() * 0.35f, 520.0f - t * 240.0f, 0.45f, sr);
            float thud = 0.0f;
            if (t > 0.44f) {
                float dt = t - 0.44f;
                fall.step(r.next(), 160.0f, 0.7f, sr);
                thud = fall.low * std::exp(-dt * 24.0f) * 1.3f;
            }
            b[i] = vox.band * vEnv + thud;
        }
        normalize(b, 0.76f);
    }

    // 32. Woodcutter Axe Chop Into Solid Oak
    {
        auto& b = bank[int(SfxId::AxeChop)].samples;
        int len = int(sr * 0.24f);
        b.assign(len, 0.0f);
        LocalRng r(312); SVF wood;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            wood.step(r.next(), 820.0f, 0.55f, sr);
            float bite = float(std::sin(2.0 * PI_D * (175.0 - t * 420.0) * t)) * std::exp(-t * 48.0f);
            float split = wood.band * std::exp(-t * 38.0f) * 0.9f;
            b[i] = bite + split;
        }
        normalize(b, 0.74f);
    }

    // 33. Timber Tree Crack & Forest Fall Crash
    {
        auto& b = bank[int(SfxId::TreeFall)].samples;
        int len = int(sr * 1.35f);
        b.assign(len, 0.0f);
        LocalRng r(313); SVF crack, crash;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float s = 0.0f;
            if (t < 0.65f) {
                float snap = (r.next01() > 0.92f) ? r.next() * 2.2f : r.next() * 0.3f;
                crack.step(snap, 1100.0f + t * 800.0f, 0.45f, sr);
                s += crack.band * std::sin(t / 0.65f * float(PI_D)) * 0.7f;
            }
            if (t >= 0.58f) {
                float dt = t - 0.58f;
                crash.step(r.next(), 240.0f + std::exp(-dt * 6.0f) * 900.0f, 0.65f, sr);
                s += (crash.low * 1.3f + crash.band * 0.7f) * std::exp(-dt * 5.2f);
            }
            b[i] = s;
        }
        fadeOut(b, 2000);
        normalize(b, 0.78f);
    }

    // 34. Iron Miner Pickaxe Striking Ore Granite
    {
        auto& b = bank[int(SfxId::Pickaxe)].samples;
        int len = int(sr * 0.36f);
        b.assign(len, 0.0f);
        LocalRng r(314); SVF rock;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            rock.step(r.next(), 2200.0f, 0.6f, sr);
            float clink = float(std::sin(2.0 * PI_D * 1920.0 * t) * 0.7 + std::sin(2.0 * PI_D * 3480.0 * t) * 0.55 +
                                std::sin(2.0 * PI_D * 5110.0 * t) * 0.3) * std::exp(-t * 16.0f);
            float rubble = (t > 0.06f) ? rock.band * std::exp(-(t - 0.06f) * 14.0f) * 0.45f : 0.0f;
            b[i] = clink + rubble;
        }
        normalize(b, 0.74f);
    }

    // 35. Stoking Fire With Wood & Coal (crackling ignition flare!)
    {
        auto& b = bank[int(SfxId::FireStoke)].samples;
        int len = int(sr * 0.68f);
        b.assign(len, 0.0f);
        LocalRng r(315); SVF flame;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::sin(std::min(1.0f, t / 0.14f) * 1.57f) * std::exp(-t * 3.6f);
            float pop = (r.next01() > 0.94f) ? r.next() * 2.5f : r.next();
            flame.step(pop, 480.0f + env * 1400.0f, 0.6f, sr);
            b[i] = (flame.low * 0.7f + flame.band * 0.85f) * env;
        }
        normalize(b, 0.68f);
    }

    // 36. Stabled Horse Whinny / Snort
    {
        auto& b = bank[int(SfxId::HorseWhinny)].samples;
        int len = int(sr * 0.92f);
        b.assign(len, 0.0f);
        LocalRng r(316); SVF f1, f2;
        double ph = 0.0;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::min(1.0f, t / 0.07f) * std::max(0.0f, 1.0f - std::max(0.0f, t - 0.55f) / 0.37f);
            float freq = 580.0f - t * 240.0f + std::sin(t * 48.0f) * 45.0f;
            ph += 2.0 * PI_D * std::max(180.0f, freq) / sr;
            float raw = float(std::sin(ph) + 0.55 * std::sin(ph * 2.0) + 0.35 * std::sin(ph * 3.0)) + r.next() * 0.18f;
            f1.step(raw, 1100.0f, 0.4f, sr);
            f2.step(raw, 2200.0f, 0.5f, sr);
            b[i] = (f1.band * 0.75f + f2.band * 0.45f) * env;
        }
        normalize(b, 0.60f);
    }

    // 37. Distant Timber Wolf Howl
    {
        auto& b = bank[int(SfxId::WolfHowl)].samples;
        int len = int(sr * 1.95f);
        b.assign(len, 0.0f);
        LocalRng r(317); SVF v;
        double ph = 0.0;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::min(1.0f, t / 0.32f) * std::max(0.0f, 1.0f - std::max(0.0f, t - 1.25f) / 0.70f);
            float freq = (t < 0.45f) ? (290.0f + t * 440.0f) : (488.0f - (t - 0.45f) * 95.0f + std::sin(t * 14.0f) * 10.0f);
            ph += 2.0 * PI_D * freq / sr;
            float raw = float(std::sin(ph) * 0.7 + std::sin(ph * 2.0) * 0.35 + std::sin(ph * 3.0) * 0.15) + r.next() * 0.04f;
            v.step(raw, freq * 1.8f, 0.35f, sr);
            b[i] = v.band * env;
        }
        fadeOut(b, 3000);
        normalize(b, 0.62f);
    }

    // 38. Rolling Medieval Storm Thunderclap
    {
        auto& b = bank[int(SfxId::Thunder)].samples;
        int len = int(sr * 2.4f);
        b.assign(len, 0.0f);
        LocalRng r(318); SVF rum;
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float env = std::min(1.0f, t / 0.08f) * std::exp(-t * 1.45f) * (0.7f + 0.3f * std::sin(t * 11.0f));
            rum.step(r.next(), 95.0f + std::exp(-t * 4.5f) * 320.0f, 0.7f, sr);
            b[i] = rum.low * env;
        }
        fadeOut(b, 4000);
        normalize(b, 0.80f);
    }

    // 39. Spontaneous Celebration Lute Chord + Joyful Cheer
    {
        auto& b = bank[int(SfxId::Celebrate)].samples;
        int len = int(sr * 1.15f);
        b.assign(len, 0.0f);
        const float chord[4] = {293.66f, 369.99f, 440.0f, 587.33f}; // D major medieval lute strum!
        for (int i = 0; i < len; ++i) {
            float t = i / sr;
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) {
                float dt = t - k * 0.055f;
                if (dt < 0.0f) continue;
                s += float(std::sin(2.0 * PI_D * chord[k] * dt) * 0.6 + std::sin(4.0 * PI_D * chord[k] * dt) * 0.3) * std::exp(-dt * 3.8f);
            }
            b[i] = s;
        }
        fadeOut(b, 2000);
        normalize(b, 0.68f);
    }
}
