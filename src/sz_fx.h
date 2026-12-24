// sz_fx.h - what comes after the siren: speaker, tape echo, spring tank, Big Knob. SPDX-License-Identifier: MIT
#pragma once
#include "sz_dsp.h"
#include <vector>

namespace sz {

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    // kind: 0 high-pass, 1 low-pass, 2 peak
    void set(int kind, float sr, float hz, float q, float db = 0) {
        const float w = 2.0f * kPi * clampf(hz, 20.0f, sr * 0.45f) / sr, c = std::cos(w), s = std::sin(w), al = s / (2.0f * q);
        float a0;
        if (kind == 0) { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
        else if (kind == 1) { b0 = (1 - c) / 2; b1 = 1 - c; b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
        else { const float A = std::pow(10.0f, db / 40.0f); b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
    }
    float run(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void clear() { z1 = z2 = 0; }
};

// Five boxes to shout out of. Each is three filters and a little overload.
struct Speaker {
    Biquad f[3]; int type = -1; float sr = 0, mix = 0;
    void set(int t, float rate) {
        if (t == type && rate == sr) return;
        if (rate != sr || t != type) { for (auto& q : f) q.clear(); mix = 0; }
        type = t; sr = rate;
        switch (t) {
            case 1: f[0].set(0, sr, 450, 0.8f); f[1].set(2, sr, 1800, 1.4f, 7); f[2].set(1, sr, 5200, 0.7f); break;
            case 2: f[0].set(2, sr, 110, 0.9f, 9); f[1].set(2, sr, 500, 0.8f, 4); f[2].set(1, sr, 2400, 0.8f); break;
            case 3: f[0].set(0, sr, 320, 0.7f); f[1].set(2, sr, 1100, 1.0f, 3); f[2].set(1, sr, 3200, 0.9f); break;
            case 4: f[0].set(0, sr, 700, 1.1f); f[1].set(2, sr, 1500, 2.0f, 9); f[2].set(1, sr, 3400, 1.0f); break;
            default: break;
        }
    }
    void process(float* x, int n) {
        if (type <= 0) return;
        for (int i = 0; i < n; i++) {
            float y = f[2].run(f[1].run(f[0].run(x[i])));
            if (type == 3) y = 0.75f * soft(y * 2.2f + 0.25f * y * y);
            else if (type == 4) y = 0.55f * clampf(y * 2.0f, -1.0f, 1.0f);
            else if (type == 1) y *= 0.9f;
            mix = std::min(1.0f, mix + 1.0f / 256.0f);
            x[i] += (y - x[i]) * mix;
        }
    }
};

// A tape echo with two lines (for the ping), a second head, and filters and saturation inside the loop.
struct Echo {
    static constexpr int kSize = 1 << 19, kMask = kSize - 1;
    std::vector<float> a, b;
    int w = 0, wipe = 0;
    float sr = 44100, d = 20000, lpA = 0, lpB = 0, hpA = 0, hpB = 0;
    float wowP = 0, flutP = 0, wowV = 0, flutV = 0, mod = 0;
    // settings, smoothed here
    float target = 20000, fb = 0.5f, send = 0, ping = 0, head2 = 0, ret = 0.8f, sat = 0.4f;
    float fbS = 0.5f, sendS = 0, pingS = 0, head2S = 0, retS = 0.8f, satS = 0.4f;
    float loK = 0.3f, hiK = 0.03f, glideTau = 0.3f, wow = 0.3f, flut = 0.3f, noise = 0;
    Noise rng;
    Echo() : a(kSize, 0.0f), b(kSize, 0.0f) {}
    void reset(float rate) {
        sr = rate; std::fill(a.begin(), a.end(), 0.0f); std::fill(b.begin(), b.end(), 0.0f);
        w = 0; wipe = 0; lpA = lpB = hpA = hpB = 0; snap();
    }
    void snap() { d = target; fbS = fb; sendS = send; pingS = ping; head2S = head2; retS = ret; satS = sat; }
    void silence() { wipe = kSize; }
    float read(const std::vector<float>& buf, float delay) const {
        const float pos = float(w) - clampf(delay, 4.0f, float(kSize - 8));
        int i = int(pos); if (float(i) > pos) i--;
        const float f = pos - float(i);
        const float x0 = buf[(i - 1) & kMask], x1 = buf[i & kMask], x2 = buf[(i + 1) & kMask], x3 = buf[(i + 2) & kMask];
        const float c1 = 0.5f * (x2 - x0), c2 = x0 - 2.5f * x1 + 2 * x2 - 0.5f * x3, c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
        return ((c3 * f + c2) * f + c1) * f + x1;
    }
    void process(const float* in, float* l, float* r, int n, const Tables& t) {
        if (wipe > 0) {                                // all sound off: the tape is wiped a piece at a time, silently
            const int step = 4096, at = kSize - wipe;
            std::memset(&a[at], 0, step * sizeof(float)); std::memset(&b[at], 0, step * sizeof(float));
            wipe -= step; lpA = lpB = hpA = hpB = 0;
            for (int i = 0; i < n; i++) l[i] = r[i] = 0;
            return;
        }
        const float dK = 1.0f - std::exp(-1.0f / (glideTau * sr)), sk = 1.0f - std::exp(-1.0f / (0.01f * sr));
        const float drv = 1.0f + satS * 2.0f, idrv = 1.0f / drv;
        for (int i = 0; i < n; i++) {
            d += (target - d) * dK;
            fbS += (fb - fbS) * sk; sendS += (send - sendS) * sk; pingS += (ping - pingS) * sk;
            head2S += (head2 - head2S) * sk; retS += (ret - retS) * sk; satS += (sat - satS) * sk;
            wowP += 0.72f / sr; if (wowP >= 1) wowP -= 1;
            flutP += 6.6f / sr; if (flutP >= 1) flutP -= 1;
            mod = t.sin1(wowP) * wow * 0.0022f * sr + t.sin1(flutP) * flut * 0.00016f * sr;
            const float dd = d + mod;
            float ya = read(a, dd), yb = read(b, dd);
            const float ha = read(a, dd * 0.62f), hb = read(b, dd * 0.62f);
            // filters inside the loop
            lpA += (ya - lpA) * loK; lpB += (yb - lpB) * loK;
            hpA += (lpA - hpA) * hiK; hpB += (lpB - hpB) * hiK;
            const float fa = lpA - hpA, fbv = lpB - hpB;
            const float p = pingS;
            const float n0 = noise > 0 ? rng.next() * noise : 0.0f;
            float sa = in[i] * sendS + fbS * (fa * (1 - p) + fbv * p + ha * head2S * 0.25f) + n0;
            float sb = in[i] * sendS * (1 - p) + fbS * (fbv * (1 - p) + fa * p + hb * head2S * 0.25f) + n0;
            a[w & kMask] = fin(soft(sa * drv) * idrv);
            b[w & kMask] = fin(soft(sb * drv) * idrv);
            w = (w + 1) & kMask;
            l[i] = (fa + ha * head2S * 0.7f) * retS;
            r[i] = (fbv + hb * head2S * 0.55f) * retS;
        }
    }
};

// Two springs: a delay and a chain of all-passes in a loop, so every echo arrives as a chirp and smears further each time.
struct Spring {
    static constexpr int kStages = 40, kSize = 1 << 14, kMask = kSize - 1;
    float line[2][kSize] = {}, x1[2][kStages] = {}, y1[2][kStages] = {};
    int w = 0, len[2] = {1400, 1700};
    float lp[2] = {}, hp = 0, sr = 44100, g[2] = {0.5f, 0.5f}, tone = 0.3f, send = 0, sendS = 0, hpK = 0.02f;
    float kickEnv = 0, kickPh = 0, kickLevel = 0.6f;
    Noise rng;
    void reset(float rate) {
        sr = rate; std::memset(line, 0, sizeof line); std::memset(x1, 0, sizeof x1); std::memset(y1, 0, sizeof y1);
        lp[0] = lp[1] = hp = 0; w = 0; sendS = send; kickEnv = 0;
        len[0] = std::min(kSize - 1, int(0.0327f * sr)); len[1] = std::min(kSize - 1, int(0.0411f * sr));
        hpK = 1.0f - std::exp(-2.0f * kPi * 190.0f / sr);
    }
    void set(float decay, float tone01) {
        for (int c = 0; c < 2; c++) { const float loop = (float(len[c]) + kStages * 2.2f) / sr; g[c] = std::pow(10.0f, -3.0f * loop / clampf(decay, 0.5f, 5.0f)); }
        tone = 1.0f - std::exp(-2.0f * kPi * clampf(1200.0f + 4500.0f * tone01, 500.0f, sr * 0.4f) / sr);
    }
    void kick() { kickEnv = 1.0f; kickPh = 0; }
    void process(const float* l, const float* r, float* outL, float* outR, int n, const Tables& t) {
        const float sk = 1.0f - std::exp(-1.0f / (0.02f * sr)), kk = std::exp(-1.0f / (0.035f * sr));
        for (int i = 0; i < n; i++) {
            sendS += (send - sendS) * sk;
            float in = (l[i] + r[i]) * 0.5f * sendS;
            if (kickEnv > 1e-4f) {
                kickPh += 95.0f / sr; if (kickPh >= 1) kickPh -= 1;
                in += (t.sin1(kickPh) * 0.8f + rng.next() * 0.5f) * kickEnv * kickLevel;
                kickEnv *= kk;
            }
            hp += (in - hp) * hpK; in -= hp;
            float out[2];
            for (int c = 0; c < 2; c++) {
                float y = line[c][(w - len[c]) & kMask];
                for (int s = 0; s < kStages; s++) {
                    const float z = 0.62f * y + x1[c][s] - 0.62f * y1[c][s];
                    x1[c][s] = y; y1[c][s] = z; y = z;
                }
                lp[c] += (y - lp[c]) * tone;
                out[c] = lp[c];
                line[c][w & kMask] = fin(clampf(in * 0.8f + lp[c] * g[c] * (c ? -1.0f : 1.0f), -2.0f, 2.0f));
            }
            w = (w + 1) & kMask;
            outL[i] = out[0]; outR[i] = out[1];
        }
    }
};

// The Big Knob: a high-pass of 18 dB an octave on everything, in steps, that never clicks.
struct BigKnob {
    float sr = 44100, oct = 6, wantOct = 6, mix = 0, wantMix = 0;
    float z[2] = {}, s1[2] = {}, s2[2] = {};
    void reset(float rate) { sr = rate; z[0] = z[1] = s1[0] = s1[1] = s2[0] = s2[1] = 0; oct = wantOct; mix = wantMix; }
    void set(int step) {
        static const float hz[] = {70, 70, 110, 170, 260, 410, 650, 1000, 1600, 2500, 4000, 7500};
        wantMix = step > 0 ? 1.0f : 0.0f;
        wantOct = std::log2(hz[std::min(11, std::max(0, step))]);
    }
    void process(float* l, float* r, int n) {
        if (mix < 1e-4f && wantMix == 0.0f) { z[0] = z[1] = s1[0] = s1[1] = s2[0] = s2[1] = 0; oct = wantOct; return; }
        oct += (wantOct - oct) * clampf(float(n) / (0.015f * sr), 0.0f, 1.0f);
        const float g = std::tan(kPi * clampf(fexp2(oct), 30.0f, sr * 0.45f) / sr), damp = 1.0f;
        const float a1 = 1.0f / (1.0f + g * (g + damp)), a2 = g * a1, a3 = g * a2, k1 = g / (1.0f + g);
        const float mk = 1.0f - std::exp(-1.0f / (0.008f * sr));
        float* ch[2] = {l, r};
        const float m0 = mix;
        float m = m0;
        for (int c = 0; c < 2; c++) {
            float* x = ch[c]; m = m0;
            for (int i = 0; i < n; i++) {
                m += (wantMix - m) * mk;
                const float v = (x[i] - z[c]) * k1, low = v + z[c]; z[c] = low + v;
                const float h = x[i] - low;                                   // one pole
                const float v3 = h - s2[c], v1 = a1 * s1[c] + a2 * v3, v2 = s2[c] + a2 * s1[c] + a3 * v3;
                s1[c] = 2 * v1 - s1[c]; s2[c] = 2 * v2 - s2[c];
                x[i] += (h - damp * v1 - v2 - x[i]) * m;                      // and two more
            }
        }
        mix = m;
    }
};

}  // namespace sz
