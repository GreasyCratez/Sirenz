// sz_dsp.h - small tools for Sirenz and its thirty-two siren cards. SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace sz {

constexpr float kPi = 3.14159265358979f;
inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
inline float fin(float x) { return std::isfinite(x) ? x : 0.0f; }

// 2^x from a polynomial: no library call per sample. Error under 0.01 cent in the range used here.
inline float fexp2(float x) {
    x = clampf(x, -40.0f, 40.0f);
    int i = int(x); if (float(i) > x) i--;
    const float f = x - float(i);
    const float p = 0.99999994f + f * (0.69315308f + f * (0.24015361f + f * (0.05582632f + f * (0.00898934f + f * 0.00187757f))));
    uint32_t u = uint32_t(127 + i) << 23; float s; std::memcpy(&s, &u, 4);
    return p * s;
}
// a saturator that is straight near zero and never passes 1
inline float soft(float x) { x = clampf(x, -3.0f, 3.0f); return x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }

struct Noise {
    uint32_t s = 0x1234567;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(int32_t(s)) * (1.0f / 2147483648.0f); }
};

inline float polyblep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
inline float polyblamp(float t, float dt) {
    if (t < dt) { t = t / dt - 1.0f; return -1.0f / 3.0f * t * t * t; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt + 1.0f; return 1.0f / 3.0f * t * t * t; }
    return 0.0f;
}
inline float wrap1(float x) { return x >= 1.0f ? x - 1.0f : x; }

// Tables built once in the plugin's constructor.
struct Tables {
    float sine[2049];
    float warp[65];       // the 555 law: how a straight control voltage bends the pitch (0 = low note, 1 = high note)
    float duty[97];       // the 555 law: how wide the pulse is at a pitch ratio (log2 from -1.5 to +1.5 around the card)
    static float f555(float k, float* d) {
        const float th = 9700.0f * 1e-7f * std::log((1.0f - 0.5f * k) / (1.0f - k)), tl = 5000.0f * 1e-7f * 0.69314718f;
        if (d) *d = th / (th + tl);
        return 1.0f / (th + tl);
    }
    Tables() {
        for (int i = 0; i <= 2048; i++) sine[i] = std::sin(2.0f * kPi * float(i) / 2048.0f);
        const float lo = std::log2(f555(0.8f, nullptr)), hi = std::log2(f555(0.3f, nullptr));
        for (int i = 0; i <= 64; i++) warp[i] = (std::log2(f555(0.8f - 0.5f * float(i) / 64.0f, nullptr)) - lo) / (hi - lo);
        const float mid = std::log2(f555(0.6667f, nullptr));
        for (int i = 0; i <= 96; i++) {
            const float want = mid + (float(i) / 96.0f) * 3.0f - 1.5f;
            float a = 0.02f, b = 0.985f;                    // higher control voltage = lower pitch
            for (int n = 0; n < 40; n++) { const float m = 0.5f * (a + b); if (std::log2(f555(m, nullptr)) > want) a = m; else b = m; }
            float d = 0.5f; f555(0.5f * (a + b), &d);
            duty[i] = clampf(d, 0.08f, 0.92f);
        }
    }
    float sin1(float ph) const { const float x = ph * 2048.0f; const int i = int(x); const float f = x - float(i); return sine[i & 2047] + (sine[(i & 2047) + 1] - sine[i & 2047]) * f; }
    float warpAt(float v) const { const float x = clampf(v, 0.0f, 1.0f) * 64.0f; int i = int(x); if (i > 63) i = 63; return warp[i] + (warp[i + 1] - warp[i]) * (x - float(i)); }
    float dutyAt(float log2r) const { const float x = clampf((log2r + 1.5f) * 32.0f, 0.0f, 95.999f); const int i = int(x); return duty[i] + (duty[i + 1] - duty[i]) * (x - float(i)); }
};

// ---- tones, sweeps and cards --------------------------------------------------------------------------------------
enum Tone { T555 = 0, TSquare, TRound, TTri, TToy, TRing };
enum Shape { SHiLo = 0, SSmooth, SWail, SUp, SDown, STri, SSine, SBurst, SToy, SOff };
enum Flag { AM = 1, ONESHOT = 2, BOOM = 4, NHIT = 8 };

struct Card {
    int tone; float hz; int shape; float rate; float depth; float chg, dis; int flags;
    float shot, shotSec, curve; float rel; float noise, ndec, nhz; float o2; int o2int; float rpitch; float cutOct;
};

// Order = panel.CARDS. hz is the low note of the sweep; rate in sweeps a second; depth in semitones.
// chg/dis: capacitor time as a part of one sweep (Smooth only). All values are our estimates from the research notes.
static const Card cards[32] = {
//   tone     hz   shape   rate depth  chg   dis  flags  shot  sec  curve  rel  noise ndec  nhz   o2  o2i rpitch cut
    {T555,   600, SSmooth, 0.8f, 12, 0.25f, 0.30f, 0,       0, 0,    0,    0.15f, 0,   0,   4000, 0,    0,  0,   0},   // Classic Wail
    {T555,   700, SUp,     3.0f, 12, 0,     0,     0,       0, 0,    0,    0.10f, 0,   0,   4000, 0,    0,  0,   0},   // Fast Whoop
    {T555,   600, SDown,   5.0f, 19, 0,     0,     0,       0, 0,    0,    0.08f, 0,   0,   4000, 0,    0,  0,   0},   // Fall Chirp
    {TSquare,650, SHiLo,   1.2f,  6, 0,     0,     0,       0, 0,    0,    0.02f, 0,   0,   4000, 0,    0,  0,   0},   // Hi-Lo
    {TSquare,650, SWail,   0.3f, 16, 0,     0,     0,       0, 0,    0,    0.30f, 0,   0,   4000, 0,    0,  0,   0},   // Patrol Wail
    {TSquare,650, SWail,   3.7f, 16, 0,     0,     0,       0, 0,    0,    0.05f, 0,   0,   4000, 0,    0,  0,   0},   // Patrol Yelp
    {TSquare,660, SHiLo,   0.9f,  5, 0,     0,     0,       0, 0,    0,    0.02f, 0,   0,   4000, 0.35f,-12,0,   0},   // Two Tone
    {TSquare,500, STri,    0.2f, 12, 0,     0,     0,       0, 0,    0,    0.50f, 0,   0,   4000, 0.3f, -12,0,   0},   // Engine Bell
    {TSquare,200, STri,    0.1f, 24, 0,     0,     0,       0, 0,    0,    2.00f, 0,   0,   4000, 0.35f, 7, -12, -1},  // Air Raid
    {TRound, 500, SSine,   6.0f,  5, 0,     0,     0,       0, 0,    0,    0.20f, 0,   0,   4000, 0,    0,  0,   0},   // Sine Wobble
    {TRound, 150, SDown,   1.0f, 24, 0,     0,     0,       0, 0,    0,    0.60f, 0,   0,   4000, 0,    0,  0,   0},   // Deep Dive
    {TRound,1000, SHiLo,   4.0f,  0, 0,     0,     AM,      0, 0,    0,    0.02f, 0,   0,   4000, 0,    0,  0,   0},   // Test Beeps
    {TSquare,1200,SOff,    1.0f,  0, 0,     0,     0,       0, 0,    0,    0.005f,0,   0,   4000, 0,    0,  0,   0},   // Morse Tap
    {TRound, 300, SUp,     9.0f, 12, 0,     0,     0,       0, 0,    0,    0.05f, 0,   0,   4000, 0,    0,  0,   0},   // Bubble
    {T555,   200, SDown,   6.0f, 46, 0,     0,     0,       0, 0,    0,    0.10f, 0,   0,   4000, 0,    0,  0,   0},   // Laser
    {TSquare,250, SOff,    1.0f,  0, 0,     0,     ONESHOT, 43, 0.15f,0.7f, 0.15f, 0,  0,   4000, 0,    0,  0,   0},   // Ray Zap
    {TSquare,120, SHiLo,  10.0f,  0, 0,     0,     AM,      0, 0,    0,    0.02f, 0.9f,0,   3000, 0,    0,  0,   0},   // Machine Gun
    {TRound, 300, SOff,    1.0f,  0, 0,     0,     ONESHOT|BOOM, 36, 1.5f, 0.35f, 0.08f, 1.0f, 0.8f, 900, 0, 0, 0, 0},  // Bomb Drop
    {TTri,   900, SSine,  12.0f,  7, 0,     0,     0,       0, 0,    0,    0.40f, 0,   0,   4000, 0.3f, 12, 0,   0},   // Saucer
    {TRing,  800, SHiLo,  45.0f, 14, 0,     0,     0,       0, 0,    0,    0.10f, 0,   0,   4000, 0,    0,  0,   0},   // Ring Scream
    {TRound,1500, SBurst,  2.3f,  9, 0,     0,     0,       0, 0,    0,    0.05f, 0,   0,   4000, 0,    0,  0,   0},   // Bird Call
    {T555,  2000, SHiLo,   8.0f, 12, 0,     0,     0,       0, 0,    0,    0.02f, 0,   0,   4000, 0,    0,  0,   0},   // Alarm Buzz
    {TSquare,400, SSmooth, 4.0f,  7, 0.15f, 0.15f, 0,       0, 0,    0,    1.50f, 0,   0,   4000, 0,    0,  24,  0},   // Riser
    {TSquare, 90, STri,    0.4f,  2, 0,     0,     0,       0, 0,    0,    0.70f, 0,   0,   4000, 0.7f, 7,  0,  -2.5f},// Foghorn
    {TRound,1800, SSine,  14.0f,  3, 0,     0,     0,       0, 0,    0,    0.20f, 0.14f,0,  5000, 0,    0,  0,   0},   // Yard Whistle
    {T555,   500, SBurst,  1.4f, 19, 0,     0,     0,       0, 0,    0,    0.10f, 0,   0,   4000, 0,    0,  0,   0},   // Double Whoop
    {TRound,1400, SOff,    1.0f,  0, 0,     0,     ONESHOT, 2, 0.05f, 1.0f, 1.20f, 0,  0,   4000, 0,    0,  0,   0},   // Sonar Ping
    {TSquare,200, SOff,    1.0f,  0, 0,     0,     ONESHOT, 30, 2.2f, 0.3f, 0.30f, 0,  0,   4000, 0.3f, -12,-12, -0.5f},// Power Down
    {T555,   400, SUp,    11.0f, 24, 0,     0,     0,       0, 0,    0,    0.05f, 0,   0,   4000, 0,    0,  0,   0},   // Tape Spin
    {TSquare, 60, SOff,    1.0f,  0, 0,     0,     ONESHOT|NHIT, 12, 0.4f, 0.5f, 1.2f, 1.0f, 1.4f, 500, 0, 0, 0, -1}, // Thunder
    {TToy,   600, STri,   0.35f, 13, 0,     0,     0,       0, 0,    0,    0.10f, 0,   0,   4000, 0,    0,  0,   0},   // Toy Patrol
    {TSquare,110, SOff,    1.0f,  0, 0,     0,     0,       0, 0,    0,    0.40f, 0,   0,   4000, 0.9f, 7,  0,   -1.5f},// Low Horn
};

}  // namespace sz
