// sz_siren.h - one siren. SPDX-License-Identifier: MIT
//
// A sweep (the slow oscillator) bends the pitch of one or two band-limited oscillators, sample by sample; a shot envelope
// can throw the pitch on top; noise has its own decay; a low-pass closes the voice. Nothing here allocates.
#pragma once
#include "sz_dsp.h"

namespace sz {

// What the panel says, worked out once per tick (16 samples) by the plugin and shared by every siren.
struct Ctl {
    float sr = 44100;
    int tone = -1, shape = -1; bool flip = false;
    float rateMul = 1, depthMul = 1, syncHz = 0, speed = 1;
    float semis = 0;                   // pitch knob, transpose, fine, bend, wheel, drift
    float colour = 0, glide = 0, sag = 0, first = 0.5f, attack = 0.002f;
    float o2level = 0, o2int = 0, o2det = 0, jitter = 0;
    float noise = 0, ndecay = 0.5f, ntone = 0.55f, toystep = 2;
    float cutoff = 0.9f, reso = 0.15f, charge = 0, disch = 0;
    float shot = 0, stimeMul = 1, scurve = 0, repeatHz = 0, decayMul = 1, rfilter = 0, rpitch = 0;
    bool restart = true;
};

struct Voice {
    bool on = false, gate = false;
    int id = -1, card = 0;
    float note = 0, pitch = 0;         // semitones above the card's own note (glided)
    float vel = 1, level = 1, depthVel = 1;
    unsigned age = 0;
    float lph = 0, lfoV = 0, cap = 0, smoothV = 0; bool firstCycle = true;
    float shotPos = 1, repPhase = 0, shotAmt = 0, shotLen = 0.3f, shotCurve = 0; bool shotOnly = false, boomed = false;
    float env = 0, relPos = 0, nenv = 0, sagEnv = 0, amp = 0;
    float p1 = 0, p2 = 0, p3 = 0, toyHold = 0, toyVal = 0;
    float n1 = 0, n2 = 0, s1 = 0, s2 = 0;
    float jit = 0, jitTarget = 0; int jitWait = 0;
    float rateHz = 1;                  // for the beacon
    Noise rng;

    void start(const Ctl& c, int card_, float semis, float v, float velAmt, bool retrigger, float lfoFree) {
        const bool cold = !on;
        on = true; gate = true; card = card_; note = semis; boomed = false; shotOnly = false;
        vel = v; level = 1.0f - velAmt * (1.0f - v) * 0.8f; depthVel = 1.0f - velAmt * (1.0f - v) * 0.5f;
        if (cold) { pitch = semis; env = 0; p1 = 0; p2 = 0.25f; p3 = 0.5f; s1 = s2 = n1 = n2 = 0; smoothV = 0; amp = 0; }
        if (c.glide <= 0) pitch = semis;
        if (retrigger || cold) {
            if (c.restart) { lph = 0; cap = 0; firstCycle = true; } else { lph = lfoFree; firstCycle = false; }
            shotPos = 0; repPhase = 0; sagEnv = 1; relPos = 0; toyHold = 0;
            const Card& k = cards[card];
            nenv = (k.flags & BOOM) ? 0.0f : 1.0f;
        }
    }
    void release() { gate = false; }
    void kill() { on = gate = false; env = nenv = amp = 0; id = -1; }

    void render(const Tables& t, const Ctl& c, float* out, int n, float dGate) {
        if (!on) return;
        const Card& k = cards[card];
        const int tone = c.tone >= 0 ? c.tone : k.tone;
        const int shape = c.shape >= 0 ? c.shape : k.shape;
        const float sr = c.sr, dt_ = 1.0f / sr;
        rateHz = clampf((c.syncHz > 0 ? c.syncHz : k.rate * c.rateMul) * c.speed, 0.05f, 60.0f);
        const float depth = clampf(k.depth * c.depthMul * depthVel, 0.0f, 48.0f);
        const float period = sr / rateHz;
        // capacitor: a one-pole whose time is a part of the sweep
        const float chg = std::max(0.02f, (k.chg > 0 ? k.chg : 0.25f) * fexp2(c.charge * 2.0f));
        const float dis = std::max(0.02f, (k.dis > 0 ? k.dis : 0.30f) * fexp2(c.disch * 2.0f));
        const float aUp = 1.0f - std::exp(-1.0f / (chg * period)), aDn = 1.0f - std::exp(-1.0f / (dis * period));
        const float smoothK = 1.0f - std::exp(-1.0f / (0.0006f * sr));
        const float firstStretch = 1.0f / (1.0f + 1.16f * c.first);
        const float sagK = std::exp(-1.0f / (0.04f * sr));
        // shot
        shotAmt = k.shot + c.shot;
        shotLen = clampf((k.shotSec > 0 ? k.shotSec : 0.35f) * c.stimeMul, 0.01f, 8.0f);
        shotCurve = clampf((k.shot != 0 ? k.curve : 0.6f) + c.scurve, 0.0f, 1.0f);
        const float shotStep = 1.0f / (shotLen * sr);
        const float repStep = c.repeatHz * dt_;
        // release
        const float rel = clampf(k.rel * c.decayMul, 0.004f, 4.0f);
        const float relK = std::exp(-6.9f / (rel * sr)), relStep = 1.0f / (rel * sr);
        const float attStep = 1.0f / (c.attack * sr);
        // noise
        float nLevel = k.noise + c.noise;
        float ndec = k.ndec > 0 ? k.ndec * fexp2((c.ndecay - 0.5f) * 6.0f) : (c.ndecay >= 0.5f ? 0.0f : 0.02f * fexp2(c.ndecay * 12.0f));
        const float ndK = ndec > 0 ? std::exp(-6.9f / (ndec * sr)) : 1.0f;
        const float nhz = clampf(k.nhz * fexp2((c.ntone - 0.55f) * 4.0f), 100.0f, sr * 0.4f);
        const float nA = 1.0f - std::exp(-2.0f * kPi * nhz / sr), nB = 1.0f - std::exp(-2.0f * kPi * nhz / (8.0f * sr));
        // filter
        const float cutHz = clampf(60.0f * fexp2(c.cutoff * 8.3f + k.cutOct + c.rfilter * 5.0f * relPos), 40.0f, sr * 0.45f);
        const float g = std::tan(kPi * cutHz / sr), damp = 2.0f - 1.85f * c.reso;
        const float a1 = 1.0f / (1.0f + g * (g + damp)), a2 = g * a1, a3 = g * a2;
        const float base = k.hz;
        const float glideK = c.glide > 0 ? 1.0f - std::exp(-16.0f / ((0.003f + c.glide * c.glide * 0.6f) * sr)) : 1.0f;
        pitch += (note - pitch) * glideK;
        if (--jitWait <= 0) { jitWait = int(sr / 16.0f / 12.0f); jitTarget = rng.next() * c.jitter * 0.18f; }
        jit += (jitTarget - jit) * 0.05f;
        const float fixed = c.semis + pitch + jit;
        const float o2ratio = fexp2(((k.o2 > 0 ? float(k.o2int) + c.o2int - 7.0f : c.o2int) + c.o2det * 0.01f) * (1.0f / 12.0f));
        const float o2lvl = clampf(k.o2 + c.o2level, 0.0f, 1.0f);
        const float ringRatio = 1.4142f * fexp2(c.colour * 0.5f);
        const bool am = (k.flags & AM) != 0, oneShot = (k.flags & ONESHOT) != 0;

        for (int i = 0; i < n; i++) {
            // ---- sweep ----
            lph += rateHz * dt_ * (firstCycle ? firstStretch : 1.0f);
            if (lph >= 1.0f) { lph -= 1.0f; firstCycle = false; }
            float v = 0.0f, gateAm = 1.0f;
            switch (shape) {
                case SHiLo: v = lph < 0.5f ? 1.0f : 0.0f; break;
                case SSmooth: { const float want = lph < 0.5f ? 1.0f : 0.0f; cap += (want - cap) * (want > cap ? aUp : aDn); v = cap; } break;
                case SWail: if (lph < 0.55f) { const float u = 1.0f - lph / 0.55f; v = 1.0f - u * u; } else { const float u = 1.0f - (lph - 0.55f) / 0.45f; v = u * u * u; } break;
                case SUp: v = 1.0f - (1.0f - lph) * (1.0f - lph); break;
                case SDown: v = (1.0f - lph) * (1.0f - lph); break;
                case STri: v = lph < 0.5f ? 2.0f * lph : 2.0f - 2.0f * lph; break;
                case SSine: v = 0.5f - 0.5f * t.sin1(wrap1(lph + 0.25f)); break;
                case SBurst: if (lph < 0.72f) { float u = lph / 0.24f; u -= float(int(u)); v = 1.0f - (1.0f - u) * (1.0f - u); gateAm = u < 0.9f ? 1.0f : 0.0f; } else gateAm = 0.0f; break;
                case SToy: { float tri = lph < 0.5f ? 2.0f * lph : 2.0f - 2.0f * lph; v = float(int(tri * 5.999f)) / 5.0f; } break;
                default: v = 0.0f; break;
            }
            lfoV = v;
            if (c.flip && shape != SOff) v = 1.0f - v;
            if (am) { gateAm = lph < 0.5f ? 1.0f : 0.0f; }
            smoothV += (v - smoothV) * smoothK;
            const float bent = tone == T555 ? t.warpAt(smoothV) : smoothV;
            // ---- shot ----
            float shotEnv = 0.0f;
            if (shotPos < 1.0f) {
                const float l = 1.0f - shotPos, l2 = l * l;
                shotEnv = l + (l2 * l2 - l) * shotCurve;
                shotPos += shotStep;
                if (shotPos >= 1.0f) {
                    if (k.flags & BOOM) { boomed = true; nenv = 1.0f; }
                    if (oneShot || shotOnly) gate = false;
                }
            }
            if (repStep > 0 && gate) { repPhase += repStep; if (repPhase >= 1.0f) { repPhase -= 1.0f; shotPos = 0.0f; } }
            sagEnv *= sagK;
            float semis = depth * bent + shotAmt * shotEnv + (k.rpitch + c.rpitch) * relPos + sagEnv * c.sag * 1.6f;
            if (tone == TToy) {                           // the chip moves in audible steps
                toyHold -= dt_;
                if (toyHold <= 0) { toyHold = 1.0f / 40.0f; const float s = std::max(0.25f, c.toystep); toyVal = std::floor(semis / s + 0.5f) * s; }
                semis = toyVal;
            }
            const float total = fixed + semis;
            const float f = clampf(base * fexp2(total * (1.0f / 12.0f)), 8.0f, sr * 0.42f);
            const float d = f * dt_;
            // ---- oscillators ----
            float o = 0.0f;
            p1 = wrap1(p1 + d);
            if (tone == T555 || tone == TSquare || tone == TToy) {
                float w = tone == T555 ? t.dutyAt((semis - 0.5f * depth) * (1.0f / 12.0f)) : 0.5f;
                w = clampf(w + c.colour * 0.4f, 0.06f, 0.94f);
                o = (p1 < w ? 1.0f : -1.0f) + polyblep(p1, d) - polyblep(wrap1(p1 + 1.0f - w), d) - (2.0f * w - 1.0f);
            } else if (tone == TRound) {
                const float s = t.sin1(p1);
                o = 1.2f * s + (d * 3.0f < 0.45f ? (0.12f + 0.12f * c.colour) * t.sin1(wrap1(wrap1(p1 + p1) + p1)) : 0.0f);
            } else if (tone == TTri) {
                o = 1.0f - 4.0f * std::fabs(p1 - 0.5f);
                o += 8.0f * d * (polyblamp(p1, d) - polyblamp(wrap1(p1 + 0.5f), d));
                o *= 1.25f;
            } else {                                      // Ring: two squares multiplied
                p3 = wrap1(p3 + std::min(0.45f, d * ringRatio));
                const float da = std::min(0.45f, d * ringRatio);
                const float a = (p1 < 0.5f ? 1.0f : -1.0f) + polyblep(p1, d) - polyblep(wrap1(p1 + 0.5f), d);
                const float b = (p3 < 0.5f ? 1.0f : -1.0f) + polyblep(p3, da) - polyblep(wrap1(p3 + 0.5f), da);
                o = a * b;
            }
            if (o2lvl > 0.001f) {
                const float d2 = std::min(0.45f, d * o2ratio);
                p2 = wrap1(p2 + d2);
                float q;
                if (tone == TRound) q = t.sin1(p2) * 1.2f;
                else if (tone == TTri) q = 1.25f * (1.0f - 4.0f * std::fabs(p2 - 0.5f) + 8.0f * d2 * (polyblamp(p2, d2) - polyblamp(wrap1(p2 + 0.5f), d2)));
                else q = (p2 < 0.5f ? 1.0f : -1.0f) + polyblep(p2, d2) - polyblep(wrap1(p2 + 0.5f), d2);
                o = (o + q * o2lvl) * (1.0f / (1.0f + 0.5f * o2lvl));
            }
            // ---- envelopes ----
            if (gate) { env = std::min(1.0f, env + attStep); relPos = 0; }
            else { env *= relK; relPos = std::min(1.0f, relPos + relStep); }
            amp += (gateAm - amp) * smoothK;
            float tonal = o * env * amp * level * (boomed ? 0.0f : 1.0f);
            // ---- noise ----
            if (nLevel > 0.001f && nenv > 1e-4f) {
                const float x = rng.next();
                n1 += (x - n1) * nA; n2 += (n1 - n2) * nB;
                const float body = boomed ? 1.0f : env * amp;
                const float ng = (n1 - n2) * nenv * nLevel * body * level * 1.8f;
                tonal = tonal * (k.noise >= 0.8f && !(k.flags & (BOOM | NHIT)) ? 0.5f : 1.0f) + ng;
                nenv *= ndK;
            }
            // ---- low-pass ----
            const float v3 = tonal - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
            out[i] += v2 * 0.42f * (1.0f + dGate);
        }
        if (!std::isfinite(s1) || !std::isfinite(s2)) s1 = s2 = 0;
        const bool noiseAlive = boomed && nenv > 1e-3f;
        if (!gate && env < 2e-4f && !noiseAlive) { on = false; env = 0; id = -1; }
    }
};

}  // namespace sz
