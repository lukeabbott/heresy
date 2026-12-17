#pragma once
// Tiny software mixer on top of SDL3 audio streams, plus procedurally
// synthesized sound effects (no sound files needed).
#include <SDL3/SDL.h>
#include <algorithm>
#include <vector>
#include <cmath>
#include <cstdint>

struct Sound { std::vector<float> s; };

class Audio {
public:
    static constexpr int RATE = 44100;
    bool init() {
        SDL_AudioSpec spec;
        spec.format = SDL_AUDIO_F32;
        spec.channels = 2;
        spec.freq = RATE;
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Audio::callback, this);
        if (!stream) { SDL_Log("Audio disabled: %s", SDL_GetError()); return false; }
        SDL_ResumeAudioStreamDevice(stream);
        return true;
    }
    void shutdown() { if (stream) SDL_DestroyAudioStream(stream); stream = nullptr; }
    // Returns a voice handle (for loop/stop/gain) or -1 when the mixer is full/off.
    // initGain is the gain the voice starts at (and its initial target), so a
    // muted bed can start silent instead of blasting then ramping down.
    int play(const Sound& snd, float vol, float pan = 0, bool loop = false, float initGain = 1.0f) {
        if (!stream || vol <= 0.001f) return -1;
        pan = pan < -1 ? -1 : (pan > 1 ? 1 : pan);
        float gl = vol * std::sqrt(0.5f * (1 - pan)), gr = vol * std::sqrt(0.5f * (1 + pan));
        SDL_LockAudioStream(stream);
        int id = -1;
        if (voices.size() < 48) {
            id = nextId++;
            voices.push_back(Voice{id, &snd, 0, gl, gr, loop, initGain, initGain});
        }
        SDL_UnlockAudioStream(stream);
        return id;
    }
    bool voiceAlive(int id) {
        if (id < 0 || !stream) return false;
        SDL_LockAudioStream(stream);
        bool alive = false;
        for (auto& v : voices) if (v.id == id) alive = true;
        SDL_UnlockAudioStream(stream);
        return alive;
    }
    void stopVoice(int id) {
        if (id < 0 || !stream) return;
        SDL_LockAudioStream(stream);
        voices.erase(std::remove_if(voices.begin(), voices.end(), [id](const Voice& v) { return v.id == id; }), voices.end());
        SDL_UnlockAudioStream(stream);
    }
    // Target gain (0..1) for a voice; the callback ramps toward it (crossfades).
    void setVoiceGain(int id, float g) {
        if (id < 0 || !stream) return;
        SDL_LockAudioStream(stream);
        for (auto& v : voices) if (v.id == id) v.tgain = g < 0 ? 0 : (g > 1 ? 1 : g);
        SDL_UnlockAudioStream(stream);
    }
    void stopAll() {
        if (!stream) return;
        SDL_LockAudioStream(stream);
        voices.clear();
        SDL_UnlockAudioStream(stream);
    }

private:
    struct Voice { int id; const Sound* s; size_t pos; float l, r; bool loop; float gain, tgain; };
    std::vector<Voice> voices;
    int nextId = 1;
    std::vector<float> buf;
    SDL_AudioStream* stream = nullptr;

    // SDL holds the stream lock while calling this.
    static void SDLCALL callback(void* ud, SDL_AudioStream* st, int additional, int) {
        Audio* a = (Audio*)ud;
        int frames = additional / (int)(sizeof(float) * 2);
        if (frames <= 0) return;
        a->buf.assign(frames * 2, 0.f);
        for (size_t i = 0; i < a->voices.size();) {
            Voice& v = a->voices[i];
            const auto& d = v.s->s;
            for (int f = 0; f < frames; f++) {
                if (v.pos >= d.size()) {
                    if (v.loop && !d.empty()) v.pos = 0; else break;
                }
                float x = d[v.pos++];
                v.gain += (v.tgain - v.gain) * (1.0f / (0.6f * Audio::RATE));  // ~0.6 s crossfade ramp
                a->buf[f * 2] += x * v.l * v.gain;
                a->buf[f * 2 + 1] += x * v.r * v.gain;
            }
            if (v.pos >= d.size() && !v.loop) { a->voices[i] = a->voices.back(); a->voices.pop_back(); }
            else i++;
        }
        for (auto& x : a->buf) x = std::tanh(x);
        SDL_PutAudioStreamData(st, a->buf.data(), frames * (int)sizeof(float) * 2);
    }
};

namespace sfx {
constexpr float TAU = 6.2831853f;
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s & 0xFFFFFF) / 8388607.5f - 1.0f; }
};
inline int N(float sec) { return (int)(sec * Audio::RATE); }

inline Sound spark() {
    Sound o; int n = N(0.22f); Rng r(1); float ph = 0, lp = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / Audio::RATE, u = (float)i / n;
        float f = 2200 * (1 - u * 0.75f) + 300 * std::sin(t * 90);
        ph += f / Audio::RATE;
        float sq = std::fmod(ph, 1.0f) < 0.5f ? 1.f : -1.f;
        lp += (r.next() - lp) * 0.5f;
        o.s.push_back((sq * 0.18f + lp * 0.35f) * std::exp(-u * 5) * std::min(1.f, t * 400));
    }
    return o;
}
inline Sound holyBolt() {
    Sound o; int n = N(0.3f); Rng r(41); float p1 = 0, p2 = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / Audio::RATE, u = (float)i / n;
        float f1 = 1300 - 450 * u;
        p1 += f1 / Audio::RATE;
        p2 += f1 * 1.5f / Audio::RATE;
        float v = (std::sin(TAU * p1) * 0.22f + std::sin(TAU * p2) * 0.1f) * std::exp(-u * 5) + r.next() * 0.07f * std::exp(-u * 14);
        o.s.push_back(v * std::min(1.f, t * 500));
    }
    return o;
}
inline Sound bell(float dur, float f0) {
    Sound o; int n = N(dur);
    const float partials[4] = {1.0f, 2.01f, 2.76f, 4.07f}, amps[4] = {0.3f, 0.15f, 0.1f, 0.05f};
    for (int i = 0; i < n; i++) {
        float t = (float)i / Audio::RATE, v = 0;
        for (int k = 0; k < 4; k++) v += std::sin(TAU * f0 * partials[k] * t) * amps[k] * std::exp(-t * (2.5f + k * 1.5f));
        o.s.push_back(v * std::min(1.f, t * 300));
    }
    return o;
}
inline Sound sparkHit() {
    Sound o; int n = N(0.25f); Rng r(2); float lp = 0;
    for (int i = 0; i < n; i++) {
        float u = (float)i / n;
        lp += (r.next() - lp) * (0.6f - 0.5f * u);
        float crack = (r.next() > 0.96f) ? r.next() : 0;
        o.s.push_back((lp * 0.6f + crack * 0.3f) * std::exp(-u * 7));
    }
    return o;
}
inline Sound heal() {
    Sound o; int n = N(1.1f);
    const float notes[5] = {392.0f, 523.25f, 659.25f, 783.99f, 1046.5f};
    for (int i = 0; i < n; i++) {
        float t = (float)i / Audio::RATE, u = (float)i / n, v = 0;
        for (int k = 0; k < 5; k++) {
            float st = k * 0.09f;
            if (t < st) continue;
            float lt = t - st;
            float env = std::min(1.f, lt * 60) * std::exp(-lt * 2.8f);
            v += std::sin(TAU * notes[k] * lt) * env * 0.16f;
            v += std::sin(TAU * notes[k] * 2.003f * lt) * env * 0.05f * (1 + std::sin(t * 30));
        }
        o.s.push_back(v * (1 - u * 0.3f));
    }
    return o;
}
inline Sound screech(float dur, float base, uint32_t seed) {
    Sound o; int n = N(dur); Rng r(seed); float ph = 0, lp = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / Audio::RATE, u = (float)i / n;
        float f = base + base * 0.6f * std::sin(TAU * 31 * t) - base * 0.4f * u + 120 * std::sin(TAU * 7 * t);
        ph += f / Audio::RATE;
        float saw = 2 * std::fmod(ph, 1.0f) - 1;
        lp += (r.next() - lp) * 0.3f;
        float env = std::min(1.f, t * 30) * std::pow(1 - u, 1.5f);
        o.s.push_back((saw * 0.22f + lp * 0.25f) * env);
    }
    return o;
}
inline Sound crumble() {
    Sound o; int n = N(1.0f); Rng r(5); float lp = 0, lp2 = 0;
    for (int i = 0; i < n; i++) {
        float u = (float)i / n;
        lp += (r.next() - lp) * 0.15f;
        lp2 += (lp - lp2) * 0.3f;
        float crack = (r.next() > 0.985f - u * 0.02f) ? r.next() * 0.8f : 0;
        o.s.push_back((lp2 * 1.4f + crack * 0.4f) * std::exp(-u * 3.5f) * std::min(1.f, u * 50));
    }
    return o;
}
inline Sound thud(float dur, float f0, float f1, float noise, uint32_t seed) {
    Sound o; int n = N(dur); Rng r(seed); float ph = 0, lp = 0;
    for (int i = 0; i < n; i++) {
        float u = (float)i / n;
        float f = f0 + (f1 - f0) * u;
        ph += f / Audio::RATE;
        lp += (r.next() - lp) * 0.2f;
        o.s.push_back((std::sin(TAU * ph) * 0.6f + lp * noise) * std::exp(-u * 6));
    }
    return o;
}
inline Sound whoosh(float dur, uint32_t seed) {
    Sound o; int n = N(dur); Rng r(seed); float lp = 0, bp = 0;
    for (int i = 0; i < n; i++) {
        float u = (float)i / n;
        float a = 0.05f + 0.4f * u;
        lp += (r.next() - lp) * a;
        bp += (lp - bp) * 0.5f;
        o.s.push_back((lp - bp) * 2.5f * std::sin(3.14159f * u));
    }
    return o;
}
inline Sound rumble() {
    Sound o; int n = N(3.6f); Rng r(9); float b = 0, lp = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / Audio::RATE, u = (float)i / n;
        b = (b + r.next() * 0.02f) * 0.995f;
        lp += (b - lp) * 0.05f;
        float env = std::min(1.f, u * 8) * std::min(1.f, (1 - u) * 5);
        float grind = std::sin(TAU * 38 * t) * 0.25f * (0.6f + 0.4f * std::sin(TAU * 3 * t));
        o.s.push_back((lp * 9 + grind) * env * 0.8f);
    }
    return o;
}
inline Sound fizzle() {
    Sound o; int n = N(0.35f); float ph = 0;
    for (int i = 0; i < n; i++) {
        float u = (float)i / n;
        ph += (220 - 140 * u) / Audio::RATE;
        float sq = std::fmod(ph, 1.0f) < 0.3f ? 1.f : -1.f;
        o.s.push_back(sq * 0.12f * (1 - u));
    }
    return o;
}
inline Sound victory() {
    Sound o; int n = N(2.6f);
    const float seq[6] = {392.0f, 493.88f, 587.33f, 783.99f, 987.77f, 1174.66f};
    for (int i = 0; i < n; i++) {
        float t = (float)i / Audio::RATE, v = 0;
        for (int k = 0; k < 6; k++) {
            float st = k * 0.14f;
            if (t < st) continue;
            float lt = t - st;
            float env = std::min(1.f, lt * 40) * std::exp(-lt * 1.3f);
            v += (std::sin(TAU * seq[k] * lt) + 0.3f * std::sin(TAU * seq[k] * 3 * lt)) * env * 0.11f;
        }
        o.s.push_back(v);
    }
    return o;
}
// Looping forest ambience: wind + soft drone + sparse bird chirps.
inline Sound ambience() {
    Sound o; float dur = 12.0f; int n = N(dur); Rng r(21); float b = 0, lp = 0;
    o.s.resize(n);
    for (int i = 0; i < n; i++) {
        float t = (float)i / Audio::RATE;
        b = (b + r.next() * 0.02f) * 0.997f;
        lp += (b - lp) * 0.08f;
        float swell = 0.6f + 0.4f * std::sin(TAU * t / dur * 2);
        float drone = std::sin(TAU * 55 * t) * 0.03f + std::sin(TAU * 82.5f * t) * 0.02f;
        o.s[i] = lp * 5 * swell + drone;
    }
    for (int c = 0; c < 7; c++) {
        float st = 0.8f + c * 1.6f + (r.next() + 1) * 0.4f;
        float f0 = 2400 + (r.next() + 1) * 900;
        for (int k = 0; k < 3; k++) {
            int s0 = N(st + k * 0.12f), len = N(0.07f);
            float ph = 0;
            for (int j = 0; j < len && s0 + j < n; j++) {
                float u = (float)j / len;
                ph += (f0 + 900 * u) / Audio::RATE;
                o.s[s0 + j] += std::sin(TAU * ph) * std::sin(3.14159f * u) * 0.035f;
            }
        }
    }
    return o;
}
// Looping indoor chapel pad: a slow D-minor stack. Every partial frequency is
// quantized to a whole number of cycles in the loop, so the loop is seamless.
inline Sound chapelPad() {
    Sound o; float dur = 16.0f; int n = N(dur);
    o.s.resize(n);
    const float chord[6] = {73.42f, 110.0f, 146.83f, 174.61f, 220.0f, 293.66f};
    const float amps[6] = {0.30f, 0.20f, 0.26f, 0.14f, 0.18f, 0.08f};
    for (int k = 0; k < 6; k++) {
        float f = std::round(chord[k] * dur) / dur;
        float swellCycles = (float)(k % 3) + 1.0f;  // 1..3 whole swells per loop
        float ph = (float)k * 1.7f;
        for (int i = 0; i < n; i++) {
            float t = (float)i / Audio::RATE;
            float swell = 0.65f + 0.35f * std::sin(TAU * swellCycles * t / dur + ph);
            o.s[i] += std::sin(TAU * f * t + ph) * amps[k] * swell;
            float f2 = std::round(f * 2.0f * dur) / dur;
            o.s[i] += std::sin(TAU * f2 * t + ph) * amps[k] * 0.18f * swell;
        }
    }
    return o;
}
} // namespace sfx
