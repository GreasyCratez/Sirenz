// GreasyCratez Sirenz: the dub siren beside the sound system operator. SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// Signal flow (cards and tables are src/sz_dsp.h, one siren is src/sz_siren.h, the effects are src/sz_fx.h):
//   keys, pads, the screen's SIREN and SHOT keys, the touch pad
//   -> sirens (one by default, or up to four held keys): a sweep bends one or two oscillators (a 555 pulse, square, round,
//      triangle, toy chip or ring), a shot throws the pitch, noise makes bombs and guns, a low-pass closes each voice
//   -> drive -> speaker (horn, bin, transistor, megaphone) -> split: dry (CUT mutes it) and the echo send (THROW opens it)
//   -> tape echo with its own filters and saturation (HOWL pushes it into self-oscillation) -> spring tank (KICK hits it)
//   -> Big Knob, a stepped high-pass on everything -> width -> volume -> soft ceiling -> out.
//
// Parameters (the list, order and ids live in tools/panel.py, which writes src/sz_params.h; never reorder them):
//   0 Volume (the MPC nudges parameter 0 on every load, so it is the harmless one).
//   PLAY: the card (Siren) and three trims on it, then the echo and the Big Knob. TONE: oscillators, noise, filter, speaker.
//   SWEEP: the slow wave, its capacitor and a second slow wave (Drift). SHOT: the pitch shot and what happens after a key
//   is let go. ECHO, SPACE: the tape and the springs. KEYS: how keys, wheel and pressure play.
//   Then six performance keys (SIREN, SHOT, THROW, CUT, HOWL, KICK), and four screen values: the touch pad's two and the
//   pictures of the speaker cone and the beacon, reported at most twenty times a second and never in the two seconds after
//   a load. A project never comes back sounding: the performance keys are put to Off on load.
//
// Realtime: no allocation, locks, files or logging in process(). No sin, exp or pow for each sample (tables and polynomials).
#include "sz_siren.h"
#include "sz_fx.h"
#include "sz_params.h"
#include "sz_bank.h"
#include "gc_preset_report.h"

#include <memory>

using namespace sz;

class Sirenz : public mpc::Plugin {
    static constexpr int kTick = 16, kVoices = 7, kKeyVoices = 4, kButtonId = 128, kPadId = 129, kShotVoice = 6, kMaxHeld = 24;
    struct Held { int id, card; float semis, vel; bool latched, sustained; };
    struct Core { Tables t; Voice v[kVoices]; Speaker spk; Echo echo; Spring spring; BigKnob big; Ctl c; };
    std::unique_ptr<Core> core;
    Held held[kMaxHeld]; int nHeld = 0;
    unsigned seq = 0;
    std::atomic<bool> clear{true};
    float sr = 44100;
    // controllers
    float bend = 0, wheel = 0, chanPress = 0, polyPress[128] = {};
    bool pedal = false;
    // slow things
    float lfoFree = 0, driftPh = 0, driftVal = 0, driftFrom = 0, driftTo = 0;
    Noise rng;
    // smoothed levels
    float gDry = 1, gVol = 0.5f, gWidth = 1, gDrive = 0.2f;
    bool snapAll = true;
    float dc = 0;
    float ic1[2] = {}, ic2[2] = {};
    // the touch pad, if the screen never says the finger has gone
    float padX = 0.5f, padY = 0;
    int padIdle = 0;
    // keys on the screen
    bool was[6] = {}, padStale = false, stale = false;
    float staleY = 0;
    int autoOff[2] = {0, 0};
    unsigned tell = 0;
    // pictures
    float level = 0, beaconPh = 0; int showClock = 0, quiet = 0, shownCone = -1, shownBeacon = -1;
    bool lastLatchMode = false; int lastVoices = 0, lastKeys = 0;

    static mpc::PluginInfo infoForHost() {
        mpc::PluginInfo i;
        i.name = "Sirenz";
        i.vendor = "GreasyCratez";
        i.isInstrument = true;
        i.uniqueId = MPC_FOURCC('S', 'r', 'n', 'z');     // == "uid" in plugin.json
        i.version = 1000;                               // 0.1.0 = X*10000 + Y*1000 + Z*10
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 441000;
        return i;
    }
    static int pick(float x, int n) { return std::min(n - 1, std::max(0, int(x + 0.5f))); }
    static int whole(float x) { return int(std::floor(x + 0.5f)); }

    // ---- the list of what is being held -------------------------------------------------------------------------
    int find(int id) const { for (int i = 0; i < nHeld; i++) if (held[i].id == id) return i; return -1; }
    void removeAt(int i) { for (int j = i; j + 1 < nHeld; j++) held[j] = held[j + 1]; nHeld--; }
    Voice* voiceOf(int id) { for (auto& v : core->v) if (v.on && v.gate && v.id == id) return &v; return nullptr; }
    int cardNow() const { return pick(get(kcard), kCards); }
    int cardOf(const Held& h) const { return h.card >= 0 ? h.card : cardNow(); }

    void startVoice(Voice& v, const Held& h, bool retrigger) {
        setCtl();
        v.start(core->c, cardOf(h), h.semis, h.vel, get(kvelocity) * 0.01f, retrigger, lfoFree);
        v.id = h.id; v.age = ++seq;
    }
    // Mono: the newest held thing has the siren. Stack 4: every key has one of its own.
    void play(const Held& h, bool fresh) {
        const bool stack = get(kvoices) > 0.5f;
        if (h.id == kButtonId) { if (stack) startVoice(core->v[4], h, fresh); else mono(fresh); return; }
        if (h.id == kPadId) { if (stack) startVoice(core->v[5], h, fresh); else mono(fresh); return; }
        if (!stack) { mono(fresh); return; }
        Voice* v = voiceOf(h.id);
        if (!v) for (int i = 0; i < kKeyVoices && !v; i++) if (!core->v[i].on) v = &core->v[i];
        if (!v) for (int i = 0; i < kKeyVoices && !v; i++) if (!core->v[i].gate) v = &core->v[i];
        if (!v) { v = &core->v[0]; for (int i = 1; i < kKeyVoices; i++) if (core->v[i].age < v->age) v = &core->v[i]; }
        startVoice(*v, h, fresh);
    }
    void mono(bool fresh) {
        Voice& v = core->v[0];
        if (nHeld == 0) { v.release(); return; }
        const Held& h = held[nHeld - 1];
        if (!v.on || !v.gate || fresh) { startVoice(v, h, true); return; }
        if (v.id != h.id) { v.id = h.id; v.note = h.semis; v.card = cardOf(h); }      // back to a key still held: no new sweep
    }
    void push(const Held& h) {
        extraShot = 0;
        const int at = find(h.id);
        if (at >= 0) removeAt(at);
        if (nHeld == kMaxHeld) removeAt(0);
        held[nHeld++] = h;
        play(held[nHeld - 1], true);
    }
    void drop(int id) {
        const int at = find(id);
        if (at < 0) return;
        const bool top = at == nHeld - 1;
        removeAt(at);
        if (get(kvoices) > 0.5f) { if (Voice* v = voiceOf(id)) v->release(); }
        else if (top) mono(false);
    }
    // Let go of the pad ourselves: after 8 s without a movement, or when a key or the SIREN key takes over. A new touch
    // writes a new value, so the pad works again.
    void releasePad() {
        padIdle = 0;
        if (get(kpady) <= 0.001f) return;
        set(kpady, 0); notifyHostParameterChanged(kpady);
        padY = 0; padStale = false;
        drop(kPadId);
    }
    void noteOn(int note, float vel) {
        releasePad();
        Held h{note, -1, float(note - 60), vel, get(ktrig) > 0.5f, false};
        if (get(kkeys) > 0.5f && note >= 36 && note <= 51) { h.card = (cardNow() / 16) * 16 + note - 36; h.semis = 0; }
        if (h.latched) {
            const int at = find(note);
            if (at >= 0) { drop(note); return; }
            if (get(kvoices) < 0.5f) for (int i = nHeld - 1; i >= 0; i--) if (held[i].id < 128) removeAt(i);
        }
        push(h);
    }
    void noteOff(int note) {
        const int at = find(note);
        if (at < 0 || held[at].latched) return;
        if (pedal) { held[at].sustained = true; return; }
        drop(note);
    }
    void pedalUp() {
        pedal = false;
        for (int i = nHeld - 1; i >= 0; i--) if (i < nHeld && held[i].sustained) drop(held[i].id);
    }
    void allOff(bool now) {
        nHeld = 0; pedal = false; autoOff[0] = autoOff[1] = 0;
        for (auto& v : core->v) { if (now) v.kill(); else v.release(); }
        for (int b : {int(kb_siren), int(kb_howl), int(kb_throw), int(kb_cut)})
            if (get(b) > 0.5f) { set(b, 0); tell |= 1u << (b - kb_siren); }
        was[0] = was[2] = was[3] = was[4] = false;
        set(kpady, 0);
        if (now) core->echo.silence();
    }
    void fireShot() {
        bool any = false;
        setCtl();
        for (auto& v : core->v) if (v.on && v.gate) {
            any = true; v.shotPos = 0; v.boomed = false;
        }
        const int card = cardNow();
        const bool flat = cards[card].shot == 0 && whole(get(kshot)) == 0;
        if (!any) {
            Held h{-2, card, 0, 1.0f, false, false};
            startVoice(core->v[kShotVoice], h, true);
            core->v[kShotVoice].shotOnly = true;
        }
        extraShot = flat ? 24.0f : 0.0f;
    }
    float extraShot = 0;

    // ---- the panel, worked out once a tick ----------------------------------------------------------------------
    float press() const {
        float p = chanPress;
        for (int i = 0; i < nHeld; i++) if (held[i].id < 128) p = std::max(p, polyPress[held[i].id]);
        return p;
    }
    float bpmNow = 120;
    void setCtl() {
        Ctl& c = core->c;
        c.sr = sr;
        c.tone = pick(get(ktone), 7) - 1;
        c.shape = pick(get(kshape), 11) - 1;
        c.flip = get(kdirect) > 0.5f;
        const int wh = pick(get(kwheel), 7), at = pick(get(kafter), 5);
        const float w = wheel, p = press();
        float rm = fexp2(get(krate) * 0.03f), dm = get(kdepth) * 0.01f;
        float semis = float(whole(get(kpitch)) + whole(get(ktrans))) + get(ktune) * 0.01f + bend * float(whole(get(kbend)));
        if (wh == 0) rm *= fexp2(2.0f * w); else if (wh == 1) dm *= 1.0f + w; else if (wh == 2) semis += 12.0f * w;
        if (at == 1) rm *= fexp2(2.0f * p); else if (at == 2) dm *= 1.0f + p;
        const float padY = get(kpady);
        if (padY > 0.001f) rm *= fexp2((padY - 0.5f) * 4.0f);
        static const float beats[] = {0, 16, 8, 4, 2, 1, 2.0f / 3, 0.5f, 1.0f / 3, 0.25f, 0.125f};
        const int sy = pick(get(klsync), 11);
        c.syncHz = sy ? bpmNow / (60.0f * beats[sy]) * (rm) : 0.0f;
        static const float speeds[] = {0.4f, 1.0f, 3.0f};
        c.speed = speeds[pick(get(kspeed), 3)];
        // Drift, the second slow wave
        const int dw = pick(get(kdwave), 4), dt = pick(get(kdto), 3);
        const float amt = dw ? get(kdamt) * 0.01f : 0.0f;
        const float dv = driftVal * amt;
        if (dt == 0) rm *= fexp2(dv * 2.0f); else if (dt == 1) dm *= std::max(0.0f, 1.0f + dv); else semis += dv * 12.0f;
        c.rateMul = rm; c.depthMul = dm; c.semis = semis;
        c.colour = get(kcolour) * 0.01f; c.glide = get(kglide) * 0.01f; c.sag = get(ksag) * 0.01f; c.first = get(kfirst) * 0.01f;
        c.attack = 0.002f + get(kattack) * get(kattack) * 0.0001f;
        c.o2level = get(ko2level) * 0.01f; c.o2int = float(whole(get(ko2int))); c.o2det = get(ko2det); c.jitter = get(kdrift) * 0.01f;
        c.noise = get(knoise) * 0.01f; c.ndecay = get(kndecay) * 0.01f; c.ntone = get(kntone) * 0.01f; c.toystep = get(ktoystep);
        c.cutoff = get(kcutoff) * 0.01f; c.reso = get(kreso) * 0.01f;
        c.charge = get(kcharge) * 0.01f; c.disch = get(kdisch) * 0.01f;
        c.shot = float(whole(get(kshot))) + extraShot; c.stimeMul = fexp2(get(kstime) * 0.03f); c.scurve = get(kscurve) * 0.01f;
        const float rep = get(krepeat);
        c.repeatHz = rep >= 0.5f ? 0.5f * fexp2(rep * 0.05f) : 0.0f;
        c.decayMul = fexp2(get(kdecay) * 0.03f); c.rfilter = get(krfilter) * 0.01f; c.rpitch = float(whole(get(krpitch)));
        c.restart = get(krestart) > 0.5f;
    }

    void effects(int n) {
        Core& k = *core;
        const int wh = pick(get(kwheel), 7), at = pick(get(kafter), 5);
        const float w = wheel, p = press();
        float thr = get(kb_throw) > 0.5f ? 1.0f : 0.0f;
        if (at == 0 && p > 0.02f) thr = std::max(thr, p);
        float send = get(kesend) * 0.01f;
        if (wh == 3) send = std::max(send, w);
        send += thr * std::max(0.0f, get(kthrowlv) * 0.01f - send);
        float fb = get(kefb) * 0.01f;
        if (wh == 4) fb = std::min(1.15f, fb + 0.6f * w);
        float howl = get(kb_howl) > 0.5f ? 1.0f : 0.0f;
        if (at == 3 && p > 0.02f) howl = std::max(howl, p);
        fb += howl * std::max(0.0f, 1.12f + 0.35f * get(khowlpush) * 0.01f - fb);
        Echo& e = k.echo;
        e.send = send; e.fb = fb; e.noise = howl > 0.05f ? 0.0006f * howl : 0.0f;
        const float et = get(ketime) * 0.01f;
        float seconds;
        if (get(kesync) > 0.5f) { static const float b[] = {0.25f, 1.0f / 3, 0.375f, 0.5f, 2.0f / 3, 0.75f, 1.0f, 1.5f, 2.0f}; seconds = b[pick(et * 8.0f, 9)] * 60.0f / bpmNow; }
        else seconds = 0.04f * fexp2(et * 4.9069f);       // 40 ms to 1.2 s
        e.target = clampf(seconds * sr, 32.0f, float(Echo::kSize - 16) * 0.93f);
        e.glideTau = 0.03f + get(keglide) * 0.006f;
        e.loK = 1.0f - std::exp(-2.0f * kPi * std::min(get(kehigh), sr * 0.4f) / sr);
        e.hiK = 1.0f - std::exp(-2.0f * kPi * get(kelow) / sr);
        e.wow = get(kwow) * 0.01f; e.flut = get(kflutter) * 0.01f;
        e.ping = get(kping) * 0.01f; e.head2 = get(khead2) * 0.01f; e.ret = get(kereturn) * 0.01f * 1.25f; e.sat = get(kesat) * 0.01f;
        k.spring.send = get(kspring) * 0.01f;
        k.spring.set(get(ksdecay), get(kstone) * 0.01f);
        k.spring.kickLevel = get(kkickl) * 0.01f;
        k.spk.set(pick(get(kspeaker), 5), sr);
        int big = pick(get(kbig), 12);
        if (wh == 5) big = std::max(big, pick(w * 11.0f, 12));
        k.big.set(big);
        if (snapAll) { e.snap(); k.spring.sendS = k.spring.send; k.big.oct = k.big.wantOct; k.big.mix = k.big.wantMix; }
        (void)n;
    }

    // ---- one tick of sound --------------------------------------------------------------------------------------
    void tick(float* outL, float* outR, int n) {
        Core& k = *core;
        // drift
        const float prev = driftPh;
        driftPh += get(kdrate) * float(n) / sr;
        const bool turned = driftPh >= 1.0f;
        if (turned) driftPh -= float(int(driftPh));
        const int dw = pick(get(kdwave), 4);
        if (turned || prev == 0) { driftFrom = driftTo; driftTo = rng.next(); }
        driftVal = dw == 1 ? k.t.sin1(driftPh) : dw == 2 ? 1.0f - 4.0f * std::fabs(driftPh - 0.5f) : dw == 3 ? driftFrom + (driftTo - driftFrom) * driftPh : 0.0f;
        setCtl();
        lfoFree += (k.c.syncHz > 0 ? k.c.syncHz : cards[cardNow()].rate * k.c.rateMul) * k.c.speed * float(n) / sr;
        lfoFree -= float(int(lfoFree));
        for (auto& v : k.v) if (v.on && v.id >= 0 && v.id < 128 && get(kkeys) < 0.5f) v.card = cardNow();      // turning Siren changes what sounds
        for (auto& v : k.v) if (v.on && (v.id == kButtonId || v.id == kPadId)) v.card = cardNow();
        if (get(kpady) > 0.001f) {
            const float s = (get(kpadx) - 0.5f) * 2.0f * get(kpdepth);
            const int at = find(kPadId);
            if (at >= 0) { held[at].semis = s; for (auto& v : k.v) if (v.on && v.id == kPadId) v.note = s; }
        }
        effects(n);

        float dry[kTick] = {};
        for (auto& v : k.v) v.render(k.t, k.c, dry, n, 0.0f);
        // drive, AC coupling, speaker
        const float wantDrive = get(kdrive) * 0.01f;
        if (snapAll) gDrive = wantDrive;
        gDrive += (wantDrive - gDrive) * 0.1f;
        const float pre = 1.0f + gDrive * gDrive * 8.0f, post = 1.0f / (1.0f + gDrive * 1.4f);
        const float dcK = 2.0f * kPi * 28.0f / sr;
        for (int i = 0; i < n; i++) {
            dc += (dry[i] - dc) * dcK;
            const float x = dry[i] - dc;
            dry[i] = soft(x * pre) * post;
        }
        k.spk.process(dry, n);
        float el[kTick], er[kTick], sl[kTick], sr_[kTick];
        k.echo.process(dry, el, er, n, k.t);
        const float cut = get(kb_cut) > 0.5f ? 0.0f : 1.0f;
        float feedL[kTick], feedR[kTick];
        for (int i = 0; i < n; i++) { feedL[i] = dry[i] * cut + el[i] * 0.7f; feedR[i] = dry[i] * cut + er[i] * 0.7f; }
        k.spring.process(feedL, feedR, sl, sr_, n, k.t);
        float l[kTick], r[kTick];
        const float sk = 1.0f - std::exp(-1.0f / (0.004f * sr));
        for (int i = 0; i < n; i++) {
            gDry += (cut - gDry) * sk;
            l[i] = dry[i] * gDry + el[i] + sl[i] * 0.55f;
            r[i] = dry[i] * gDry + er[i] + sr_[i] * 0.55f;
        }
        k.big.process(l, r, n);
        // the DC blocker proper, after everything that can make an offset: a changing pulse width through the drive and
        // the speakers leaves a slow wobble under the note. Two poles at 28 Hz.
        {
            const float g = std::tan(kPi * 28.0f / sr), d = 1.41421f;
            const float a1 = 1.0f / (1.0f + g * (g + d)), a2 = g * a1, a3 = g * a2;
            float* ch[2] = {l, r};
            for (int c = 0; c < 2; c++)
                for (int i = 0; i < n; i++) {
                    const float x = ch[c][i], v3 = x - ic2[c], v1 = a1 * ic1[c] + a2 * v3, v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
                    ic1[c] = 2 * v1 - ic1[c]; ic2[c] = 2 * v2 - ic2[c];
                    ch[c][i] = x - d * v1 - v2;
                }
        }
        const float wantVol = std::pow(10.0f, get(kvolume) * 0.05f), wantW = get(kwidth) * 0.01f;
        if (snapAll) { gVol = wantVol; gWidth = wantW; gDry = cut; }
        const float vk = 1.0f - std::exp(-1.0f / (0.01f * sr));
        for (int i = 0; i < n; i++) {
            gVol += (wantVol - gVol) * vk; gWidth += (wantW - gWidth) * vk;
            const float m = 0.5f * (l[i] + r[i]), s = 0.5f * (l[i] - r[i]) * gWidth;
            float a = (m + s) * gVol * 1.1f, b = (m - s) * gVol * 1.1f;
            auto ceil = [](float x) { const float y = std::fabs(x); if (y <= 0.6f) return x; const float z = 0.6f + 0.29f * soft((y - 0.6f) / 0.29f); return x < 0 ? -z : z; };
            a = fin(ceil(a)); b = fin(ceil(b));
            outL[i] = a; if (outR) outR[i] = b;
            const float pk = std::max(std::fabs(a), std::fabs(b));
            level = pk > level ? pk : level * (1.0f - 1.0f / (0.09f * sr));
        }
        snapAll = false;
    }

    // ---- the screen ---------------------------------------------------------------------------------------------
    void buttons() {
        const int ids[6] = {kb_siren, kb_shot, kb_throw, kb_cut, kb_howl, kb_kick};
        for (int i = 0; i < 6; i++) {
            const bool on = get(ids[i]) > 0.5f;
            if (on == was[i]) continue;
            was[i] = on;
            if (i == 0) { if (on) { releasePad(); push(Held{kButtonId, -1, 0, 1.0f, false, false}); } else drop(kButtonId); }
            if (i == 1 && on) { fireShot(); autoOff[0] = int(0.18f * sr); }
            if (i == 5 && on) { core->spring.kick(); autoOff[1] = int(0.18f * sr); }
        }
        if (padStale && get(kpady) != staleY) padStale = false;
        if (get(kpadx) != padX || get(kpady) != padY) { padX = get(kpadx); padY = get(kpady); padIdle = 0; }
        else if (find(kPadId) >= 0 && padIdle >= int(8.0f * sr)) releasePad();
        const bool pad = !padStale && get(kpady) > 0.001f, have = find(kPadId) >= 0;
        if (pad && !have) push(Held{kPadId, -1, (get(kpadx) - 0.5f) * 2.0f * get(kpdepth), 1.0f, false, false});
        else if (!pad && have) drop(kPadId);
    }
    void show(int frames) {
        for (int i = 0; i < 2; i++)
            if (autoOff[i] > 0 && (autoOff[i] -= frames) <= 0) {          // SHOT and KICK spring back
                const int id = i ? kb_kick : kb_shot;
                set(id, 0); was[i ? 5 : 1] = false; tell |= 1u << (id - kb_siren);
            }
        bool sounding = false; float hz = 0;
        for (auto& v : core->v) if (v.on) { sounding = true; hz = v.rateHz; }
        if (sounding) { beaconPh += std::min(hz, 5.0f) * float(frames) / sr; beaconPh -= float(int(beaconPh)); }
        if (quiet > 0) { quiet -= frames; return; }
        if (stale) {
            stale = false;
            if (get(kb_siren) > 0.5f && find(kButtonId) < 0) { set(kb_siren, 0); was[0] = false; tell |= 1u; }
            for (int i : {1, 5}) if (get(kb_siren + i) > 0.5f && autoOff[i == 5] <= 0) { set(kb_siren + i, 0); was[i] = false; tell |= 1u << i; }
            if (padStale) { set(kpady, 0); padStale = false; notifyHostParameterChanged(kpady); }
        }
        if ((showClock -= frames) > 0) return;
        showClock = int(sr / 20);
        for (int i = 0; i < 6 && tell; i++) if (tell & (1u << i)) { tell &= ~(1u << i); notifyHostParameterChanged(kb_siren + i); }
        const int cone = level < 0.01f ? 0 : std::min(kConeSteps - 1, 1 + int(std::sqrt(level) * float(kConeSteps - 1)));
        const int beacon = sounding ? int(beaconPh * float(kBeaconSteps)) % kBeaconSteps : 0;
        const float cv = float(cone) / float(kConeSteps - 1), bv = float(beacon) / float(kBeaconSteps - 1);
        if (cone != shownCone || std::fabs(get(klcone) - cv) > 1e-3f) { shownCone = cone; set(klcone, cv); notifyHostParameterChanged(klcone); }
        if (beacon != shownBeacon || std::fabs(get(klbeacon) - bv) > 1e-3f) { shownBeacon = beacon; set(klbeacon, bv); notifyHostParameterChanged(klbeacon); }
    }

    // ---- MIDI ---------------------------------------------------------------------------------------------------
    void midi(const mpc::MidiEvent& e) {
        if (e.isNoteOn()) { noteOn(e.note() & 127, float(e.velocity()) / 127.0f); return; }
        if (e.isNoteOff()) { noteOff(e.note() & 127); polyPress[e.note() & 127] = 0; return; }
        if (e.isPitchBend()) { bend = float(e.pitchBend()) / 8192.0f; return; }
        if (e.isAftertouch()) { chanPress = float(e.data[1]) / 127.0f; return; }
        if (e.status() == 0xA0) { polyPress[e.data[1] & 127] = float(e.data[2]) / 127.0f; return; }
        if (!e.isController()) return;
        const int cc = e.controller(), v = e.controllerValue();
        if (cc == 1) wheel = float(v) / 127.0f;
        else if (cc == 64) { if (v >= 64) pedal = true; else if (pedal) pedalUp(); }
        else if (cc == 121) { wheel = 0; bend = 0; chanPress = 0; std::memset(polyPress, 0, sizeof polyPress); if (pedal) pedalUp(); }
        else if (cc == 123) allOff(false);
        else if (cc == 120) allOff(true);
    }

  public:
    Sirenz() : mpc::Plugin(infoForHost()), core(std::make_unique<Core>()) {
        std::vector<float> seed(Count);
        for (int j = 0; j < Count; j++) {
            auto d = descriptor(j);
            if (j >= kSound) d.automatable = j < kpadx;
            addParam(d);
            seed[j] = d.def;
        }
        for (const auto& program : factoryBank) {
            std::vector<float> v(seed.begin(), seed.begin() + kSound);       // a program never presses a key
            for (int j = 0; j < program.count; j++) v[program.values[j].id] = program.values[j].value;
            addProgram(program.name, v);
        }
        core->echo.reset(sr); core->spring.reset(sr); core->big.reset(sr);
    }

    bool formatValue(int index, float value, std::string& out) override {
        if (index >= Count) return false;
        if (index >= kpadx) { out.clear(); return true; }
        char b[32];
        const int n = whole(value);
        auto say = [&](const char* s) { out = s; return true; };
        auto two = [&](const char* lo, const char* hi, const char* mid) {
            if (n == 0) return say(mid);
            std::snprintf(b, sizeof b, "%s %d", n < 0 ? lo : hi, std::abs(n)); return say(b);
        };
        switch (index) {
            case krate: case kstime: case kdecay: {
                const float m = std::pow(2.0f, value * 0.03f);
                std::snprintf(b, sizeof b, m < 0.995f ? "x %.2f" : m < 1.005f ? "Card" : "x %.1f", double(m)); return say(b);
            }
            case ketime: {
                if (get(kesync) > 0.5f) { static const char* d[] = {"1/16", "1/8 T", "1/16 D", "1/8", "1/4 T", "1/8 D", "1/4", "1/4 D", "1/2"}; return say(d[pick(value * 0.08f, 9)]); }
                std::snprintf(b, sizeof b, "%d ms", int(40.0f * std::pow(2.0f, value * 0.049069f) + 0.5f)); return say(b);
            }
            case kpitch: case ktrans: case kshot: case krpitch: case ko2int:
                std::snprintf(b, sizeof b, "%+d st", n); return say(n ? b : "0 st");
            case kcolour: return two("Thin", "Wide", "Card");
            case ksag: return two("Down", "Up", "Off");
            case kcharge: case kdisch: return two("Short", "Long", "Card");
            case kscurve: return two("Straight", "Bent", "Card");
            case krfilter: return two("Falls", "Rises", "Still");
            case krepeat:
                if (value < 0.5f) return say("Off");
                std::snprintf(b, sizeof b, "%.1f Hz", 0.5 * std::pow(2.0, value * 0.05)); return say(b);
            case kndecay: if (n == 50) return say("Card"); break;
            case kbend: if (n == 0) return say("Off"); break;
            case kattack: std::snprintf(b, sizeof b, "%d ms", int(2.0f + value * value * 0.1f + 0.5f)); return say(b);
            case kehigh: case kelow:
                if (value >= 1000) std::snprintf(b, sizeof b, "%.1f kHz", value * 0.001f); else std::snprintf(b, sizeof b, "%d Hz", n); return say(b);
            default: break;
        }
        const char* u = unitOf[index];
        if (!*u) return false;
        out = param(index).display(value) + " " + u;
        return true;
    }
    void prepare(double, int) override { reset(); }
    void reset() override { clear.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override {
        if (ctx.numOutputs < 1) return;
        const float rate = ctx.sampleRate >= 16000 && ctx.sampleRate <= 192000 ? float(ctx.sampleRate) : 44100.0f;
        const auto& t = ctx.transport;
        double bpm = t.bpm;
        if (!t.tempoValid || !(bpm >= 20 && bpm <= 400)) bpm = 120;
        bpmNow = float(bpm);
        if (clear.exchange(false, std::memory_order_acq_rel) || sr != rate) {
            sr = rate;
            for (auto& v : core->v) v.kill();
            nHeld = 0; pedal = false; bend = wheel = chanPress = 0; std::memset(polyPress, 0, sizeof polyPress);
            // a project never comes back sounding: keys and pad saved as held are not acted on, and put to Off later
            // (after the quiet time, so the values the MPC has just restored are not fought while it loads)
            for (int i = 0; i < 6; i++) was[i] = get(kb_siren + i) > 0.5f;
            padStale = get(kpady) > 0.001f; staleY = get(kpady);
            autoOff[0] = autoOff[1] = 0; extraShot = 0; stale = true;
            effects(0);
            core->echo.reset(sr); core->spring.reset(sr); core->big.reset(sr); core->spk.type = -1;
            snapAll = true; dc = 0; ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0; padIdle = 0; level = 0; lfoFree = 0; driftPh = 0;
            quiet = int(2 * sr); shownCone = shownBeacon = -1;
            lastVoices = pick(get(kvoices), 2); lastKeys = pick(get(kkeys), 2); lastLatchMode = get(ktrig) > 0.5f;
        }
        const int voices = pick(get(kvoices), 2), keys = pick(get(kkeys), 2);
        const bool latch = get(ktrig) > 0.5f;
        if (voices != lastVoices || keys != lastKeys || latch != lastLatchMode) {      // the keys mean something else now
            lastVoices = voices; lastKeys = keys; lastLatchMode = latch;
            allOff(false);
        }
        int event = 0, done = 0;
        while (done < ctx.numFrames) {
            while (event < ctx.numMidiEvents && ctx.midi[event].sampleOffset <= done) midi(ctx.midi[event++]);
            buttons();
            int n = std::min(kTick, ctx.numFrames - done);
            if (event < ctx.numMidiEvents) n = std::min(n, std::max(1, ctx.midi[event].sampleOffset - done));
            bool alive = false;
            for (auto& v : core->v) alive = alive || v.on;
            if (!alive) extraShot = 0;
            tick(ctx.outputs[0] + done, ctx.numOutputs > 1 ? ctx.outputs[1] + done : nullptr, n);
            done += n;
            if (find(kPadId) >= 0) padIdle += n;
        }
        while (event < ctx.numMidiEvents) midi(ctx.midi[event++]);
        show(ctx.numFrames);
    }

    // for the probe
    Core& engine() { return *core; }
    int heldCount() const { return nHeld; }
};
GC_PLUGIN_ENTRY(Sirenz)
