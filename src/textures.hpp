#pragma once
// Procedural texture + sprite generation. Everything in the game is generated
// at startup, so there are no asset files to ship.
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <utility>

namespace gen {

inline uint32_t hash3(int x, int y, int s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float rnd(int x, int y, int s) { return (hash3(x, y, s) & 0xFFFFFF) / 16777215.0f; }
inline int wrapi(int a, int p) { return ((a % p) + p) % p; }
inline float c01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline float lerpf_(float a, float b, float t) { return a + (b - a) * t; }

inline float vnoise(float x, float y, int px, int py, int s) {
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    float fx = x - x0, fy = y - y0;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    int xa = wrapi(x0, px), xb = wrapi(x0 + 1, px), ya = wrapi(y0, py), yb = wrapi(y0 + 1, py);
    float a = rnd(xa, ya, s), b = rnd(xb, ya, s), c = rnd(xa, yb, s), d = rnd(xb, yb, s);
    float top = a + (b - a) * fx, bot = c + (d - c) * fx;
    return top + (bot - top) * fy;
}
// Tileable fractal noise; u,v in [0,1).
inline float fbm(float u, float v, int px, int py, int s, int oct = 4) {
    float sum = 0, amp = 0.5f, nrm = 0;
    int fx = px, fy = py;
    for (int o = 0; o < oct; o++) {
        sum += amp * vnoise(u * fx, v * fy, fx, fy, s + o * 31);
        nrm += amp;
        amp *= 0.5f;
        fx *= 2;
        fy *= 2;
    }
    return sum / nrm;
}

// RGBA + emissive, float.
struct Img {
    int w, h;
    std::vector<float> c;
    Img(int W = 64, int H = 64) : w(W), h(H), c(W * H * 5, 0.f) {}
    float* p(int x, int y) { return &c[(y * w + x) * 5]; }
    void set(int x, int y, float r, float g, float b, float e = 0, float a = 1) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        float* q = p(x, y);
        q[0] = c01(r); q[1] = c01(g); q[2] = c01(b); q[3] = a; q[4] = c01(e);
    }
    bool opaque(int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h) return false;
        return p(x, y)[3] > 0.5f;
    }
    void append(std::vector<uint8_t>& alb, std::vector<uint8_t>& em) const {
        for (int i = 0; i < w * h; i++) {
            const float* q = &c[i * 5];
            alb.push_back((uint8_t)(q[0] * 255)); alb.push_back((uint8_t)(q[1] * 255));
            alb.push_back((uint8_t)(q[2] * 255)); alb.push_back((uint8_t)(q[3] * 255));
            uint8_t e = (uint8_t)(q[4] * 255);
            em.push_back(e); em.push_back(e); em.push_back(e); em.push_back(255);
        }
    }
};

// ---------------------------------------------------------------- surfaces
inline void addVines(Img& im, int seed, int count) {
    const int W = im.w, Hh = im.h;
    for (int k = 0; k < count; k++) {
        float vx0 = rnd(k, 1, seed) * W;
        int cycles = 1 + (int)(rnd(k, 2, seed) * 2);
        float amp = 2 + rnd(k, 3, seed) * 3;
        for (int y = 0; y < Hh; y++) {
            float vx = vx0 + std::sin(y / (float)Hh * 6.2831853f * cycles + k) * amp;
            for (int dx = 0; dx < 2; dx++) {
                int x = wrapi((int)vx + dx, W);
                float s = 0.7f + 0.3f * rnd(x, y, seed + 9);
                im.set(x, y, 0.10f * s, 0.30f * s, 0.08f * s);
            }
            if (rnd(k, y, seed + 4) > 0.78f) {
                int side = rnd(k, y, seed + 5) > 0.5f ? 1 : -2;
                for (int ly = 0; ly < 3; ly++)
                    for (int lx = 0; lx < 3; lx++) {
                        if (lx == 2 && ly != 1) continue;
                        int x = wrapi((int)vx + side * (lx + 1), W), yy = wrapi(y + ly - 1, Hh);
                        float s = 0.8f + 0.4f * rnd(x, yy, seed + 6);
                        im.set(x, yy, 0.18f * s, 0.48f * s, 0.12f * s);
                    }
            }
        }
    }
}

inline Img stoneBricks(int seed, float moss, int vines) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            int row = y / 16;
            int off = (row % 2) * 16;
            int sx = (x + off) % 64;
            int bx = sx / 32;
            int lx = sx % 32, ly = y % 16;
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 8, 8, seed);
            float bv = rnd(bx + row * 7, row, seed) * 0.2f;
            float g = 0.30f + bv + n * 0.25f;
            if (lx < 3 || ly < 3) g *= 1.12f;
            if (lx > 28 || ly > 12) g *= 0.82f;
            float r = g * 0.95f, gg = g * 0.97f, b = g * 1.02f;
            bool mortar = lx < 1 || ly < 1 || lx == 31 || ly == 15;
            if (mortar) { r = 0.10f; gg = 0.11f; b = 0.09f; }
            float m = fbm(u, v, 4, 4, seed + 50);
            float mt = 1.0f - moss;
            if (m > mt || (mortar && m > mt - 0.12f)) {
                float k = c01((m - mt + (mortar ? 0.12f : 0)) * 6);
                float s = 0.6f + 0.7f * rnd(x, y, seed + 2);
                r = lerpf_(r, 0.16f * s, k);
                gg = lerpf_(gg, 0.34f * s, k);
                b = lerpf_(b, 0.10f * s, k);
            }
            im.set(x, y, r, gg, b);
        }
    if (vines) addVines(im, seed + 100, vines);
    return im;
}

inline Img grass(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 8, 8, seed);
            float d = fbm(u, v, 4, 4, seed + 7);
            float s = 0.6f + 0.6f * n;
            float r = 0.17f * s, g = 0.36f * s, b = 0.10f * s;
            float bl = rnd(x, y, seed + 1);
            if (bl > 0.86f) { r = 0.30f; g = 0.55f; b = 0.18f; }
            else if (bl < 0.08f) { r *= 0.5f; g *= 0.6f; b *= 0.5f; }
            if (d < 0.36f) {
                float k = c01((0.36f - d) * 12);
                float e = 0.7f + 0.5f * rnd(x, y, seed + 3);
                r = lerpf_(r, 0.30f * e, k); g = lerpf_(g, 0.22f * e, k); b = lerpf_(b, 0.13f * e, k);
            }
            if (rnd(x, y, seed + 11) > 0.997f) { r = 0.9f; g = 0.85f; b = 0.4f; } // tiny flowers
            im.set(x, y, r, g, b);
        }
    return im;
}

inline Img flagstone(int seed, float moss) {
    Img im;
    const int N = 9;
    float px[N], py[N];
    for (int i = 0; i < N; i++) { px[i] = rnd(i, 0, seed) * 64; py[i] = rnd(i, 1, seed) * 64; }
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float f1 = 1e9f, f2 = 1e9f;
            int id = 0;
            for (int i = 0; i < N; i++)
                for (int oy = -1; oy <= 1; oy++)
                    for (int ox = -1; ox <= 1; ox++) {
                        float dx = x + 0.5f - (px[i] + ox * 64), dy = y + 0.5f - (py[i] + oy * 64);
                        float d = std::sqrt(dx * dx + dy * dy);
                        if (d < f1) { f2 = f1; f1 = d; id = i; }
                        else if (d < f2) f2 = d;
                    }
            float edge = f2 - f1;
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 8, 8, seed + 5);
            float tone = 0.26f + 0.14f * rnd(id, 9, seed) + 0.2f * n;
            float r = tone, g = tone * 0.98f, b = tone * 0.92f;
            if (edge < 4) { float k = 1.0f - 0.25f * (4 - edge) / 4; r *= k; g *= k; b *= k; }
            if (edge < 1.8f) {
                float m = fbm(u, v, 4, 4, seed + 70);
                if (m > 1.0f - moss - 0.3f) { float s = 0.6f + 0.6f * rnd(x, y, seed); r = 0.12f * s; g = 0.30f * s; b = 0.08f * s; }
                else { r = 0.08f; g = 0.08f; b = 0.07f; }
            } else {
                float m = fbm(u, v, 4, 4, seed + 71);
                if (m > 1.0f - moss * 0.6f) {
                    float s = 0.6f + 0.6f * rnd(x, y, seed + 1);
                    float k = c01((m - (1.0f - moss * 0.6f)) * 8);
                    r = lerpf_(r, 0.15f * s, k); g = lerpf_(g, 0.32f * s, k); b = lerpf_(b, 0.10f * s, k);
                }
            }
            im.set(x, y, r, g, b);
        }
    return im;
}

inline Img roots(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 8, 8, seed);
            float s = 0.6f + 0.6f * n;
            float r = 0.17f * s, g = 0.12f * s, b = 0.07f * s, e = 0;
            float r1 = fbm(u, v, 4, 4, seed + 3), r2 = fbm(u, v, 3, 3, seed + 13);
            if (std::fabs(r1 - 0.5f) < 0.025f) { r = 0.42f; g = 0.30f; b = 0.18f; }
            else if (std::fabs(r1 - 0.5f) < 0.04f) { r = 0.28f; g = 0.19f; b = 0.11f; }
            if (std::fabs(r2 - 0.5f) < 0.018f) { r = 0.36f; g = 0.26f; b = 0.15f; }
            if (rnd(x, y, seed + 21) > 0.996f) { r = 0.4f; g = 0.95f; b = 0.9f; e = 0.9f; } // glow moss
            im.set(x, y, r, g, b, e);
        }
    return im;
}

inline Img bark(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 8, 2, seed);
            float n2 = fbm(u, v, 16, 4, seed + 5);
            float s = 0.55f + 0.7f * n2;
            float r = 0.30f * s, g = 0.20f * s, b = 0.12f * s;
            float groove = std::fmod(u * 8 + n * 1.6f, 1.0f);
            if (groove < 0.18f) { r *= 0.45f; g *= 0.45f; b *= 0.45f; }
            float m = fbm(u, v, 4, 4, seed + 40);
            if (m > 0.62f) { float k = c01((m - 0.62f) * 8); r = lerpf_(r, 0.16f, k); g = lerpf_(g, 0.32f, k); b = lerpf_(b, 0.10f, k); }
            im.set(x, y, r, g, b);
        }
    return im;
}

inline Img water(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 4, 4, seed);
            float w = std::sin((v + n * 0.35f) * 6.2831853f * 4);
            float r = 0.06f + 0.04f * w, g = 0.22f + 0.06f * w, b = 0.26f + 0.07f * w;
            if (w > 0.92f) { r += 0.15f; g += 0.2f; b += 0.2f; }
            im.set(x, y, r, g, b, 0.08f);
        }
    return im;
}

inline Img planks(int seed, bool rune, bool runeLit) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            int plank = x / 16;
            float n = fbm(u, v, 16, 2, seed + plank);
            float s = 0.55f + 0.6f * n + 0.15f * rnd(plank, 0, seed);
            float r = 0.36f * s, g = 0.23f * s, b = 0.12f * s, e = 0;
            if (x % 16 == 0) { r = 0.08f; g = 0.05f; b = 0.03f; }
            bool band = (y >= 7 && y <= 11) || (y >= 52 && y <= 56);
            if (band) {
                float t = 0.25f + 0.1f * rnd(x, y, seed);
                r = t; g = t; b = t * 1.05f;
                if (y == 7 || y == 52) { r *= 1.4f; g *= 1.4f; b *= 1.4f; }
                if ((x % 16 == 8) && (y == 9 || y == 54)) { r = 0.55f; g = 0.55f; b = 0.5f; }
            }
            if (rune) {
                float dx = x - 31.5f, dy = y - 31.5f;
                float d = std::sqrt(dx * dx + dy * dy);
                float ax = std::fabs(dx);
                // a tree-of-life glyph: trunk, up-reaching boughs, roots, inside a ring of dots
                bool ring = std::fabs(d - 14) < 1.2f && std::fabs(std::sin(std::atan2(dy, dx) * 8)) > 0.35f;
                bool mark = ring ||
                            (ax < 1.0f && dy > -9 && dy < 7) ||
                            (std::fabs(dy - (-ax * 1.2f - 2)) < 1.0f && ax < 6) ||
                            (std::fabs(dy - (-ax * 1.2f + 4)) < 1.0f && ax < 5) ||
                            (std::fabs(dy - (ax * 0.6f + 7)) < 1.0f && ax < 7 && dy > 6);
                if (mark) {
                    if (runeLit) { r = 0.35f; g = 1.0f; b = 0.45f; e = 1.0f; }
                    else { r = 0.10f; g = 0.16f; b = 0.10f; }
                }
            }
            im.set(x, y, r, g, b, e);
        }
    return im;
}

inline Img dirt(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 8, 8, seed);
            float s = 0.6f + 0.6f * n;
            float r = 0.27f * s, g = 0.19f * s, b = 0.12f * s;
            if (rnd(x / 3, y / 3, seed + 4) > 0.93f) { float t = 0.3f + 0.2f * rnd(x, y, seed); r = t; g = t * 0.95f; b = t * 0.85f; }
            float m = fbm(u, v, 4, 4, seed + 1);
            if (std::fabs(m - 0.5f) < 0.02f) { r = 0.38f; g = 0.27f; b = 0.16f; }
            im.set(x, y, r, g, b);
        }
    return im;
}

inline Img exitFloor(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 8, 8, seed);
            float t = 0.16f + 0.12f * n;
            float r = t, g = t, b = t * 1.1f, e = 0;
            float dx = x - 31.5f, dy = y - 31.5f, d = std::sqrt(dx * dx + dy * dy);
            float a = std::atan2(dy, dx);
            if (std::fabs(d - 26) < 1.2f || std::fabs(d - 18) < 0.9f ||
                (d < 18 && std::fabs(std::sin(a * 3)) < 0.06f) ||
                (d > 18 && d < 26 && std::fabs(std::sin(a * 12)) < 0.1f)) {
                r = 0.95f; g = 0.85f; b = 0.4f; e = 1.0f;
            }
            im.set(x, y, r, g, b, e);
        }
    return im;
}

// ---------------------------------------------------------------- sprites
enum Mat { M_STONE, M_DARK, M_MEMB, M_EYE, M_EYE_DIM, M_MOUTH, M_CLAW, M_GREEN, M_LEAF, M_STEM, M_CAP, M_FLAME, M_FLAME2, M_WOOD, M_LEATHER, M_CRYSTAL,
           M_SKIN, M_SKIN_DARK, M_STEEL, M_GOLD, M_HORN, M_MEMB_RED, M_EYE_Y,
           M_SIL, M_DEADWOOD, M_GEM_W, M_WAX,
           M_ROBE, M_ROBE_DK, M_WRAP, M_EYE_B, M_GLOW_P, M_GLOW_G,
           M_SKIN_PALE, M_HAIR, M_GOWN, M_GOWN_DK, M_LIPS, M_ROT, M_GOO, M_BONE, M_EYE_SICK,
           M_GAUNTLET, M_ENAMEL };

inline void matPix(Img& im, int x, int y, int m, float shade, int seed) {
    if (x < 0 || y < 0 || x >= im.w || y >= im.h) return;
    float n = 0.8f + 0.4f * rnd(x, y, seed);
    float n2 = fbm((float)x / im.w, (float)y / im.h, 8, 8, seed + 3, 2);
    float s = shade * n;
    switch (m) {
    case M_STONE: { float g = (0.40f + 0.22f * n2) * s; im.set(x, y, g * 0.95f, g * 0.95f, g * 1.05f); } break;
    case M_DARK: { float g = (0.24f + 0.1f * n2) * s; im.set(x, y, g, g * 0.95f, g * 1.1f); } break;
    case M_MEMB: { float g = (0.30f + 0.12f * n2) * s; im.set(x, y, g * 1.05f, g * 0.85f, g * 0.95f); } break;
    case M_EYE: im.set(x, y, 1.0f, 0.55f, 0.12f, 1.0f); break;
    case M_EYE_DIM: im.set(x, y, 0.12f, 0.10f, 0.10f); break;
    case M_MOUTH: im.set(x, y, 0.85f, 0.25f, 0.08f, 0.9f); break;
    case M_CLAW: { float g = 0.75f * s; im.set(x, y, g, g * 0.95f, g * 0.85f); } break;
    case M_GREEN: im.set(x, y, 0.16f * s, 0.42f * s, 0.12f * s); break;
    case M_LEAF: im.set(x, y, 0.24f * s, 0.55f * s, 0.16f * s); break;
    case M_STEM: im.set(x, y, 0.78f * s, 0.74f * s, 0.65f * s); break;
    case M_CAP: { bool spot = rnd(x / 2, y / 2, seed + 8) > 0.8f; if (spot) im.set(x, y, 0.85f, 1.0f, 1.0f, 1.0f); else im.set(x, y, 0.20f * s, 0.75f * s, 0.95f * s, 0.85f); } break;
    case M_FLAME: im.set(x, y, 1.0f, 0.55f * s, 0.12f, 1.0f); break;
    case M_FLAME2: im.set(x, y, 1.0f, 0.92f, 0.55f * s, 1.0f); break;
    case M_WOOD: { float gr = 0.7f + 0.3f * std::sin((x + y) * 0.9f + n2 * 6); im.set(x, y, 0.40f * s * gr, 0.26f * s * gr, 0.14f * s * gr); } break;
    case M_LEATHER: im.set(x, y, 0.32f * s, 0.20f * s, 0.12f * s); break;
    case M_CRYSTAL: im.set(x, y, 0.45f * shade, 1.0f * shade, 0.55f * shade, 1.0f); break;
    case M_SKIN: im.set(x, y, (0.60f + 0.1f * n2) * s, 0.15f * s, 0.10f * s); break;
    case M_SKIN_DARK: im.set(x, y, 0.40f * s, 0.10f * s, 0.07f * s); break;
    case M_STEEL: { float g = 0.55f * shade * (0.9f + 0.2f * n2); float hi = shade > 0.95f ? 0.25f : 0; im.set(x, y, g + hi, g + 0.02f + hi, g + 0.06f + hi); } break;
    case M_GOLD: im.set(x, y, 0.74f * shade, 0.58f * shade, 0.24f * shade); break;
    case M_HORN: im.set(x, y, 0.78f * s, 0.72f * s, 0.58f * s); break;
    case M_MEMB_RED: im.set(x, y, 0.34f * s, 0.09f * s, 0.08f * s); break;
    case M_EYE_Y: im.set(x, y, 1.0f, 0.92f, 0.25f, 1.0f); break;
    case M_SIL: { float g = 0.035f + 0.02f * n2; im.set(x, y, g, g * 1.1f, g * 1.35f); } break;
    case M_DEADWOOD: im.set(x, y, (0.22f + 0.06f * n2) * s, 0.19f * s, 0.17f * s); break;
    case M_GEM_W: im.set(x, y, 1.0f, 0.96f * shade, 0.75f * shade, 1.0f); break;
    case M_WAX: im.set(x, y, 0.86f * s, 0.80f * s, 0.66f * s); break;
    case M_ROBE: im.set(x, y, (0.44f + 0.08f * n2) * s, 0.38f * s, 0.30f * s); break;
    case M_ROBE_DK: im.set(x, y, (0.32f + 0.06f * n2) * s, 0.18f * s, 0.38f * s); break;
    case M_WRAP: { float st = (y % 3 == 0) ? 0.75f : 1.0f; im.set(x, y, 0.72f * s * st, 0.66f * s * st, 0.52f * s * st); } break;
    case M_EYE_B: im.set(x, y, 0.65f, 0.9f, 1.0f, 1.0f); break;
    case M_GLOW_P: im.set(x, y, 0.75f, 0.35f, 1.0f, 1.0f); break;
    case M_GLOW_G: im.set(x, y, 0.45f, 1.0f, 0.3f, 1.0f); break;
    case M_SKIN_PALE: im.set(x, y, (0.92f + 0.03f * n2) * s, (0.86f + 0.03f * n2) * s, (0.82f + 0.03f * n2) * s); break;
    case M_HAIR: {
        float sheen = std::pow(0.5f + 0.5f * std::sin(x * 0.6f - y * 0.25f + n2 * 3.0f), 12.0f) * 0.14f;
        im.set(x, y, 0.08f * s + sheen, 0.06f * s + sheen, 0.08f * s + sheen);
    } break;
    case M_GOWN: im.set(x, y, (0.46f + 0.06f * n2) * s, 0.06f * s, 0.09f * s); break;
    case M_GOWN_DK: im.set(x, y, (0.12f + 0.04f * n2) * s, 0.03f * s, 0.05f * s); break;
    case M_LIPS: im.set(x, y, 0.45f * s, 0.04f * s, 0.08f * s); break;
    case M_ROT: { float mott = n2 > 0.5f ? 1.0f : 0.8f; im.set(x, y, (0.36f + 0.08f * n2) * s * mott, (0.44f + 0.08f * n2) * s, (0.34f + 0.06f * n2) * s * mott); } break;
    case M_GOO: im.set(x, y, 0.06f * s, 0.13f * s, 0.07f * s, 0.3f); break;
    case M_BONE: { float sp = rnd(x, y, seed + 21) > 0.85f ? 0.85f : 1.0f; im.set(x, y, 0.86f * s * sp, 0.80f * s * sp, 0.58f * s * sp); } break;
    case M_EYE_SICK: im.set(x, y, 0.80f, 0.95f, 0.20f, 1.0f); break;
    case M_GAUNTLET: { float seam = (y % 9 == 0) ? 0.55f : 1.0f; float g = (0.36f + 0.1f * n2) * s * seam; im.set(x, y, g * 0.96f, g * 0.98f, g * 1.06f); } break;
    case M_ENAMEL: { float g = (0.84f + 0.08f * n2) * shade; im.set(x, y, g, g * 0.94f, g * 0.78f); } break;
    }
}

inline void ellipse(Img& im, float cx, float cy, float rx, float ry, int m, int seed, float bright = 1.0f) {
    for (int y = (int)std::floor(cy - ry); y <= (int)std::ceil(cy + ry); y++)
        for (int x = (int)std::floor(cx - rx); x <= (int)std::ceil(cx + rx); x++) {
            float nx = (x + 0.5f - cx) / rx, ny = (y + 0.5f - cy) / ry;
            float d = nx * nx + ny * ny;
            if (d > 1) continue;
            float nz = std::sqrt(1 - d);
            float shade = 0.5f + 0.65f * c01(-0.45f * nx - 0.55f * ny + 0.7f * nz);
            matPix(im, x, y, m, shade * bright, seed);
        }
}

inline void tri(Img& im, float ax, float ay, float bx, float by, float cx, float cy, int m, float shade, int seed) {
    int x0 = (int)std::floor(std::min({ax, bx, cx})), x1 = (int)std::ceil(std::max({ax, bx, cx}));
    int y0 = (int)std::floor(std::min({ay, by, cy})), y1 = (int)std::ceil(std::max({ay, by, cy}));
    auto e = [](float px, float py, float qx, float qy, float x, float y) { return (qx - px) * (y - py) - (qy - py) * (x - px); };
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float fx = x + 0.5f, fy = y + 0.5f;
            float e0 = e(ax, ay, bx, by, fx, fy), e1 = e(bx, by, cx, cy, fx, fy), e2 = e(cx, cy, ax, ay, fx, fy);
            if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0))
                matPix(im, x, y, m, shade, seed);
        }
}

inline void line(Img& im, float x0, float y0, float x1, float y1, float th0, float th1, int m, float shade, int seed) {
    float dx = x1 - x0, dy = y1 - y0;
    int steps = (int)(std::sqrt(dx * dx + dy * dy) * 2) + 1;
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / steps;
        float cx = x0 + dx * t, cy = y0 + dy * t, r = (th0 + (th1 - th0) * t) * 0.5f;
        for (int y = (int)std::floor(cy - r); y <= (int)std::ceil(cy + r); y++)
            for (int x = (int)std::floor(cx - r); x <= (int)std::ceil(cx + r); x++) {
                float ex = x + 0.5f - cx, ey = y + 0.5f - cy;
                if (ex * ex + ey * ey <= r * r + 0.25f) matPix(im, x, y, m, shade, seed);
            }
    }
}

inline void outline(Img& im, float r, float g, float b) {
    Img src = im;
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) {
            if (src.opaque(x, y)) continue;
            if (src.opaque(x - 1, y) || src.opaque(x + 1, y) || src.opaque(x, y - 1) || src.opaque(x, y + 1))
                im.set(x, y, r, g, b);
        }
}

// pose: 0 perched (stone, asleep), 1 wings up, 2 wings down, 3 attack
inline Img gargoyle(int pose) {
    Img im;
    const int sd = 777;
    auto mirrorTri = [&](float ax, float ay, float bx, float by, float cx, float cy, int m, float sh) {
        tri(im, ax, ay, bx, by, cx, cy, m, sh, sd);
        tri(im, 63 - ax, ay, 63 - bx, by, 63 - cx, cy, m, sh, sd);
    };
    auto mirrorLine = [&](float ax, float ay, float bx, float by, float t0, float t1, int m, float sh) {
        line(im, ax, ay, bx, by, t0, t1, m, sh, sd);
        line(im, 63 - ax, ay, 63 - bx, by, t0, t1, m, sh, sd);
    };
    auto mirrorEll = [&](float cx, float cy, float rx, float ry, int m) {
        ellipse(im, cx, cy, rx, ry, m, sd);
        ellipse(im, 63 - cx, cy, rx, ry, m, sd);
    };
    if (pose == 0) {
        // folded wings
        mirrorTri(25, 30, 13, 6, 18, 54, M_MEMB, 0.8f);
        mirrorLine(25, 30, 13, 6, 3, 1.5f, M_STONE, 0.9f);
        mirrorEll(23, 53, 6, 5, M_STONE);          // haunches
        mirrorTri(17, 56, 20, 61, 22, 56, M_CLAW, 0.9f);
        ellipse(im, 31.5f, 41, 10, 12, M_STONE, sd);
        mirrorEll(21, 46, 3.5f, 7, M_STONE);        // arms to knees
        ellipse(im, 31.5f, 27, 7, 6, M_STONE, sd);  // bowed head
        mirrorTri(26, 23, 29, 22, 21, 12, M_DARK, 1.0f);
        ellipse(im, 31.5f, 30, 4, 2.5f, M_DARK, sd);
        im.set(28, 26, 0.12f, 0.1f, 0.1f); im.set(35, 26, 0.12f, 0.1f, 0.1f);
    } else {
        // wings
        if (pose == 1 || pose == 3) {
            mirrorTri(27, 30, 3, 4, 5, 30, M_MEMB, 0.85f);
            mirrorTri(27, 30, 5, 30, 17, 40, M_MEMB, 0.75f);
            mirrorLine(27, 30, 3, 4, 3, 1.2f, M_STONE, 1.0f);
            mirrorLine(16, 18, 9, 33, 1.2f, 1, M_DARK, 1.0f);
        } else {
            mirrorTri(27, 30, 2, 38, 8, 47, M_MEMB, 0.8f);
            mirrorTri(27, 30, 8, 47, 20, 44, M_MEMB, 0.7f);
            mirrorLine(27, 30, 2, 38, 3, 1.2f, M_STONE, 1.0f);
            mirrorLine(15, 34, 9, 45, 1.2f, 1, M_DARK, 1.0f);
        }
        // legs + talons
        mirrorEll(27.5f, 50, 3.2f, 6, M_STONE);
        mirrorTri(25, 55, 26, 61, 28, 55, M_CLAW, 0.9f);
        mirrorTri(28, 55, 30, 60, 30.5f, 55, M_CLAW, 0.8f);
        // body
        ellipse(im, 31.5f, 38, 8.5f, 11, M_STONE, sd);
        // arms
        if (pose == 3) {
            mirrorEll(19, 30, 3.2f, 7, M_STONE);
            mirrorTri(16, 23, 15, 15, 18, 23, M_CLAW, 1.0f);
            mirrorTri(19, 23, 19, 14, 21, 23, M_CLAW, 1.0f);
            mirrorTri(21.5f, 24, 23, 16, 23, 25, M_CLAW, 1.0f);
        } else {
            mirrorEll(23, 41, 3, 6.5f, M_STONE);
            mirrorTri(21, 46, 21, 51, 23, 46, M_CLAW, 0.9f);
            mirrorTri(23.5f, 46, 24.5f, 51, 25.5f, 46, M_CLAW, 0.9f);
        }
        // head
        ellipse(im, 31.5f, 23, 7, 6, M_STONE, sd);
        mirrorTri(26, 19, 29, 18, 21, 6, M_DARK, 1.1f);
        mirrorTri(25, 21, 26, 23, 20, 20, M_STONE, 0.9f); // ears
        ellipse(im, 31.5f, 26.5f, 4, 2.8f, M_DARK, sd);   // snout
        if (pose == 3) ellipse(im, 31.5f, 28, 3, 2.4f, M_MOUTH, sd);
        else for (int x = 30; x <= 33; x++) im.set(x, 28, 0.1f, 0.06f, 0.06f);
        im.set(30, 29, 0.9f, 0.9f, 0.85f); im.set(33, 29, 0.9f, 0.9f, 0.85f); // fangs
        for (int dy = 0; dy < 2; dy++)
            for (int dx = 0; dx < 2; dx++) {
                matPix(im, 28 + dx, 21 + dy, M_EYE, 1, sd);
                matPix(im, 34 + dx, 21 + dy, M_EYE, 1, sd);
            }
    }
    outline(im, 0.06f, 0.05f, 0.08f);
    return im;
}

// Imp Champion boss. pose: 0/1 walk, 2 sword swing, 3 casting (flaming sword)
inline Img imp(int pose) {
    Img im;
    const int sd = 4242;
    // small wings behind
    tri(im, 27, 28, 9, 12, 15, 33, M_MEMB_RED, 0.8f, sd);
    tri(im, 36, 28, 54, 12, 48, 33, M_MEMB_RED, 0.8f, sd);
    line(im, 27, 28, 9, 12, 2, 1, M_SKIN_DARK, 1, sd);
    line(im, 36, 28, 54, 12, 2, 1, M_SKIN_DARK, 1, sd);
    // digitigrade legs, stride depends on walk frame
    float la = pose == 0 ? 1.5f : (pose == 1 ? -1.5f : 0);
    ellipse(im, 27, 46, 4, 6, M_SKIN, sd);
    ellipse(im, 37, 46, 4, 6, M_SKIN, sd);
    ellipse(im, 26, 54 + la, 3, 5, M_SKIN_DARK, sd);
    ellipse(im, 38, 54 - la, 3, 5, M_SKIN_DARK, sd);
    ellipse(im, 25.5f, 60 + la, 3.2f, 2, M_DARK, sd);
    ellipse(im, 38.5f, 60 - la, 3.2f, 2, M_DARK, sd);
    // torso
    ellipse(im, 32, 35, 9, 10, M_SKIN, sd);
    ellipse(im, 32, 38, 5, 5, M_SKIN, sd, 1.15f);
    tri(im, 25, 42, 39, 42, 32, 51, M_LEATHER, 0.9f, sd);
    line(im, 24, 42, 40, 42, 2, 2, M_GOLD, 1, sd);
    // sword arm (viewer's left)
    if (pose == 2) {
        ellipse(im, 21, 26, 3.5f, 6, M_SKIN, sd);
        line(im, 17, 18, 4, 2, 3.2f, 1.5f, M_STEEL, 1.0f, sd);
        line(im, 13, 21, 21, 15, 2, 2, M_GOLD, 1, sd);
        ellipse(im, 17, 19, 2.6f, 2.6f, M_SKIN_DARK, sd);
    } else if (pose == 3) {
        ellipse(im, 21, 26, 3.5f, 6, M_SKIN, sd);
        line(im, 18, 17, 18, 1, 3.4f, 2, M_FLAME, 1, sd);
        line(im, 18, 16, 18, 3, 1, 1, M_FLAME2, 1, sd);
        line(im, 14, 18, 22, 18, 2, 2, M_GOLD, 1, sd);
        ellipse(im, 18, 19.5f, 2.6f, 2.6f, M_SKIN_DARK, sd);
    } else {
        ellipse(im, 21, 34, 3.5f, 6.5f, M_SKIN, sd);
        line(im, 18, 42, 7, 59, 3.2f, 1.5f, M_STEEL, 1.0f, sd);
        line(im, 14, 39, 23, 44, 2, 2, M_GOLD, 1, sd);
        ellipse(im, 19, 41, 2.6f, 2.6f, M_SKIN_DARK, sd);
    }
    // round shield (viewer's right)
    ellipse(im, 45, 37, 10.5f, 12.5f, M_STEEL, sd);
    ellipse(im, 45, 37, 8.5f, 10.5f, M_WOOD, sd);
    line(im, 45, 27, 45, 47, 1.5f, 1.5f, M_STEEL, 0.9f, sd);
    line(im, 37, 37, 53, 37, 1.5f, 1.5f, M_STEEL, 0.9f, sd);
    ellipse(im, 45, 37, 2.6f, 2.6f, M_GOLD, sd);
    // head
    ellipse(im, 32, 20, 7, 7, M_SKIN, sd);
    tri(im, 26, 16, 29, 14, 21, 3, M_HORN, 1.0f, sd);
    tri(im, 37, 16, 34, 14, 42, 3, M_HORN, 0.9f, sd);
    tri(im, 25.5f, 19, 26, 23, 17, 16, M_SKIN, 0.9f, sd);
    tri(im, 37.5f, 19, 37, 23, 46, 16, M_SKIN, 0.8f, sd);
    line(im, 27, 17, 31, 18.5f, 1, 1, M_SKIN_DARK, 0.7f, sd);
    line(im, 36, 17, 32, 18.5f, 1, 1, M_SKIN_DARK, 0.7f, sd);
    for (int dx = 0; dx < 2; dx++) {
        matPix(im, 28 + dx, 19, M_EYE_Y, 1, sd); matPix(im, 28 + dx, 20, M_EYE_Y, 1, sd);
        matPix(im, 34 + dx, 19, M_EYE_Y, 1, sd); matPix(im, 34 + dx, 20, M_EYE_Y, 1, sd);
    }
    if (pose >= 2) ellipse(im, 32, 24.5f, 3, 2, M_MOUTH, sd);
    else for (int x = 29; x <= 35; x++) im.set(x, 24, 0.1f, 0.03f, 0.03f);
    im.set(29, 25, 0.95f, 0.95f, 0.85f); im.set(35, 25, 0.95f, 0.95f, 0.85f);
    outline(im, 0.08f, 0.02f, 0.02f);
    return im;
}

inline Img fern() {
    Img im;
    const int sd = 31;
    for (int f = 0; f < 9; f++) {
        float a = (-75 + f * (150.0f / 8)) * 3.14159f / 180.0f + (rnd(f, 0, sd) - 0.5f) * 0.2f;
        float L = 22 + rnd(f, 1, sd) * 14 - std::fabs(a) * 6;
        float bx = 32, by = 63;
        float tx = bx + std::sin(a) * L, ty = by - std::cos(a) * L;
        // curve: midpoint lifted
        float mx = bx + std::sin(a) * L * 0.5f, my = by - std::cos(a) * L * 0.55f - 4;
        line(im, bx, by, mx, my, 2, 1.5f, M_GREEN, 0.9f, sd);
        line(im, mx, my, tx, ty, 1.5f, 1, M_GREEN, 1.0f, sd);
        for (int i = 2; i < 14; i++) {
            float t = i / 14.0f;
            float px, py;
            if (t < 0.5f) { px = bx + (mx - bx) * t * 2; py = by + (my - by) * t * 2; }
            else { px = mx + (tx - mx) * (t - 0.5f) * 2; py = my + (ty - my) * (t - 0.5f) * 2; }
            float ll = 5 * (1 - t) + 1;
            float pa = a + 1.2f, pb = a - 1.2f;
            line(im, px, py, px + std::sin(pa) * ll, py - std::cos(pa) * ll, 1.4f, 0.8f, M_LEAF, 1.0f, sd + i);
            line(im, px, py, px + std::sin(pb) * ll, py - std::cos(pb) * ll, 1.4f, 0.8f, M_LEAF, 0.85f, sd + i);
        }
    }
    outline(im, 0.04f, 0.1f, 0.03f);
    return im;
}

inline Img mushrooms() {
    Img im;
    const int sd = 55;
    struct M { float x, h, r; } ms[3] = {{22, 22, 9}, {38, 32, 12}, {50, 14, 6}};
    for (auto& m : ms) {
        float top = 63 - m.h;
        line(im, m.x, 63, m.x, top, m.r * 0.45f, m.r * 0.35f, M_STEM, 1.0f, sd);
        for (int y = (int)(top - m.r * 0.8f); y <= (int)top + 1; y++)
            for (int x = (int)(m.x - m.r); x <= (int)(m.x + m.r); x++) {
                float nx = (x + 0.5f - m.x) / m.r, ny = (y + 0.5f - top) / (m.r * 0.8f);
                if (nx * nx + ny * ny <= 1 && ny <= 0.15f) matPix(im, x, y, M_CAP, 1.0f - 0.3f * (ny + 1) * 0.5f, sd);
            }
    }
    outline(im, 0.03f, 0.08f, 0.1f);
    return im;
}

inline Img brazier() {
    Img im;
    const int sd = 91;
    tri(im, 26, 63, 38, 63, 32, 40, M_STONE, 0.7f, sd);
    ellipse(im, 32, 62, 10, 2.5f, M_STONE, sd, 0.8f);
    ellipse(im, 32, 41, 13, 6, M_DARK, sd);
    ellipse(im, 32, 38, 12, 2.2f, M_STONE, sd, 0.6f);
    ellipse(im, 32, 26, 7, 13, M_FLAME, sd);
    ellipse(im, 25, 31, 4, 8, M_FLAME, sd);
    ellipse(im, 39, 30, 4, 9, M_FLAME, sd);
    ellipse(im, 32, 30, 4, 8, M_FLAME2, sd);
    ellipse(im, 33, 18, 2, 5, M_FLAME2, sd);
    return im;
}

// first-person wand (128x128)
inline Img wand() {
    Img im(128, 128);
    const int sd = 13;
    line(im, 112, 132, 64, 42, 13, 8, M_WOOD, 1.0f, sd);
    line(im, 113, 132, 66, 42, 5, 3, M_WOOD, 1.25f, sd + 1); // highlight edge
    ellipse(im, 84, 82, 5, 4, M_WOOD, sd, 0.8f);              // knots
    ellipse(im, 74, 62, 4, 3, M_WOOD, sd, 0.75f);
    // claw-like prongs holding the crystal
    line(im, 64, 44, 54, 30, 3, 2, M_WOOD, 0.9f, sd);
    line(im, 66, 44, 72, 28, 3, 2, M_WOOD, 0.9f, sd);
    // crystal
    tri(im, 62, 12, 70, 30, 62, 44, M_CRYSTAL, 1.0f, sd);
    tri(im, 62, 12, 54, 30, 62, 44, M_CRYSTAL, 0.7f, sd);
    line(im, 62, 14, 62, 42, 1, 1, M_CRYSTAL, 1.3f, sd);
    // gloved hand
    ellipse(im, 106, 118, 20, 16, M_LEATHER, sd);
    ellipse(im, 90, 100, 7, 6, M_LEATHER, sd);
    ellipse(im, 94, 108, 7, 6, M_LEATHER, sd, 0.95f);
    ellipse(im, 99, 116, 7, 6, M_LEATHER, sd, 0.9f);
    ellipse(im, 104, 124, 7, 6, M_LEATHER, sd, 0.85f);
    ellipse(im, 82, 106, 6, 10, M_LEATHER, sd, 1.1f); // thumb
    outline(im, 0.05f, 0.03f, 0.02f);
    return im;
}

// ================================================================ graveyard art
inline Img up2(const Img& a) {
    Img b(a.w * 2, a.h * 2);
    for (int y = 0; y < b.h; y++)
        for (int x = 0; x < b.w; x++)
            for (int k = 0; k < 5; k++) b.c[(y * b.w + x) * 5 + k] = a.c[((y / 2) * a.w + x / 2) * 5 + k];
    return b;
}

// recursive dead branches; ang 0 = straight up
inline void branch(Img& im, float x, float y, float ang, float L, float th, int depth, int m, int& sd, float xmin, float xmax) {
    float x2 = x + std::sin(ang) * L, y2 = y - std::cos(ang) * L;
    x2 = std::max(xmin, std::min(xmax, x2));
    line(im, x, y, x2, y2, th, std::max(0.8f, th * 0.6f), m, 0.85f + 0.3f * rnd(sd, 1, 5), sd);
    if (depth <= 0 || L < 4) return;
    int n = 2 + (rnd(sd++, depth, 7) > 0.55f ? 1 : 0);
    for (int i = 0; i < n; i++) {
        float t = 0.55f + 0.45f * rnd(sd++, i, 11);
        float bx = x + (x2 - x) * t, by = y + (y2 - y) * t;
        float a = ang + (rnd(sd++, i, 3) - 0.5f) * 1.9f;
        branch(im, bx, by, a, L * (0.5f + 0.25f * rnd(sd++, i, 13)), th * 0.62f, depth - 1, m, sd, xmin, xmax);
    }
}

// distant dead forest: opaque brush at the bottom, cut-out trees against the sky above
inline Img treeline(int seed) {
    Img im(128, 128);
    int sd = seed;
    for (int k = 0; k < 9; k++) {
        float x0 = (k + 0.5f) * 128 / 9 + (rnd(k, 0, seed) - 0.5f) * 8;
        float L = 50 + rnd(k, 1, seed) * 45;
        branch(im, x0, 128, (rnd(k, 2, seed) - 0.5f) * 0.25f, L, 4 + rnd(k, 3, seed) * 3, 3, M_SIL, sd, 3, 124);
    }
    for (int x = 0; x < 128; x++) {
        float top = 88 + 16 * fbm(x / 128.f, 0.3f, 8, 1, seed + 5, 3) + 4 * rnd(x, 0, seed);
        for (int y = (int)top; y < 128; y++) matPix(im, x, y, M_SIL, 0.8f, seed);
    }
    return im;
}

inline Img deadTree(int seed) {
    Img im(128, 128);
    int sd = seed;
    branch(im, 64, 127, -0.05f, 48, 12, 4, M_DEADWOOD, sd, 2, 125);
    line(im, 64, 124, 48, 127, 5, 2, M_DEADWOOD, 0.8f, sd);
    line(im, 64, 124, 82, 127, 5, 2, M_DEADWOOD, 0.7f, sd);
    outline(im, 0.05f, 0.04f, 0.04f);
    return im;
}

// the boarded chapel's west front (128 px = 12 m): gable, bell tower, rose window, boarded doors
inline Img chapelFacade(int seed) {
    Img im(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float u = x / 128.f, v = y / 128.f;
            float ax = std::fabs(x - 63.5f);
            bool tower = ax < 7.5f && y >= 13;
            bool spire = y < 13 && ax < 7.5f * (y / 13.0f);
            bool gable = y >= 14 + ax * 0.62f;
            bool roofEdge = gable && y < 18 + ax * 0.62f;
            if (!(tower || spire || gable)) continue;  // sky shows through
            float n = fbm(u, v, 16, 16, seed);
            float g = 0.30f + 0.18f * n;
            float r = g, gg = g * 0.98f, b = g * 0.94f, e = 0;
            int row = y / 6, off = (row % 2) * 5;
            if ((x + off) % 10 == 0 || y % 6 == 0) { r *= 0.6f; gg *= 0.6f; b *= 0.6f; }
            if (spire || roofEdge) { float t = 0.16f + 0.06f * n; r = t; gg = t; b = t * 1.15f; }
            // bell tower opening
            if (tower && y > 18 && y < 30 && ax < 3.5f) { r = 0.03f; gg = 0.03f; b = 0.04f; }
            // rose window
            float dx = x - 63.5f, dy = y - 64.0f, d = std::sqrt(dx * dx + dy * dy);
            if (d < 11) {
                float a = std::atan2(dy, dx);
                bool tracery = d > 9.5f || d < 2.5f || std::fabs(std::sin(a * 4)) < 0.12f;
                if (tracery) { r = gg = b = 0.38f; }
                else { r = 0.25f; gg = 0.08f; b = 0.32f; e = 0.35f + 0.2f * rnd(x / 3, y / 3, seed); }
            }
            // boarded lancet windows
            for (int wx : {28, 99}) {
                float lx = std::fabs(x - wx);
                if (lx < 4.5f && y > 70 && y < 104 && y > 74 - (4.5f - lx) * 1.2f + 0) {
                    r = 0.04f; gg = 0.04f; b = 0.05f;
                    if ((y % 9) < 3) { float w = 0.33f + 0.08f * rnd(x, y / 9, seed); r = w; gg = w * 0.66f; b = w * 0.36f; }
                }
            }
            // boarded double door with a pointed arch
            if (ax < 14 && y > 84 + 0 && y > 96 - std::sqrt(std::max(0.0f, 196 - ax * ax)) * 0.9f) {
                float plank = 0.30f + 0.08f * rnd(x / 4, 0, seed) + 0.06f * fbm(u, v, 4, 32, seed + 3, 2);
                r = plank; gg = plank * 0.62f; b = plank * 0.34f;
                if (x % 4 == 0) { r *= 0.5f; gg *= 0.5f; b *= 0.5f; }
                if (ax < 0.8f) { r = 0.9f; gg = 0.55f; b = 0.2f; e = 0.5f; }  // light leaks between the doors
                // crossed boards
                float d1 = std::fabs((y - 92) - (x - 50) * 1.15f), d2 = std::fabs((y - 92) + (x - 77) * 1.15f);
                if (d1 < 2.5f || d2 < 2.5f || std::fabs(y - 108.f) < 2.5f) {
                    float w = 0.44f + 0.06f * rnd(x, y, seed);
                    r = w; gg = w * 0.7f; b = w * 0.42f; e = 0;
                    if (rnd(x, y, seed + 9) > 0.93f) { r = gg = b = 0.15f; }
                }
            }
            float m = fbm(u, v, 6, 6, seed + 40);
            if (m > 0.66f && y > 40) { float k = c01((m - 0.66f) * 8); r = lerpf_(r, 0.12f, k); gg = lerpf_(gg, 0.24f, k); b = lerpf_(b, 0.08f, k); }
            im.set(x, y, r, gg, b, e);
        }
    return im;
}

// the great grave's headstone (128 px = 4 m wide x 3.6 m tall), with a crack down the middle
inline Img greatHeadstone(int seed) {
    Img im(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float ax = std::fabs(x - 63.5f);
            float topY = 6 + std::pow(ax / 58.0f, 1.6f) * 34;
            if (ax > 58 || y < topY) continue;
            float u = x / 128.f, v = y / 128.f;
            float n = fbm(u, v, 12, 12, seed);
            float g = 0.38f + 0.2f * n, e = 0;
            float edge = std::min(58 - ax, (float)y - topY);
            if (edge < 3) g *= 1.25f; else if (edge < 7) g *= 0.8f;
            float r = g, gg = g, b = g * 1.04f;
            // skull
            float sx = x - 63.5f, sy = y - 46;
            if (sx * sx / 100 + sy * sy / 90 < 1) { r = gg = b = 0.55f + 0.1f * n; }
            for (float ex : {-4.0f, 4.0f})
                if ((sx - ex) * (sx - ex) + (sy + 1) * (sy + 1) < 6) { r = 0.6f; gg = 0.08f; b = 0.05f; e = 0.6f; }
            if (std::fabs(sx) < 1.2f && sy > 3 && sy < 6) { r = gg = b = 0.12f; }
            // inscription
            if (y > 66 && y < 104 && (y - 66) % 8 < 2 && ax < 34 - (rnd(y / 8, 0, seed) * 14)) { r = gg = b = 0.14f; }
            // the crack
            float cx = 63.5f + std::sin(y * 0.35f) * 2.5f + (rnd(y / 5, 1, seed) - 0.5f) * 3;
            if (std::fabs(x - cx) < 1.0f && y > 30) { r = 0.05f; gg = 0.03f; b = 0.03f; }
            float m = fbm(u, v, 6, 6, seed + 20);
            if (m > 0.6f && y > 90) { float k = c01((m - 0.6f) * 6); r = lerpf_(r, 0.12f, k); gg = lerpf_(gg, 0.28f, k); b = lerpf_(b, 0.08f, k); }
            im.set(x, y, r, gg, b, e);
        }
    return im;
}

inline Img headstone(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = x - 31.5f, dy = y - 20.0f;
            bool inside = std::fabs(dx) <= 18 && (y >= 20 || dx * dx + dy * dy <= 18 * 18);
            if (!inside || y < 2) continue;
            float n = fbm(x / 64.f, y / 64.f, 8, 8, seed);
            float g = 0.40f + 0.2f * n;
            float edgeD = std::min(18 - std::fabs(dx), y >= 20 ? 99.0f : 18 - std::sqrt(dx * dx + dy * dy));
            if (edgeD < 2) g *= 1.2f;
            float r = g, gg = g, b = g * 1.03f;
            if ((std::fabs(dx) < 1.5f && y > 12 && y < 28) || (std::fabs(dy - 1) < 1.5f && std::fabs(dx) < 6)) { r = gg = b = 0.16f; }
            if (y > 34 && y < 52 && (y - 34) % 6 < 2 && std::fabs(dx) < 12 - rnd(y / 6, 0, seed) * 6) { r = gg = b = 0.16f; }
            float m = fbm(x / 64.f, y / 64.f, 4, 4, seed + 3);
            if (m > 0.62f && y > 40) { r = 0.13f; gg = 0.27f; b = 0.09f; }
            im.set(x, y, r, gg, b);
        }
    return im;
}

inline Img crossStone(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float dx = x - 31.5f, dy = y - 20.0f, d = std::sqrt(dx * dx + dy * dy);
            bool bar = (std::fabs(dx) < 5 && y > 3) || (std::fabs(dy) < 4.5f && std::fabs(dx) < 21);
            bool ring = std::fabs(d - 11) < 2.2f;
            if (!(bar || ring)) continue;
            float n = fbm(x / 64.f, y / 64.f, 8, 8, seed);
            float g = 0.36f + 0.2f * n;
            float m = fbm(x / 64.f, y / 64.f, 4, 4, seed + 7);
            if (m > 0.65f) im.set(x, y, 0.12f, 0.25f, 0.08f);
            else im.set(x, y, g, g, g * 1.04f);
        }
    return im;
}

inline Img slabTop(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float n = fbm(x / 64.f, y / 64.f, 8, 8, seed);
            float g = 0.34f + 0.2f * n;
            int ex = std::min(x, 63 - x), ey = std::min(y, 63 - y);
            if (ex < 3 || ey < 3) g *= 1.15f;
            else if (ex < 5 || ey < 5) g *= 0.8f;
            if ((std::fabs(x - 31.5f) < 1.5f && y > 12 && y < 52) || (std::fabs(y - 24.f) < 1.5f && std::fabs(x - 31.5f) < 12)) g = 0.15f;
            float r = g, gg = g, b = g * 1.03f;
            float m = fbm(x / 64.f, y / 64.f, 4, 4, seed + 5);
            if (m > 0.6f) { float k = c01((m - 0.6f) * 6); r = lerpf_(r, 0.12f, k); gg = lerpf_(gg, 0.27f, k); b = lerpf_(b, 0.08f, k); }
            im.set(x, y, r, gg, b);
        }
    return im;
}

inline Img cryptWall(int seed) {
    Img im(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            int row = y / 32, off = (row % 2) * 24;
            int sx = (x + off) % 128, bx = sx / 48;
            int lx = sx % 48, ly = y % 32;
            float u = x / 128.f, v = y / 128.f;
            float n = fbm(u, v, 16, 16, seed);
            float g = 0.22f + 0.1f * rnd(bx + row * 5, row, seed) + 0.16f * n;
            if (lx < 3 || ly < 3) g *= 1.15f;
            if (lx > 44 || ly > 28) g *= 0.75f;
            float r = g, gg = g * 0.98f, b = g * 1.02f;
            if (lx == 0 || ly == 0) { r = 0.06f; gg = 0.06f; b = 0.06f; }
            float m = fbm(u, v, 4, 4, seed + 50);
            if (m > 0.58f) { float k = c01((m - 0.58f) * 7); float s2 = 0.6f + 0.6f * rnd(x, y, seed); r = lerpf_(r, 0.10f * s2, k); gg = lerpf_(gg, 0.24f * s2, k); b = lerpf_(b, 0.08f * s2, k); }
            im.set(x, y, r, gg, b);
        }
    addVines(im, seed + 9, 4);
    return im;
}

inline Img candles() {
    Img im;
    const int sd = 66;
    struct C { float x, h, w; } cs[6] = {{14, 18, 5}, {22, 30, 6}, {31, 12, 5}, {39, 24, 6}, {48, 16, 5}, {54, 9, 4}};
    for (auto& c : cs) {
        float top = 63 - c.h;
        for (int y = (int)top; y < 64; y++)
            for (int x = (int)(c.x - c.w / 2); x <= (int)(c.x + c.w / 2); x++) {
                float sh = 0.75f + 0.35f * (1 - std::fabs(x - c.x) / (c.w / 2 + 0.5f));
                matPix(im, x, y, M_WAX, sh, sd);
            }
        line(im, c.x, top, c.x, top - 1.5f, 1, 1, M_DARK, 1, sd);
        ellipse(im, c.x, top - 4.5f, 1.8f, 3.5f, M_FLAME, sd);
        ellipse(im, c.x, top - 4, 0.9f, 2, M_FLAME2, sd);
    }
    outline(im, 0.08f, 0.06f, 0.04f);
    return im;
}

inline Img brazierOff() {
    Img im;
    const int sd = 91;
    tri(im, 26, 63, 38, 63, 32, 40, M_STONE, 0.7f, sd);
    ellipse(im, 32, 62, 10, 2.5f, M_STONE, sd, 0.8f);
    ellipse(im, 32, 41, 13, 6, M_DARK, sd);
    ellipse(im, 32, 38, 12, 2.2f, M_DARK, sd, 0.5f);
    for (int i = 0; i < 6; i++) im.set(24 + i * 3, 38, 0.5f, 0.12f, 0.05f, 0.4f);
    return im;
}

// first-person Scepter of Dawn (128x128)
inline Img scepter() {
    Img im(128, 128);
    const int sd = 17;
    line(im, 112, 132, 66, 52, 10, 7, M_GOLD, 0.9f, sd);
    line(im, 113, 132, 68, 52, 4, 2.5f, M_GOLD, 1.3f, sd + 1);
    for (float t : {0.3f, 0.6f}) {  // banded grip rings
        float x = 112 + (66 - 112) * t, y = 132 + (52 - 132) * t;
        ellipse(im, x, y, 7, 3.5f, M_STEEL, sd, 1.0f);
    }
    // sun disk with rays
    float cx = 62, cy = 36;
    for (int i = 0; i < 12; i++) {
        float a = i * 6.2831853f / 12, a1 = a - 0.16f, a2 = a + 0.16f;
        float R0 = 11, R1 = (i % 2) ? 19 : 24;
        tri(im, cx + std::cos(a1) * R0, cy + std::sin(a1) * R0, cx + std::cos(a2) * R0, cy + std::sin(a2) * R0,
            cx + std::cos(a) * R1, cy + std::sin(a) * R1, M_GOLD, (i % 3 == 0) ? 1.25f : 0.95f, sd);
    }
    ellipse(im, cx, cy, 13, 13, M_GOLD, sd);
    ellipse(im, cx, cy, 10, 10, M_GOLD, sd, 0.75f);
    ellipse(im, cx, cy, 6.5f, 6.5f, M_GEM_W, sd);
    // gloved hand
    ellipse(im, 106, 118, 20, 16, M_LEATHER, sd);
    ellipse(im, 90, 102, 7, 6, M_LEATHER, sd);
    ellipse(im, 94, 110, 7, 6, M_LEATHER, sd, 0.95f);
    ellipse(im, 99, 117, 7, 6, M_LEATHER, sd, 0.9f);
    ellipse(im, 104, 125, 7, 6, M_LEATHER, sd, 0.85f);
    ellipse(im, 83, 108, 6, 10, M_LEATHER, sd, 1.1f);
    outline(im, 0.08f, 0.05f, 0.02f);
    return im;
}

// first-person Staff of the Abbess (128x128): a dark-gold staff topped by a gold ring that
// cradles a glowing purple crystal
inline Img abbessStaff() {
    Img im(128, 128);
    const int sd = 41;
    line(im, 112, 132, 68, 46, 8, 5, M_GOLD, 0.55f, sd);         // dark-gold shaft
    line(im, 113, 132, 70, 46, 2.5f, 1.5f, M_GOLD, 0.8f, sd + 1); // highlight edge
    for (float t : {0.25f, 0.5f, 0.75f}) {                         // leather binding bands
        float x = 112 + (68 - 112) * t, y = 132 + (46 - 132) * t;
        ellipse(im, x, y, 7, 3.5f, M_LEATHER, sd, 1.0f);
    }
    // gold ring and its prongs, reaching up around the crystal
    float cx = 62, cy = 34;
    line(im, 68, 48, cx + 10, cy + 6, 3, 2.5f, M_GOLD, 0.8f, sd);
    line(im, 68, 48, cx - 9, cy + 7, 3, 2.5f, M_GOLD, 0.8f, sd);
    ellipse(im, cx, cy, 15, 15, M_GOLD, sd);
    ellipse(im, cx, cy, 11.5f, 11.5f, M_GOLD, sd, 0.55f);
    // purple crystal, with a hot core
    ellipse(im, cx, cy - 1, 8, 10, M_GLOW_P, sd);
    ellipse(im, cx - 1, cy - 3, 3, 3.5f, M_GEM_W, sd, 0.9f);
    // gloved hand
    ellipse(im, 106, 118, 20, 16, M_LEATHER, sd);
    ellipse(im, 90, 102, 7, 6, M_LEATHER, sd);
    ellipse(im, 94, 110, 7, 6, M_LEATHER, sd, 0.95f);
    ellipse(im, 99, 117, 7, 6, M_LEATHER, sd, 0.9f);
    ellipse(im, 104, 125, 7, 6, M_LEATHER, sd, 0.85f);
    ellipse(im, 83, 108, 6, 10, M_LEATHER, sd, 1.1f);
    outline(im, 0.06f, 0.04f, 0.02f);
    return im;
}

// First-person Thornwood staff, with light in the buds between the branches.
inline Img thornwoodStaff() {
    Img im(128, 128);
    constexpr int seed = 63;
    line(im, 115, 132, 80, 74, 11, 8, M_LEATHER, 0.8f, seed);
    line(im, 80, 74, 66, 50, 8, 6, M_LEATHER, 1.0f, seed);
    line(im, 66, 50, 53, 24, 6, 2, M_LEATHER, 1.1f, seed);
    line(im, 66, 50, 76, 32, 5, 2, M_LEATHER, 1.0f, seed);
    line(im, 59, 37, 44, 35, 4, 1, M_LEATHER, 0.9f, seed);
    line(im, 73, 65, 89, 56, 4, 1, M_LEATHER, 0.8f, seed);
    ellipse(im, 62, 36, 5, 7, M_GEM_W, seed, 0.7f);
    ellipse(im, 98, 111, 15, 12, M_LEATHER, seed, 0.65f);
    for (int i = 0; i < 4; i++)
        ellipse(im, 90 + i * 4, 101 + i * 5, 6, 4.5f, M_LEATHER, seed, 0.85f);
    outline(im, 0.045f, 0.035f, 0.02f);
    return im;
}

inline Img druidPaw(bool bear) {
    Img im(128, 128);
    constexpr int seed = 28;
    float radius = bear ? 23.0f : 17.0f;
    line(im, 107, 135, 68, 82, radius, radius * 0.8f, M_LEATHER, bear ? 0.6f : 1.1f, seed);
    ellipse(im, 68, 77, radius, 24, M_LEATHER, seed, bear ? 0.65f : 1.1f);
    for (int i = 0; i < 4; i++) {
        float x = 68 + (i - 1.5f) * radius * 0.48f;
        float y = 59 + std::fabs(i - 1.5f) * 4;
        ellipse(im, x, y, 6, 9, M_LEATHER, seed, bear ? 0.75f : 1.25f);
        tri(im, x - 3, y - 5, x + 2, y - 5, x - 4, y - 15, M_BONE, 0.9f, seed);
    }
    outline(im, 0.045f, 0.035f, 0.02f);
    return im;
}

// ---- paladin first-person weapons ------------------------------------------

// Fills a convex polygon from an interior point with a fan of triangles.
inline void fanFill(Img& im, const std::vector<std::pair<float, float>>& poly, float cx, float cy,
                    int m, float shade, int seed) {
    for (size_t i = 0; i < poly.size(); i++) {
        const auto& a = poly[i];
        const auto& b = poly[(i + 1) % poly.size()];
        tri(im, cx, cy, a.first, a.second, b.first, b.second, m, shade, seed);
    }
}

// Scales a polygon about (cx, cy) by k.
inline std::vector<std::pair<float, float>> shrinkPoly(const std::vector<std::pair<float, float>>& poly,
                                                       float cx, float cy, float k) {
    std::vector<std::pair<float, float>> out;
    for (const auto& p : poly) out.push_back({cx + (p.first - cx) * k, cy + (p.second - cy) * k});
    return out;
}

// Gold sunburst emblem, same construction as the scepter head.
inline void sunburst(Img& im, float cx, float cy, float R, int sd) {
    for (int i = 0; i < 12; i++) {
        float a = i * 6.2831853f / 12, a1 = a - 0.16f, a2 = a + 0.16f;
        float R0 = R * 0.85f, R1 = (i % 2) ? R * 1.45f : R * 1.85f;
        tri(im, cx + std::cos(a1) * R0, cy + std::sin(a1) * R0, cx + std::cos(a2) * R0, cy + std::sin(a2) * R0,
            cx + std::cos(a) * R1, cy + std::sin(a) * R1, M_GOLD, (i % 3 == 0) ? 1.25f : 0.95f, sd);
    }
    ellipse(im, cx, cy, R, R, M_GOLD, sd);
    ellipse(im, cx, cy, R * 0.77f, R * 0.77f, M_GOLD, sd, 0.75f);
    ellipse(im, cx, cy, R * 0.5f, R * 0.5f, M_GEM_W, sd);
}

// first-person longsword (128x128): steel blade, gold crossguard and pommel, hilt held in
// a steel gauntlet at the bottom right
inline Img paladinSword() {
    Img im(128, 128);
    const int sd = 61;
    const float gx = 98, gy = 98, vx = 40 - 98, vy = 14 - 98;  // guard centre -> tip
    const float L = std::sqrt(vx * vx + vy * vy);
    const float nx = -vy / L, ny = vx / L;                     // blade normal (up-right)
    const float dx = -vx / L, dy = -vy / L;                    // direction down the grip
    auto ax = [&](float t, float o) { return gx + vx * t + nx * o; };
    auto ay = [&](float t, float o) { return gy + vy * t + ny * o; };
    auto qx = [&](float s) { return gx + dx * s; };
    auto qy = [&](float s) { return gy + dy * s; };
    auto hw = [](float t) { return 4.5f - 3.2f * std::min(t / 0.9f, 1.0f); };

    // blade: nine trapezoid segments tapering to a point
    for (int i = 0; i < 9; i++) {
        float t0 = i * 0.1f, t1 = t0 + 0.1f, h0 = hw(t0), h1 = hw(t1);
        tri(im, ax(t0, h0), ay(t0, h0), ax(t0, -h0), ay(t0, -h0), ax(t1, h1), ay(t1, h1), M_STEEL, 0.9f, sd);
        tri(im, ax(t0, -h0), ay(t0, -h0), ax(t1, -h1), ay(t1, -h1), ax(t1, h1), ay(t1, h1), M_STEEL, 0.9f, sd);
    }
    tri(im, ax(0.9f, 0.5f), ay(0.9f, 0.5f), ax(0.9f, -0.5f), ay(0.9f, -0.5f), ax(1, 0), ay(1, 0),
        M_STEEL, 0.9f, sd);
    // fuller (dark central groove), bright edge and shadow edge
    line(im, ax(0.12f, 0), ay(0.12f, 0), ax(0.8f, 0), ay(0.8f, 0), 1.8f, 1.0f, M_STEEL, 0.5f, sd + 1);
    line(im, ax(0.03f, 0.5f * hw(0.03f)), ay(0.03f, 0.5f * hw(0.03f)), ax(0.9f, 0.5f * hw(0.9f)),
         ay(0.9f, 0.5f * hw(0.9f)), 1.4f, 0.6f, M_STEEL, 1.35f, sd + 2);
    line(im, ax(0.03f, -0.5f * hw(0.03f)), ay(0.03f, -0.5f * hw(0.03f)), ax(0.9f, -0.5f * hw(0.9f)),
         ay(0.9f, -0.5f * hw(0.9f)), 1.0f, 0.5f, M_STEEL, 0.6f, sd + 3);

    // gold crossguard, perpendicular to the blade, with rounded quillon tips
    line(im, ax(0, -14), ay(0, -14), ax(0, 14), ay(0, 14), 4.5f, 4.0f, M_GOLD, 1.0f, sd + 4);
    ellipse(im, ax(0, -14), ay(0, -14), 2.8f, 2.8f, M_GOLD, sd + 4, 0.85f);
    ellipse(im, ax(0, 14), ay(0, 14), 2.8f, 2.8f, M_GOLD, sd + 4, 0.85f);

    // grip (mostly hidden by the fist)
    line(im, gx, gy, qx(30), qy(30), 4, 4, M_LEATHER, 0.9f, sd + 5);

    // gauntlet: palm, finger plates, thumb, cuff running off the bottom right
    ellipse(im, qx(14), qy(14), 12, 10, M_GAUNTLET, sd);
    for (float s : {18.0f, 22.0f, 26.0f})
        line(im, qx(s) - 9 * nx, qy(s) - 9 * ny, qx(s) + 9 * nx, qy(s) + 9 * ny, 4.5f, 4.5f,
             M_GAUNTLET, 1.1f, sd + (int)s);
    ellipse(im, 96, 108, 4.5f, 6.5f, M_GAUNTLET, sd, 1.15f);   // thumb
    ellipse(im, 120, 124, 11, 9, M_GAUNTLET, sd, 0.85f);       // cuff
    line(im, 108, 127, 126, 115, 1.5f, 1.5f, M_DARK, 1.0f, sd);  // cuff seam

    // gold pommel, peeking out below the fist
    ellipse(im, qx(32), qy(32), 3.6f, 3.6f, M_GOLD, sd, 1.1f);
    outline(im, 0.06f, 0.05f, 0.03f);
    return im;
}

// first-person kite shield resting low at the bottom left (128x128)
inline Img paladinShield() {
    Img im(128, 128);
    const int sd = 73;
    const std::vector<std::pair<float, float>> outer = {
        {-8, 70}, {10, 66}, {30, 65}, {50, 66}, {66, 70}, {60, 95}, {34, 150}, {-6, 100}};
    const float cx = 30, cy = 100;
    fanFill(im, outer, cx, cy, M_STEEL, 0.95f, sd);                                   // steel rim
    fanFill(im, shrinkPoly(outer, cx, cy, 0.84f), cx, cy, M_ENAMEL, 1.0f, sd + 1);    // cream field
    sunburst(im, cx, cy, 10, sd + 2);
    // dents in the rim and scratches across the field
    ellipse(im, 18, 68.5f, 2.5f, 1.5f, M_STEEL, sd + 3, 0.5f);
    ellipse(im, 61, 84, 1.8f, 1.8f, M_STEEL, sd + 3, 0.5f);
    line(im, 22, 84, 36, 80, 0.8f, 0.8f, M_STEEL, 0.45f, sd + 4);
    line(im, 44, 112, 52, 104, 0.8f, 0.8f, M_STEEL, 0.45f, sd + 5);
    line(im, 46, 88, 50, 82, 0.6f, 0.6f, M_STEEL, 0.45f, sd + 6);
    outline(im, 0.06f, 0.05f, 0.03f);
    return im;
}

// first-person kite shield raised to block (128x128): face-on, pointed bottom cut off by the
// canvas edge, with a thicker right edge to suggest depth
inline Img paladinShieldUp() {
    Img im(128, 128);
    const int sd = 97;
    const std::vector<std::pair<float, float>> outer = {
        {2, 28}, {18, 16}, {48, 10}, {78, 16}, {96, 28}, {99, 60}, {50, 150}, {-2, 60}};
    std::vector<std::pair<float, float>> depth;  // offset rim behind the face gives the thick edge
    for (const auto& p : outer) depth.push_back({p.first + 4, p.second + 2});
    const float cx = 48, cy = 62;
    fanFill(im, depth, cx + 4, cy + 2, M_STEEL, 0.45f, sd);
    fanFill(im, outer, cx, cy, M_STEEL, 0.95f, sd + 1);                               // steel rim
    fanFill(im, shrinkPoly(outer, cx, cy, 0.86f), cx, cy, M_ENAMEL, 1.0f, sd + 2);    // cream field
    sunburst(im, cx, cy, 15, sd + 3);
    // dents and scratches
    ellipse(im, 24, 22, 3, 1.8f, M_STEEL, sd + 4, 0.5f);
    ellipse(im, 88, 46, 2.2f, 2.2f, M_STEEL, sd + 4, 0.5f);
    line(im, 14, 52, 26, 46, 0.8f, 0.8f, M_STEEL, 0.45f, sd + 5);
    line(im, 70, 96, 80, 90, 0.8f, 0.8f, M_STEEL, 0.45f, sd + 6);
    line(im, 66, 40, 74, 36, 0.6f, 0.6f, M_STEEL, 0.45f, sd + 7);
    outline(im, 0.06f, 0.05f, 0.03f);
    return im;
}

// ================================================================ chapel art
// Fallen priests. type: 0 acolyte, 1 hollow deacon, 2 censer-bearer. pose: 0/1 walk, 2 attack/cast
inline Img undead(int type, int pose) {
    Img im;
    const int sd = 900 + type * 17;
    int robe = type == 1 ? M_ROBE_DK : M_ROBE;
    float sw = pose == 0 ? 1.5f : (pose == 1 ? -1.5f : 0);
    float wide = type == 2 ? 3.0f : 0.0f;
    float headY = type == 0 ? 19 : 16;  // acolytes hunch
    // censer swings behind/beside
    float ccx = pose == 0 ? 53 : (pose == 1 ? 45 : 56), ccy = pose == 2 ? 20 : 50;
    if (type == 2 && pose != 2) {
        line(im, 46, 38, ccx, ccy, 1, 1, M_STEEL, 0.8f, sd);
        ellipse(im, ccx, ccy + 3, 4, 4, M_STEEL, sd);
        ellipse(im, ccx, ccy + 3, 2, 2, M_GLOW_G, sd);
    }
    // robe
    tri(im, 22 - wide, 24, 42 + wide, 24, 48 + wide + sw, 62, robe, 0.9f, sd);
    tri(im, 22 - wide, 24, 48 + wide + sw, 62, 16 - wide + sw, 62, robe, 0.75f, sd);
    for (int x = 0; x < 64; x++)  // tattered hem
        if (rnd(x, 0, sd) > 0.55f)
            for (int y = 59 + (int)(rnd(x, 1, sd) * 3); y < 64; y++) im.set(x, y, 0, 0, 0, 0, 0);
    ellipse(im, 27 + sw, 61.5f, 3, 2, M_WRAP, sd);
    ellipse(im, 37 - sw, 61.5f, 3, 2, M_WRAP, sd);
    if (type == 1) {  // deacon's stole
        line(im, 28, 26, 26 + sw * 0.5f, 58, 2.5f, 2.5f, M_GOLD, 0.6f, sd);
        line(im, 36, 26, 38 + sw * 0.5f, 58, 2.5f, 2.5f, M_GOLD, 0.6f, sd);
    }
    // arms
    if (pose == 2) {
        if (type == 1) {
            line(im, 40, 28, 47, 12, 5, 4, robe, 1.0f, sd);
            ellipse(im, 47, 11, 3, 3, M_WRAP, sd);
            ellipse(im, 47, 7, 4, 4, M_GLOW_P, sd);
            line(im, 24, 28, 20, 42, 5, 4, robe, 0.8f, sd);
        } else if (type == 2) {
            line(im, 42, 28, 52, 18, 5, 4, robe, 1.0f, sd);
            line(im, 52, 18, ccx, ccy, 1, 1, M_STEEL, 0.9f, sd);
            ellipse(im, ccx, ccy - 2, 4.5f, 4.5f, M_STEEL, sd);
            ellipse(im, ccx, ccy - 2, 2.5f, 2.5f, M_GLOW_G, sd);
            line(im, 22, 28, 18, 42, 5, 4, robe, 0.8f, sd);
        } else {
            line(im, 24, 28, 13, 17, 5, 4, robe, 0.9f, sd);
            line(im, 40, 28, 51, 17, 5, 4, robe, 0.9f, sd);
            ellipse(im, 12, 16, 3, 3, M_WRAP, sd);
            ellipse(im, 52, 16, 3, 3, M_WRAP, sd);
            for (int k = -1; k <= 1; k++) { line(im, 12 + k * 2, 14, 11 + k * 3, 9, 1, 0.8f, M_CLAW, 0.9f, sd); line(im, 52 + k * 2, 14, 53 + k * 3, 9, 1, 0.8f, M_CLAW, 0.9f, sd); }
        }
    } else {
        line(im, 23 - wide, 28, 17 - wide, 41 + sw, 5, 4, robe, 0.85f, sd);
        line(im, 41 + wide, 28, 47 + wide, 41 - sw, 5, 4, robe, 0.85f, sd);
        ellipse(im, 17 - wide, 42 + sw, 2.8f, 2.8f, M_WRAP, sd);
        ellipse(im, 47 + wide, 42 - sw, 2.8f, 2.8f, M_WRAP, sd);
    }
    // hood and bandaged face
    if (type == 1) tri(im, 23, headY - 2, 41, headY - 2, 32, headY - 15, robe, 1.0f, sd);  // tall hood
    ellipse(im, 32, headY, 9, 10, robe, sd);
    ellipse(im, 32, headY + 2, 5.5f, 6.5f, M_WRAP, sd);
    int eye = type == 1 ? M_GLOW_P : (type == 2 ? M_GLOW_G : M_EYE_B);
    for (int dx = 0; dx < 2; dx++) {
        matPix(im, 29 + dx, (int)headY + 1, eye, 1, sd);
        matPix(im, 34 + dx, (int)headY + 1, eye, 1, sd);
    }
    if (pose == 2) ellipse(im, 32, headY + 5.5f, 2, 1.8f, M_DARK, sd, 0.3f);
    else for (int x = 30; x <= 34; x++) im.set(x, (int)headY + 5, 0.1f, 0.08f, 0.07f);
    outline(im, 0.04f, 0.03f, 0.03f);
    return im;
}

// radial band (r0..r1) of material m; thr < 0 fills it solid, otherwise only where rnd > thr (sparkle)
inline void annulus(Img& im, float cx, float cy, float r0, float r1, int m, float thr, int seed, float shade = 1.0f) {
    for (int y = (int)(cy - r1) - 1; y <= (int)(cy + r1) + 1; y++)
        for (int x = (int)(cx - r1) - 1; x <= (int)(cx + r1) + 1; x++) {
            float d = std::sqrt((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy));
            if (d >= r0 && d <= r1 && (thr < 0 || rnd(x, y, seed + 5) > thr)) matPix(im, x, y, m, shade, seed);
        }
}

// Our Lady Abbess (chapel boss). pose 0/1 glide (hem sways left, then right),
// 2 staff strike (staff swung diagonally across the body), 3 curse (glowing hand raised).
inline Img abbess(int pose) {
    Img im;
    const int sd = 1700;
    const bool strike = pose == 2, cast = pose == 3;
    const float sw = pose == 0 ? -2.0f : (pose == 1 ? 2.0f : (pose == 2 ? 1.0f : 0.0f));
    // back hair, falling behind the shoulders
    ellipse(im, 32, 19, 10, 12, M_HAIR, sd, 1.0f);
    ellipse(im, 23, 36, 5, 16, M_HAIR, sd, 1.0f);
    ellipse(im, 41, 36, 5, 16, M_HAIR, sd, 1.0f);
    // high collar behind the neck
    tri(im, 24, 31, 40, 31, 32, 22, M_GOWN_DK, 0.9f, sd);
    // shoulders, fitted bodice, dark stomacher with gold trim
    ellipse(im, 32, 33, 9.5f, 3.5f, M_GOWN, sd, 1.0f);
    ellipse(im, 32, 37, 7.5f, 7.5f, M_GOWN, sd, 0.95f);
    tri(im, 28, 31, 36, 31, 32, 44, M_GOWN_DK, 0.85f, sd);
    line(im, 32, 31, 32, 44, 1.2f, 1.2f, M_GOLD, 0.9f, sd);
    line(im, 25, 31, 39, 31, 1.2f, 1.2f, M_GOLD, 1.0f, sd);
    // long flowing skirt; the hem sways with the glide
    tri(im, 26, 44, 38, 44, 50 + sw, 62, M_GOWN, 0.9f, sd);
    tri(im, 26, 44, 50 + sw, 62, 14 + sw, 62, M_GOWN, 0.72f, sd);
    tri(im, 30, 44, 34, 44, 32 + sw * 0.5f, 62, M_GOWN_DK, 0.8f, sd);
    line(im, 30, 48, 22 + sw, 61, 1, 1, M_GOWN_DK, 0.7f, sd);
    line(im, 14 + sw, 61, 50 + sw, 61, 1.6f, 1.6f, M_GOLD, 0.9f, sd);
    line(im, 26, 44, 38, 44, 2, 2, M_GOLD, 0.9f, sd);
    // neck
    line(im, 32, 25, 32, 30, 3, 3, M_SKIN_PALE, 1.0f, sd);
    // arms and staff. Staff hand is viewer's left, free hand is viewer's right.
    const float slx = strike ? 18 : 16, sly = strike ? 46 : 43;
    float frx = 46.5f, fry = 46;
    if (strike) { frx = 50; fry = 38; }
    if (cast) { frx = 51; fry = 14; }
    if (cast) line(im, 40, 33, 50, 18, 5, 4, M_GOWN, 1.0f, sd);
    else line(im, 40, 33, frx - 1, fry - 3, 5, 4, M_GOWN, 1.0f, sd);
    line(im, 24, 33, slx + 1, sly - 2, 5, 4, M_GOWN, 1.0f, sd);
    if (strike) {
        line(im, 56, 5, 8, 57, 1.6f, 1.6f, M_GOLD, 0.9f, sd);
        annulus(im, 56, 5, 2.5f, 4.2f, M_GOLD, -1, sd);
    } else {
        line(im, 16, 62, 16, 7, 1.6f, 1.6f, M_GOLD, 0.9f, sd);
        annulus(im, 16, 6, 2.5f, 4.2f, M_GOLD, -1, sd);
    }
    ellipse(im, slx, sly, 2.1f, 2.5f, M_SKIN_PALE, sd, 1.0f);
    if (cast) {  // purple curse glow around the raised hand
        annulus(im, frx, fry, 4.0f, 9.0f, M_GLOW_P, 0.4f, sd);
        ellipse(im, frx, fry, 4.0f, 4.0f, M_GLOW_P, sd, 1.0f);
    }
    ellipse(im, frx, fry, 2.1f, 2.5f, M_SKIN_PALE, sd, 1.0f);
    // head: pale face under dark hair, almond eyes, dark red lips
    ellipse(im, 32, 17, 6, 7.5f, M_SKIN_PALE, sd, 1.0f);
    ellipse(im, 32, 10, 7.5f, 4.8f, M_HAIR, sd, 1.0f);
    line(im, 25.5f, 14, 25, 27, 2.5f, 2, M_HAIR, 1.0f, sd);
    line(im, 38.5f, 14, 39, 27, 2.5f, 2, M_HAIR, 1.0f, sd);
    line(im, 28, 15, 31, 14.5f, 0.8f, 0.8f, M_HAIR, 1.0f, sd);
    line(im, 33, 14.5f, 36, 15, 0.8f, 0.8f, M_HAIR, 1.0f, sd);
    im.set(29, 17, 0.05f, 0.03f, 0.04f); im.set(30, 17, 0.05f, 0.03f, 0.04f);
    im.set(34, 17, 0.05f, 0.03f, 0.04f); im.set(35, 17, 0.05f, 0.03f, 0.04f);
    im.set(32, 19, 0.78f, 0.62f, 0.58f);
    ellipse(im, 32, 21.5f, 2, 1.1f, M_LIPS, sd, 1.0f);
    outline(im, 0.06f, 0.02f, 0.03f);
    return im;
}

// The Abcess: the same woman after the morph, hunched and rotting. pose 0/1 lurch
// (lean and arms alternate), 2 hellfire from both hands, 3 poison breath from the jaw.
inline Img abcess(int pose) {
    Img im;
    const int sd = 2100;
    const int lean = pose == 0 ? -2 : (pose == 1 ? 2 : 0);
    const int hx = 33 + lean, hy = 22;   // head sunk and hung forward
    const int tx = 32 + lean;            // hunched torso centre
    const int sw = pose == 2 ? 1 : lean / 2;
    // matted hair hanging over the back and shoulders
    ellipse(im, hx, hy - 2, 10, 11, M_HAIR, sd, 1.0f);
    line(im, hx - 7, hy, hx - 10, hy + 15, 3, 2, M_HAIR, 1.0f, sd);
    line(im, hx + 7, hy, hx + 10, hy + 13, 3, 2, M_HAIR, 1.0f, sd);
    // hunched shoulders and rotting torso
    ellipse(im, tx, 30, 10, 5, M_ROT, sd, 0.85f);
    ellipse(im, tx, 38, 8, 8, M_ROT, sd, 1.0f);
    // exposed ribcage
    line(im, tx, 33, tx, 44, 1.2f, 1.2f, M_BONE, 1.0f, sd);
    for (int k = 0; k < 4; k++) {
        line(im, tx, 34 + k * 3, tx - 6, 36 + k * 3, 1, 1, M_BONE, 1.0f, sd);
        line(im, tx, 34 + k * 3, tx + 6, 36 + k * 3, 1, 1, M_BONE, 1.0f, sd);
    }
    // gown torn into rags
    tri(im, tx - 8, 30, tx - 1, 31, tx - 10, 46, M_GOWN_DK, 0.7f, sd);
    tri(im, tx + 8, 31, tx + 3, 33, tx + 11, 42, M_GOWN, 0.55f, sd);
    tri(im, tx - 2, 40, tx + 3, 40, tx + 1, 47, M_GOWN, 0.5f, sd);
    // neck, thick and sagging
    line(im, hx - 1, hy + 5, tx, 30, 4, 5, M_ROT, 0.9f, sd);
    // skirt, dark and tattered
    tri(im, tx - 6, 44, tx + 6, 44, tx + 16 + sw, 62, M_GOWN_DK, 0.7f, sd);
    tri(im, tx - 6, 44, tx + 16 + sw, 62, tx - 16 + sw, 62, M_GOWN_DK, 0.55f, sd);
    for (int x = 0; x < 64; x++)
        if (rnd(x, 0, sd) > 0.6f)
            for (int y = 58 + (int)(rnd(x, 1, sd) * 4); y < 64; y++) im.set(x, y, 0, 0, 0, 0, 0);
    // head: sunken sickly eyes under a matted fringe
    ellipse(im, hx, hy, 6, 7, M_ROT, sd, 1.0f);
    ellipse(im, hx - 3, hy - 1, 2.2f, 1.6f, M_DARK, sd, 0.3f);
    ellipse(im, hx + 3, hy - 1, 2.2f, 1.6f, M_DARK, sd, 0.3f);
    ellipse(im, hx, hy - 6, 7.5f, 3.5f, M_HAIR, sd, 1.0f);
    line(im, hx - 5, hy - 3, hx - 6, hy + 7, 1.5f, 1, M_HAIR, 1.0f, sd);
    line(im, hx + 5, hy - 3, hx + 6, hy + 4, 1.5f, 1, M_HAIR, 1.0f, sd);
    matPix(im, hx - 3, hy - 1, M_EYE_SICK, 1, sd); matPix(im, hx - 2, hy - 1, M_EYE_SICK, 1, sd);
    matPix(im, hx + 2, hy - 1, M_EYE_SICK, 1, sd); matPix(im, hx + 3, hy - 1, M_EYE_SICK, 1, sd);
    // jaw: slack mouth dribbling goo, or gaping for the breath
    float lx, ly, rx, ry;
    if (pose == 2) { lx = 17; ly = 36; rx = 47; ry = 36; }
    else if (pose == 1) { lx = 18; ly = 42; rx = 51; ry = 54; }
    else if (pose == 3) { lx = 16; ly = 50; rx = 48; ry = 52; }
    else { lx = 14; ly = 54; rx = 50; ry = 44; }
    if (pose == 3) {
        ellipse(im, hx, hy + 5, 3.5f, 3, M_DARK, sd, 0.2f);
        for (int x = hx - 2; x <= hx + 2; x++) matPix(im, x, hy + 3, M_BONE, 1, sd);
    } else {
        for (int x = hx - 2; x <= hx + 2; x++) im.set(x, hy + 4, 0.10f, 0.12f, 0.05f);
        line(im, hx, hy + 5, hx, hy + 10, 1.4f, 1.0f, M_GOO, 1.0f, sd);
        ellipse(im, hx, hy + 10.5f, 1.2f, 1.6f, M_GOO, sd, 1.0f);
    }
    // arms
    line(im, tx - 8, 33, lx, ly, 5, 4, M_ROT, 0.95f, sd);
    line(im, tx + 8, 33, rx, ry, 5, 4, M_ROT, 0.95f, sd);
    // goo dripping down the arms and off the hands
    float mlx = (tx - 8 + lx) * 0.5f, mly = (33 + ly) * 0.5f;
    float mrx = (tx + 8 + rx) * 0.5f, mry = (33 + ry) * 0.5f;
    line(im, mlx, mly, mlx - 0.5f, mly + 6, 1.2f, 1.0f, M_GOO, 1.0f, sd);
    ellipse(im, mlx - 0.5f, mly + 6.8f, 1.1f, 1.5f, M_GOO, sd, 1.0f);
    line(im, mrx, mry, mrx + 0.5f, mry + 6, 1.2f, 1.0f, M_GOO, 1.0f, sd);
    ellipse(im, mrx + 0.5f, mry + 6.8f, 1.1f, 1.5f, M_GOO, sd, 1.0f);
    ellipse(im, lx, ly, 2.4f, 2.6f, M_ROT, sd, 1.0f);
    ellipse(im, rx, ry, 2.4f, 2.6f, M_ROT, sd, 1.0f);
    line(im, lx, ly + 2, lx, ly + 8, 1.3f, 1.0f, M_GOO, 1.0f, sd);
    ellipse(im, lx, ly + 8.6f, 1.2f, 1.6f, M_GOO, sd, 1.0f);
    line(im, rx, ry + 2, rx + 1, ry + 7, 1.3f, 1.0f, M_GOO, 1.0f, sd);
    ellipse(im, rx + 1, ry + 7.6f, 1.2f, 1.6f, M_GOO, sd, 1.0f);
    if (pose == 2) {  // hellfire: flames around each hand
        for (int h = 0; h < 2; h++) {
            float cx = h == 0 ? lx : rx, cy = h == 0 ? ly : ry;
            tri(im, cx - 2.5f, cy - 1, cx + 2.5f, cy - 1, cx, cy - 9, M_FLAME, 1.0f, sd);
            tri(im, cx - 1, cy - 2.5f, cx - 1, cy + 2.5f, cx - 8, cy, M_FLAME, 0.9f, sd);
            tri(im, cx + 1, cy - 2.5f, cx + 1, cy + 2.5f, cx + 8, cy, M_FLAME, 0.9f, sd);
            tri(im, cx - 2, cy + 1, cx + 2, cy + 1, cx, cy + 6, M_FLAME, 0.85f, sd);
            ellipse(im, cx, cy, 2.2f, 2.2f, M_FLAME2, sd, 1.0f);
        }
    }
    if (pose == 3) {  // poison breath pouring from the mouth
        const float fx = (float)hx, fy = (float)hy;
        const float bl[4][3] = { { fx + 6, fy + 9, 2.2f }, { fx + 10, fy + 14, 2.8f }, { fx + 12, fy + 20, 3.2f }, { fx + 9, fy + 25, 2.6f } };
        for (int i = 0; i < 4; i++) {
            ellipse(im, bl[i][0], bl[i][1], bl[i][2], bl[i][2], M_GLOW_G, sd, 1.0f);
            annulus(im, bl[i][0], bl[i][1], bl[i][2], bl[i][2] + 2.0f, M_GLOW_G, 0.5f, sd);
        }
    }
    outline(im, 0.03f, 0.05f, 0.03f);
    return im;
}

// sealed reliquary on a stone pedestal; the glowing heart is what it holds
inline Img reliquary() {
    Img im;
    const int sd = 77;
    for (int y = 34; y < 64; y++)
        for (int x = 25; x <= 39; x++) matPix(im, x, y, M_STONE, 0.8f + 0.3f * (1 - std::fabs(x - 32) / 8.0f), sd);
    for (int x = 21; x <= 43; x++) { for (int y = 58; y < 64; y++) matPix(im, x, y, M_STONE, 0.75f, sd); for (int y = 33; y < 36; y++) matPix(im, x, y, M_STONE, 1.0f, sd); }
    for (int y = 14; y <= 33; y++)
        for (int x = 18; x <= 46; x++) {
            bool frame = x < 21 || x > 43 || y < 17 || y > 30;
            if (frame) matPix(im, x, y, M_GOLD, 1.0f - (y - 14) * 0.015f, sd);
            else {
                float d = std::sqrt((x - 32.f) * (x - 32.f) + (y - 23.5f) * (y - 23.5f));
                float g = c01(1 - d / 9);
                im.set(x, y, 0.08f + 0.9f * g, 0.1f + 0.85f * g, 0.18f + 0.6f * g, g);
            }
        }
    tri(im, 16, 14, 48, 14, 32, 5, M_GOLD, 0.9f, sd);
    line(im, 32, 5, 32, -1, 1.5f, 1.5f, M_GOLD, 1.1f, sd);
    line(im, 29, 1, 35, 1, 1.5f, 1.5f, M_GOLD, 1.1f, sd);
    outline(im, 0.08f, 0.06f, 0.02f);
    return im;
}

inline Img chapelWall(int seed) {
    Img im(128, 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float u = x / 128.f, v = y / 128.f;
            float n = fbm(u, v, 8, 8, seed), st = fbm(u, v, 16, 2, seed + 4);
            float g = 0.40f + 0.12f * n - 0.12f * st;
            float r = g, gg = g * 0.96f, b = g * 0.88f;
            float flake = fbm(u, v, 4, 4, seed + 9);
            if (flake > 0.6f) {  // plaster fallen away: bricks show through
                int row = y / 8, off = (row % 2) * 8, lx = (x + off) % 16, ly = y % 8;
                float bt = 0.30f + 0.08f * rnd((x + off) / 16, row, seed);
                r = bt * 1.1f; gg = bt * 0.75f; b = bt * 0.6f;
                if (lx == 0 || ly == 0) { r = gg = b = 0.12f; }
            }
            if (std::fabs(fbm(u, v, 6, 6, seed + 13) - 0.5f) < 0.012f) { r *= 0.45f; gg *= 0.45f; b *= 0.45f; }  // cracks
            im.set(x, y, r, gg, b);
        }
    return im;
}

// a wall bay with a tall stained-glass window (stretched over the wall's full height)
inline Img stainedWall(int seed) {
    Img im = chapelWall(seed);
    const float pal[6][3] = {{0.75f, 0.12f, 0.12f}, {0.15f, 0.25f, 0.8f}, {0.85f, 0.65f, 0.15f}, {0.2f, 0.6f, 0.25f}, {0.5f, 0.2f, 0.7f}, {0.2f, 0.55f, 0.75f}};
    for (int y = 10; y < 116; y++)
        for (int x = 40; x < 88; x++) {
            float ax = std::fabs(x - 63.5f);
            float topY = 12 + (ax / 24.0f) * (ax / 24.0f) * 22;
            if (ax > 24 || y < topY) continue;
            bool frame = ax > 21 || y < topY + 3 || y > 112;
            if (frame) { im.set(x, y, 0.32f, 0.30f, 0.28f); continue; }
            int cx = (x - 40) / 6, cy = (y - 10) / 7;
            bool lead = (x - 40) % 6 == 0 || (y - 10) % 7 == 0;
            if (lead) { im.set(x, y, 0.05f, 0.05f, 0.05f); continue; }
            float k = rnd(cx, cy, seed);
            if (k > 0.9f) { im.set(x, y, 0.03f, 0.03f, 0.04f); continue; }  // broken pane
            const float* c = pal[(int)(k * 6) % 6];
            float sh = 0.75f + 0.25f * rnd(x, y, seed);
            im.set(x, y, c[0] * sh, c[1] * sh, c[2] * sh, 0.55f);
        }
    return im;
}

inline Img beams(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 2, 16, seed);
            float g = 0.55f + 0.5f * n;
            float r = 0.20f * g, gg = 0.13f * g, b = 0.08f * g;
            if (x % 8 == 0) { r *= 0.5f; gg *= 0.5f; b *= 0.5f; }
            if (y < 14) { float t = 0.7f + 0.3f * fbm(u, v, 16, 2, seed + 3); r = 0.26f * t; gg = 0.17f * t; b = 0.10f * t; if (y == 0 || y == 13) { r *= 0.5f; gg *= 0.5f; b *= 0.5f; } }
            im.set(x, y, r, gg, b);
        }
    return im;
}

inline Img tiles(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            bool dark = ((x / 16) + (y / 16)) % 2;
            float n = fbm(u, v, 8, 8, seed);
            float g = dark ? 0.16f + 0.08f * n : 0.42f + 0.12f * n;
            float r = g, gg = g * 0.97f, b = g * 0.92f;
            if (x % 16 == 0 || y % 16 == 0) { r = gg = b = 0.08f; }
            if (std::fabs(fbm(u, v, 4, 4, seed + 2) - 0.5f) < 0.015f) { r *= 0.5f; gg *= 0.5f; b *= 0.5f; }
            float dirt = fbm(u, v, 4, 4, seed + 7);
            if (dirt > 0.6f) { float k = c01((dirt - 0.6f) * 4); r = lerpf_(r, 0.15f, k); gg = lerpf_(gg, 0.12f, k); b = lerpf_(b, 0.09f, k); }
            im.set(x, y, r, gg, b);
        }
    return im;
}

inline Img woodPlanks(int seed) {
    Img im;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float u = x / 64.f, v = y / 64.f;
            float n = fbm(u, v, 2, 16, seed + y / 16);
            float g = 0.5f + 0.6f * n;
            float r = 0.30f * g, gg = 0.19f * g, b = 0.10f * g;
            if (y % 16 == 0) { r *= 0.4f; gg *= 0.4f; b *= 0.4f; }
            im.set(x, y, r, gg, b);
        }
    return im;
}

inline Img glow(int size = 32) {
    Img im(size, size);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            float dx = (x + 0.5f) / size * 2 - 1, dy = (y + 0.5f) / size * 2 - 1;
            float d = std::sqrt(dx * dx + dy * dy);
            float a = c01(1 - d);
            a = a * a;
            im.set(x, y, a, a, a, 0, a);
        }
    return im;
}

} // namespace gen
