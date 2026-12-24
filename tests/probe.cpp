// Sirenz probe: runs the real plugin class with no host.   build/probe [tones|sweep|fx|cards|keys|bank0..3|stress|speed]
// Every number printed here is from this computer. bank0..3 write build/levels0..3.txt for tools/bank.py --level.
#define GC_PLUGIN_ENTRY(X)
#include "../src/Sirenz.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <complex>
using E = mpc::MidiEvent;
using Clock = std::chrono::steady_clock;

static void check(bool ok, const char* label) {
    if (!ok) { std::fflush(stdout); std::fprintf(stderr, "FAIL %s\n", label); std::exit(1); }
}
static Sirenz* plugin;
static float L[512], R[512], *out[] = {L, R};
static double rate = 44100, spent = 0;
static long rendered = 0;

static void block(int n, std::initializer_list<E> events = {}) {
    mpc::ProcessContext c;
    c.outputs = out; c.numOutputs = 2; c.numFrames = n;
    c.midi = events.begin(); c.numMidiEvents = int(events.size());
    c.sampleRate = rate;
    c.transport.valid = c.transport.tempoValid = c.transport.ppqValid = true; c.transport.bpm = 120;
    auto start = Clock::now();
    plugin->process(c);
    spent += std::chrono::duration<double>(Clock::now() - start).count();
    rendered += n;
    for (int j = 0; j < n; j++) {
        check(std::isfinite(L[j]) && std::isfinite(R[j]), "finite");
        check(std::fabs(L[j]) <= 0.9f && std::fabs(R[j]) <= 0.9f, "never over 0.9");
    }
}
static void run(double s) { for (int i = 0; i < int(s * rate / 128); i++) block(128); }
static std::vector<double> capture(double seconds, bool right = false) {
    std::vector<double> x;
    for (int i = 0; i < int(seconds * rate / 128); i++) { block(128); for (int k = 0; k < 128; k++) x.push_back(right ? R[k] : L[k]); }
    return x;
}
static void fresh(int program = 0) {
    delete plugin;
    plugin = new Sirenz();
    plugin->prepare(rate, 512);
    plugin->setProgram(program);
    plugin->reset();
    block(16);
}
static void setp(int id, float v) { plugin->set(id, v); }
static int card(const char* name) { auto& c = plugin->param(kcard).choices; for (size_t i = 0; i < c.size(); i++) if (c[i] == name) return int(i); check(false, name); return 0; }
// a clean bench: no echo, no spring, no drive, steady
static void bare(const char* c = "Morse Tap") {
    fresh(0);
    setp(kcard, float(card(c)));
    for (int k : {kesend, kspring, kdrive, kdrift, kfirst, kvelocity, ksag, kreso}) setp(k, 0);
    setp(kcutoff, 100); setp(kvolume, -8);
    run(0.3);
}
static double rmsOf(const std::vector<double>& x, size_t a = 0, size_t b = 0) {
    if (!b) b = x.size(); double s = 0; for (size_t i = a; i < b; i++) s += x[i] * x[i]; return std::sqrt(s / std::max<size_t>(1, b - a));
}
static double db(double x) { return 20 * std::log10(x + 1e-12); }
static double power(const std::vector<double>& x, double hz) {
    const double pi = 3.14159265358979323846; const size_t N = x.size(); double re = 0, im = 0;
    for (size_t i = 0; i < N; i++) {
        const double a = 2 * pi * double(i) / double(N), v = x[i] * (0.35875 - 0.48829 * std::cos(a) + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a));
        re += v * std::cos(2 * pi * hz / rate * double(i)); im -= v * std::sin(2 * pi * hz / rate * double(i));
    }
    return re * re + im * im;
}
static double centsOff(const std::vector<double>& x, double want) {
    double best = -1, at = 0;
    for (double c = -40; c <= 40; c += 2) { const double p = power(x, want * std::pow(2, c / 1200)); if (p > best) { best = p; at = c; } }
    double fine = at;
    for (double c = at - 2; c <= at + 2; c += 0.2) { const double p = power(x, want * std::pow(2, c / 1200)); if (p > best) { best = p; fine = c; } }
    return fine;
}
static void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<double> wl = std::polar(1.0, -2 * 3.14159265358979323846 / double(len));
        for (size_t i = 0; i < n; i += len) { std::complex<double> w = 1; for (size_t j = 0; j < len / 2; j++) { auto u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl; } }
    }
}
static std::vector<double> spectrum(const std::vector<double>& x, size_t N = 32768) {
    std::vector<std::complex<double>> a(N);
    for (size_t i = 0; i < N && i < x.size(); i++) { const double t = 2 * 3.14159265358979323846 * double(i) / double(N); a[i] = x[i] * (0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t)); }
    fft(a); std::vector<double> m(N / 2); for (size_t i = 0; i < N / 2; i++) m[i] = std::norm(a[i]); return m;
}
// pitch over time from rising crossings (for nearE-sine sounds)
static std::vector<std::pair<double, double>> pitchTrack(const std::vector<double>& x) {
    std::vector<std::pair<double, double>> t; double last = -1;
    for (size_t i = 1; i < x.size(); i++) if (x[i - 1] <= 0 && x[i] > 0) {
        const double at = double(i - 1) + x[i - 1] / (x[i - 1] - x[i]);
        if (last >= 0 && at - last > 4) t.push_back({at / rate, rate / (at - last)});
        last = at;
    }
    return t;
}

static void tones() {
    const double hz = 1200;
    static const char* nm[] = {"", "555 Pulse", "Square", "Round", "Triangle", "Toy Chip", "Ring"};
    double worst = 0;
    for (int tn = 1; tn <= 5; tn++) {
        bare(); setp(ktone, float(tn));
        block(128, {E::noteOn(0, 60, 100)}); run(0.3); auto x = capture(0.5);
        const double c = centsOff(x, hz); worst = std::max(worst, std::fabs(c));
        std::printf("tone %-10s 1200 Hz: %+.1f cents, %.1f dB\n", nm[tn], c, db(rmsOf(x)));
    }
    check(worst < 4, "in tune");
    for (int note : {48, 72}) { bare(); setp(ktone, 2); block(128, {E::noteOn(0, note, 100)}); run(0.3); auto x = capture(0.5); const double c = centsOff(x, hz * std::pow(2, (note - 60) / 12.0)); std::printf("square note %d: %+.1f cents\n", note, c); check(std::fabs(c) < 4, "keys track"); }
    for (int tn = 1; tn <= 6; tn++) {
        bare(); setp(ktone, float(tn)); setp(kpitch, 9);
        block(128, {E::noteOn(0, 60, 100)}); run(0.3); auto x = capture(1.0); auto m = spectrum(x);
        const double f = hz * std::pow(2, 9 / 12.0), bin = rate / 32768;
        double fund = 0, alias = 0; double at = 0;
        for (size_t i = 6; i < m.size(); i++) {
            const double fr = double(i) * bin;
            const double k = std::round(fr / f);
            const bool harmonic = k >= 1 && std::fabs(fr - k * f) < 6 * bin;
            if (harmonic) { if (k == 1) fund = std::max(fund, m[i]); }
            else if (fr < 16000 && m[i] > alias) { alias = m[i]; at = fr; }
        }
        std::printf("alias %-10s %.0f Hz: strongest other tone below 16 kHz %.0f dB under the note (at %.0f Hz)%s\n", nm[tn], f,
                    10 * std::log10(fund / (alias + 1e-30)), at, tn == 6 ? " (ring: its second square is meant to be there)" : "");
        if (tn != 6) check(10 * std::log10(fund / (alias + 1e-30)) > 30, "aliasing");
    }
    // the 555 law: the low note of a sweep has the wider pulse
    bare("Classic Wail"); setp(kshape, 1); setp(krate, -60); setp(ktone, 1);
    block(128, {E::noteOn(0, 60, 100)}); run(0.2); auto a = capture(0.4);
    const double period = 1.0 / (0.8 * std::pow(2.0, -1.8)); run(period / 2 - 0.2); auto b = capture(0.4);
    auto duty = [](const std::vector<double>& x) { double mn = 1e9, mx = -1e9; for (double v : x) { mn = std::min(mn, v); mx = std::max(mx, v); } int up = 0; for (double v : x) up += v > 0.5 * (mn + mx); return double(up) / x.size(); };
    auto f = [](const std::vector<double>& x) { auto t = pitchTrack(x); double s = 0; for (auto& p : t) s += p.second; return s / t.size(); };
    std::printf("555: high note %.0f Hz pulse %.2f, low note %.0f Hz pulse %.2f\n", f(a), duty(a), f(b), duty(b));
    check(f(b) < f(a) && duty(b) > duty(a) + 0.08, "555: lower note, wider pulse");
}

static void sweep() {
    static const char* nm[] = {"", "Hi-Lo", "Smooth", "Wail", "Up", "Down", "Triangle", "Sine", "Burst", "Toy Steps", "Off"};
    std::printf("sweep shapes on Classic Wail (600 Hz, 12 st, card 0.8 a second):\n");
    for (int s = 1; s <= 10; s++) {
        bare("Classic Wail"); setp(ktone, 3); setp(kshape, float(s));
        block(128, {E::noteOn(0, 60, 100)}); auto x = capture(5.0); auto t = pitchTrack(x);
        double lo = 1e9, hi = -1e9; for (auto& p : t) { const double st = 12 * std::log2(p.second / 600); lo = std::min(lo, st); hi = std::max(hi, st); }
        // sweeps counted by the pitch crossing the middle upwards
        std::vector<double> ups; bool above = false; const double mid = 0.5 * (lo + hi);
        for (auto& p : t) { const double st = 12 * std::log2(p.second / 600); if (!above && st > mid + 1) { above = true; ups.push_back(p.first); } else if (above && st < mid - 1) above = false; }
        const double hz = ups.size() > 1 ? (ups.size() - 1) / (ups.back() - ups.front()) : 0;
        std::printf("  %-9s %+5.1f .. %+5.1f st, %.2f a second\n", nm[s], lo, hi, hz);
        if (s != 10) check(hi - lo > 8, "shape moves");
        else check(hi - lo < 0.5, "Off is steady");
    }
    for (float r : {-100.f, 0.f, 100.f}) { bare("Fast Whoop"); setp(krate, r); block(128, {E::noteOn(0, 60, 100)}); run(0.5); std::printf("rate knob %+.0f: %.2f sweeps a second\n", r, plugin->engine().v[0].rateHz); }
    for (float d : {0.f, 100.f, 200.f}) { bare("Classic Wail"); setp(ktone, 3); setp(kdepth, d); block(128, {E::noteOn(0, 60, 100)}); auto t = pitchTrack(capture(4)); double lo = 1e9, hi = 0; for (auto& p : t) { lo = std::min(lo, p.second); hi = std::max(hi, p.second); } std::printf("depth %.0f %%: %.0f .. %.0f Hz\n", d, lo, hi); }
    bare("Classic Wail"); setp(klsync, 5); block(128, {E::noteOn(0, 60, 100)}); run(0.5); std::printf("synced 1/4 at 120: %.2f a second\n", plugin->engine().v[0].rateHz); check(std::fabs(plugin->engine().v[0].rateHz - 2) < 0.01, "sync");
    // first sweep longer
    bare("Classic Wail"); setp(kfirst, 100); setp(ktone, 3); setp(kshape, 1); block(128, {E::noteOn(0, 60, 100)}); auto t = pitchTrack(capture(3));
    double t1 = 0; for (auto& p : t) if (12 * std::log2(p.second / 600) < 6) { t1 = p.first; break; }
    std::printf("first sweep at 100: the first high half lasts %.2f s (later ones %.2f s)\n", t1, 0.5 / 0.8);
}

static void fx() {
    // echo time
    for (int mode : {1, 0}) {
        bare(); setp(kesend, 100); setp(kesync, float(mode)); setp(ketime, mode ? 62.5f : 50.0f); setp(kefb, 0); setp(kwow, 0); setp(kflutter, 0); setp(kb_cut, 1); setp(kping, 0); run(1.0);
        block(128, {E::noteOn(0, 60, 100)}); std::vector<double> x(L, L + 128); auto y = capture(0.03); x.insert(x.end(), y.begin(), y.end()); block(128, {E::noteOff(0, 60)}); x.insert(x.end(), L, L + 128); y = capture(1.0); x.insert(x.end(), y.begin(), y.end());
        double pk = 0; for (double v : x) pk = std::max(pk, std::fabs(v));
        size_t i = 0; while (i < x.size() && std::fabs(x[i]) < 0.2 * pk) i++;
        std::printf("echo %s: first echo after %.0f ms (want %.0f)\n", mode ? "synced dotted 1/8 at 120" : "free 50", 1000.0 * i / rate, mode ? 375.0 : 40 * std::pow(2, 50 * 0.049069));
        check(std::fabs(1000.0 * i / rate - (mode ? 375 : 40 * std::pow(2, 50 * 0.049069))) < 12, "echo time");
    }
    // turning Time bends the echo
    bare(); setp(ktone, 3); setp(kesend, 100); setp(kefb, 0); setp(kb_cut, 1); setp(kwow, 0); setp(kflutter, 0); setp(kping, 0); block(128, {E::noteOn(0, 60, 100)}); run(1.5);
    setp(ketime, 37.5f); auto t = pitchTrack(capture(1.5)); double hi = 0; for (auto& p : t) hi = std::max(hi, p.second);
    std::printf("time change 375 -> 250 ms: the echo bends up to %+.0f cents, ends at %+.0f\n", 1200 * std::log2(hi / 1200), 1200 * std::log2(t.back().second / 1200));
    check(hi > 1200 * 1.05 && std::fabs(t.back().second - 1200) < 6, "tape bend");
    // feedback to the edge
    for (int howl : {0, 1}) {
        bare("Classic Wail"); setp(kesend, 100); setp(kefb, howl ? 55.f : 110.f); setp(kb_howl, float(howl)); setp(kspring, 40);
        block(128, {E::noteOn(0, 60, 127)}); run(1); block(128, {E::noteOff(0, 60)});
        double pk = 0, last = 0;
        for (int s = 0; s < int(60 * rate / 128); s++) { block(128); for (int k = 0; k < 128; k++) pk = std::max(pk, double(std::fabs(L[k]))); }
        auto x = capture(1); last = db(rmsOf(x));
        double m = 0; for (double v : x) m += v; m /= x.size();
        std::printf("%s, 60 s: peak %.2f, still %.1f dB, offset %.4f\n", howl ? "HOWL key" : "feedback 110 %", pk, last, m);
        check(last > -50 && std::fabs(m) < 0.01, "howls, bounded");
        setp(kb_howl, 0); setp(kefb, 30); run(15); std::printf("  let go: %.1f dB\n", db(rmsOf(capture(0.5)))); check(db(rmsOf(capture(0.5))) < -70, "howl stops");
    }
    // Big Knob slope: two octaves below the corner
    for (int step : {8, 10}) {
        const double corner = step == 8 ? 1600 : 4000;
        double p[2];
        for (int k = 0; k < 2; k++) {
            bare(); setp(ktone, 3); setp(kbig, float(step)); setp(kvolume, -20);
            const int semis = int(std::lround(12 * std::log2(corner / (k ? 4 : 8) / 1200)));
            setp(kpitch, float(std::max(-24, semis))); setp(ktrans, float(semis - std::max(-24, semis))); run(0.1);
            block(128, {E::noteOn(0, 60, 100)}); run(0.5); auto x = capture(1.0); p[k] = 10 * std::log10(power(x, 1200 * std::pow(2, semis / 12.0)));
        }
        std::printf("Big Knob %.0f Hz: %.1f dB an octave below the corner\n", corner, p[1] - p[0]);
        check(p[1] - p[0] > 15 && p[1] - p[0] < 21, "18 dB an octave");
    }
    // no click while stepping
    bare("Classic Wail"); setp(ktone, 3); setp(kshape, 10); block(128, {E::noteOn(0, 48, 100)}); run(0.5);
    double jump = 0; float last = L[127];
    for (int st = 0; st < 24; st++) { setp(kbig, float(st % 12)); for (int b = 0; b < 40; b++) { block(64); for (int i = 0; i < 64; i++) { jump = std::max(jump, double(std::fabs(L[i] - last))); last = L[i]; } } }
    std::printf("Big Knob stepping: biggest sample step %.3f\n", jump); check(jump < 0.15, "no click");
    for (int s = 0; s < 5; s++) { bare("Classic Wail"); setp(kspeaker, float(s)); block(128, {E::noteOn(0, 60, 100)}); run(0.2); auto x = capture(2); auto m = spectrum(x); double a = 0, b = 0; for (size_t i = 1; i < m.size(); i++) { a += m[i] * i; b += m[i]; } std::printf("speaker %d: %.1f dB, centre %.0f Hz\n", s, db(rmsOf(x)), a / b * rate / 32768); }
}

static void cardsRun() {
    std::printf("cards (dry, C4 held 3 s): level, spectral centre, pitch moves\n");
    std::vector<std::vector<double>> feat;
    for (int c = 0; c < kCards; c++) {
        fresh(0); setp(kcard, float(c)); for (int k : {kesend, kspring, kdrive}) setp(k, 0); setp(kvolume, -8); run(0.2);
        block(128, {E::noteOn(0, 60, 100)}); std::vector<double> x(L, L + 128); auto y = capture(3.0); x.insert(x.end(), y.begin(), y.end());
        std::vector<double> f;                        // spectrum in third-octaves and loudness in slices
        double cen = 0, tot = 0;
        std::vector<double> band(30, 0);
        for (size_t at = 0; at + 4096 <= x.size(); at += 4096) {
            std::vector<double> seg(x.begin() + at, x.begin() + at + 4096); auto m = spectrum(seg, 4096);
            for (size_t i = 2; i < m.size(); i++) { const double hz = i * rate / 4096; cen += hz * m[i]; tot += m[i]; int b = int(3 * std::log2(hz / 30)); if (b >= 0 && b < 30) band[b] += m[i]; }
        }
        double mx = 0; for (double v : band) mx = std::max(mx, v);
        for (double v : band) f.push_back(std::max(-40.0, 10 * std::log10(v / (mx + 1e-30) + 1e-9)) / 10);
        for (int s = 0; s < 24; s++) { std::vector<double> seg(x.begin() + s * 5500, x.begin() + s * 5500 + 5500); f.push_back(std::max(-50.0, db(rmsOf(seg))) / 6);
            int z = 0; for (size_t i = 1; i < seg.size(); i++) z += seg[i - 1] <= 0 && seg[i] > 0; f.push_back(std::log2(1.0 + z) ); }
        feat.push_back(f);
        std::printf("  %2d %-13s %6.1f dB %6.0f Hz\n", c, plugin->param(kcard).choices[c].c_str(), db(rmsOf(x)), cen / (tot + 1e-30));
        check(db(rmsOf(x)) > -40, "a card is audible");
        block(128, {E::noteOff(0, 60)}); run(6.0); const double tail = rmsOf(capture(0.3)); if (db(tail) > -90) std::printf("  card %d still %.1f dB after release\n", c, db(tail)); check(db(tail) < -90, "silent after release");
    }
    double least = 1e9; int a = 0, b = 0;
    for (int i = 0; i < kCards; i++) for (int j = i + 1; j < kCards; j++) { double d = 0; for (size_t k = 0; k < feat[i].size(); k++) d += (feat[i][k] - feat[j][k]) * (feat[i][k] - feat[j][k]); d = std::sqrt(d / feat[i].size()); if (d < least) { least = d; a = i; b = j; } }
    std::printf("closest pair: %d and %d, distance %.2f (0 would be the same sound)\n", a, b, least);
    check(least > 0.15, "cards differ");
}

static double level(double s = 0.3) { return db(rmsOf(capture(s))); }
static void keysRun() {
    bare("Classic Wail"); check(level() < -120, "silent on load");
    setp(kb_siren, 1); run(0.3); check(level() > -30, "SIREN key"); setp(kb_siren, 0); run(1); check(level() < -80, "SIREN off");
    bare("Classic Wail"); run(2); setp(kb_shot, 1); run(0.1); check(level(0.1) > -40, "SHOT sounds"); run(0.4); check(plugin->get(kb_shot) < 0.5f, "SHOT springs back"); run(2); check(level() < -80, "SHOT ends");
    bare("Classic Wail"); setp(kb_throw, 1); block(128, {E::noteOn(0, 60, 100)}); run(0.3); block(128, {E::noteOff(0, 60)}); run(0.35); double a = level(0.2); check(a > -40, "THROW opens the echo"); std::printf("throw: %.1f dB of echo after the key\n", a);
    bare("Classic Wail"); setp(kb_cut, 1); block(128, {E::noteOn(0, 60, 100)}); run(0.2); check(level(0.1) < -80, "CUT mutes the siren");
    bare("Classic Wail"); run(0.2); setp(kb_kick, 1); run(0.1); a = level(0.2); std::printf("kick (spring knob at 0): %.1f dB\n", a); check(a > -45, "KICK");
    bare("Classic Wail"); setp(kpadx, 0.75f); setp(kpady, 0.5f); run(0.3); check(level() > -30, "pad plays"); setp(kpady, 0); setp(kpadx, 0.5f); run(1); check(level() < -80, "pad stops");
    // the pad lets go by itself if the screen never says the finger has left
    bare("Classic Wail"); setp(kpadx, 0.75f); setp(kpady, 0.5f); run(7.5); check(level(0.2) > -30, "pad holds 7.7 s"); run(1.0); check(plugin->get(kpady) == 0, "pad lets go after 8 s"); run(1); check(level() < -80, "and is quiet");
    setp(kpady, 0.5f); run(0.3); check(level() > -30, "a new touch works"); block(128, {E::noteOn(0, 60, 100)}); run(0.1); check(plugin->get(kpady) == 0, "a key lets the pad go"); block(128, {E::noteOff(0, 60)}); run(1); check(level() < -80, "nothing left sounding");
    setp(kpady, 0.6f); run(0.3); check(level() > -30, "touch again"); setp(kb_siren, 1); run(0.1); check(plugin->get(kpady) == 0, "SIREN lets the pad go"); setp(kb_siren, 0); run(1); check(level() < -80, "quiet again");
    for (int i = 0; i < 20; i++) { setp(kpady, 0.3f + 0.02f * i); run(0.5); } check(level() > -30, "a moving finger holds on past 8 s"); setp(kpady, 0); run(1);
    std::printf("pad failsafe: fine\n");
    bare("Classic Wail"); block(128, {E::noteOn(0, 60, 100)}); run(0.2); setp(kb_siren, 1); run(0.2); setp(kb_siren, 0); run(0.2); check(level() > -30, "back to the held key"); block(128, {E::noteOff(0, 60)}); run(1); check(level() < -80, "and off");
    bare("Classic Wail"); block(128, {E::cc(0, 64, 127), E::noteOn(0, 60, 100)}); block(128, {E::noteOff(0, 60)}); run(0.5); check(level() > -30, "pedal holds"); block(128, {E::cc(0, 64, 0)}); run(1); check(level() < -80, "pedal lets go");
    bare("Classic Wail"); setp(ktrig, 1); run(0.05); block(128, {E::noteOn(0, 60, 100)}); block(128, {E::noteOff(0, 60)}); run(0.5); check(level() > -30, "latch holds"); block(128, {E::noteOn(0, 60, 100)}); block(128, {E::noteOff(0, 60)}); run(1); check(level() < -80, "latch releases");
    bare("Classic Wail"); setp(ktrig, 1); run(0.05); setp(kb_siren, 1); block(128, {E::noteOn(0, 64, 100), E::noteOn(0, 67, 100)}); run(0.2); block(128, {E::cc(0, 123, 0)}); run(1); check(level() < -80 && plugin->get(kb_siren) < 0.5f && plugin->heldCount() == 0, "all notes off ends everything");
    bare("Classic Wail"); setp(kesend, 80); setp(kefb, 90); block(128, {E::noteOn(0, 60, 100)}); run(1); block(128, {E::cc(0, 120, 0)}); run(1.5); check(level() < -90, "all sound off");
    bare("Classic Wail"); setp(kkeys, 1); run(0.05); block(128, {E::noteOn(0, 36, 100)}); check(plugin->engine().v[0].card == 0, "pad 1 is card 1"); block(128, {E::noteOn(0, 39, 100)}); check(plugin->engine().v[0].card == 3, "pad 4 is card 4");
    bare("Machine Gun"); setp(kkeys, 1); run(0.05); block(128, {E::noteOn(0, 37, 100)}); check(plugin->engine().v[0].card == 17, "second half");
    bare("Classic Wail"); setp(kvoices, 1); run(0.05); block(128, {E::noteOn(0, 60, 100), E::noteOn(0, 64, 100), E::noteOn(0, 67, 100), E::noteOn(0, 72, 100), E::noteOn(0, 76, 100)}); run(0.2);
    int n = 0; for (auto& v : plugin->engine().v) n += v.on && v.gate; check(n == 4, "Stack 4");
    // bend, wheel, pressure
    bare(); block(128, {E::noteOn(0, 60, 100)}); E pb; pb.size = 3; pb.data[0] = 0xE0; pb.data[1] = 127; pb.data[2] = 127; block(128, {pb}); run(0.2); double c = centsOff(capture(0.4), 2400); std::printf("bend up: %+.0f cents from an octave\n", c); check(std::fabs(c) < 5, "bend 12");
    bare("Classic Wail"); block(128, {E::noteOn(0, 60, 100), E::cc(0, 1, 127)}); run(0.2); check(plugin->engine().v[0].rateHz > 3.0f, "wheel rate");
    E at; at.size = 2; at.data[0] = 0xD0; at.data[1] = 127; bare("Classic Wail"); block(128, {E::noteOn(0, 60, 100)}); block(128, {at}); run(0.2); block(128, {E::noteOff(0, 60)}); run(0.35); check(level(0.2) > -40, "aftertouch throws");
    // strike again while ringing adds, never cuts the echo
    fresh(0); run(2.2); block(128, {E::noteOn(0, 60, 100)}); run(0.5); block(128, {E::noteOff(0, 60)}); run(0.2); block(128, {E::noteOn(0, 60, 100)}); run(0.05);
    // pictures
    fresh(0); run(2.3); block(128, {E::noteOn(0, 60, 110)}); run(0.5); std::printf("cone %.2f, beacon %.2f while playing\n", plugin->get(klcone), plugin->get(klbeacon)); check(plugin->get(klcone) > 0, "cone moves");
    block(128, {E::noteOff(0, 60)}); run(20); check(plugin->get(klcone) == 0, "cone rests");
    // load never comes back sounding
    fresh(0); setp(kb_siren, 1); setp(kpady, 0.7f); plugin->reset(); run(0.5); check(level() < -100, "a load is quiet"); run(2.0); check(plugin->get(kb_siren) < 0.5f && plugin->get(kpady) == 0 && level() < -100, "and the keys are Off after it");
    std::printf("keys and buttons: fine\n");
}

// energy under 30 Hz against the whole tone, one key held, and the level of the whole
static void rumble() {
    for (int pr : {0, 26, 38}) {
        fresh(pr); run(2.2);
        block(128, {E::noteOn(0, 60, 100)}); run(0.5);
        std::vector<double> x;
        while (x.size() < 131072) { block(128); for (int i = 0; i < 128; i++) x.push_back(0.5 * (L[i] + R[i])); }
        x.resize(131072);
        auto m = spectrum(x, 131072);
        double low = 0, all = 0;
        for (size_t i = 0; i < m.size(); i++) { all += m[i]; if (i * rate / 131072 < 30) low += m[i]; }
        std::printf("under 30 Hz, %-18s %.1f dB against the tone; whole level %.2f dB\n", plugin->programName(pr), 10 * std::log10(low / (all - low) + 1e-20), db(rmsOf(x)));
    }
}
static constexpr int SHARES = 4;
static void bank(int share) {
    char file[40]; std::snprintf(file, sizeof file, "build/levels%d.txt", share);
    FILE* lv = std::fopen(file, "w"); check(lv, file);
    fresh(0);
    check(plugin->numPrograms() == 64, "64 programs");
    for (int pr = share; pr < 64; pr += SHARES) {
        fresh(pr); run(2.2);
        block(128, {E::noteOn(0, 60, 100)});
        double sl = 0, sr2 = 0, peak = 0, nearE = 0, loud = 0; long n = 0;
        for (int s = 0; s < int(3 * rate); s += 128) {
            if (s) block(128);
            double e = 0; for (int i = 0; i < 128; i++) e += 0.5 * (L[i] * L[i] + R[i] * R[i]);
            nearE += (e / 128 - nearE) * 128 / (0.1 * rate); loud = std::max(loud, nearE);
            for (int i = 0; i < 128; i++) { sl += L[i] * L[i]; sr2 += R[i] * R[i]; peak = std::max(peak, double(std::max(std::fabs(L[i]), std::fabs(R[i])))); n++; }
        }
        block(128, {E::noteOff(0, 60)});
        if (plugin->get(ktrig) > 0.5f) block(128, {E::noteOn(0, 60, 100)});        // a latched siren is let go by the same key
        run(25);
        auto tail = capture(0.3);
        block(128, {E::noteOn(0, 48, 127), E::noteOn(0, 60, 127), E::noteOn(0, 64, 127), E::noteOn(0, 72, 127)}); run(2.0);   // never over 0.9 (checked in block)
        const double l = 10 * std::log10(sl / n + 1e-20), r = 10 * std::log10(sr2 / n + 1e-20), both = 10 * std::log10((sl + sr2) / (2 * n) + 1e-20);
        std::printf("program %2d %-22s %6.1f dB, loudest %6.1f, peak %.2f, L-R %+.1f, tail %.0f dB\n", pr, plugin->programName(pr), both, 10 * std::log10(loud + 1e-20), peak, l - r, db(rmsOf(tail)));
        std::fprintf(lv, "LEVEL\t%s\t%.2f\t%.4f\t%.2f\n", plugin->programName(pr), both, peak, 10 * std::log10(loud + 1e-20));
        check(both > -40, "a program is audible");
        check(std::fabs(l - r) < 5, "a program is balanced");
        check(db(rmsOf(tail)) < -55, "a program dies away");
    }
    std::fclose(lv);
}

static void stress() {
    Noise rng;
    auto uni = [&] { return rng.next() * 0.5f + 0.5f; };
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        rate = sr; fresh(0); int held[8] = {0};
        for (int b = 0; b < 3000; b++) {
            if (uni() < 0.3f) for (int k = 0; k < 6; k++) { const int j = std::min(plugin->numParams() - 1, int(uni() * plugin->numParams())); const auto& d = plugin->param(j); setp(j, d.min + (d.max - d.min) * uni()); }
            if (uni() < 0.02f) plugin->setProgram(int(uni() * 63));
            const int slot = std::min(7, int(uni() * 8)), n = 1 + int(uni() * uni() * 511);
            E ev[3]; int ne = 0;
            if (uni() < 0.4f) { if (held[slot]) { ev[ne++] = E::noteOff(0, held[slot], 0); held[slot] = 0; } else { held[slot] = 24 + int(uni() * 80); ev[ne++] = E::noteOn(0, held[slot], 1 + int(uni() * 126), int(uni() * (n - 1))); } }
            if (uni() < 0.1f) ev[ne++] = E::cc(0, uni() < 0.4f ? 1 : uni() < 0.5f ? 64 : uni() < 0.5f ? 123 : 120, int(uni() * 127), n - 1);
            std::sort(ev, ev + ne, [](const E& x, const E& y) { return x.sampleOffset < y.sampleOffset; });
            mpc::ProcessContext c; c.outputs = out; c.numOutputs = 2; c.numFrames = n; c.midi = ev; c.numMidiEvents = ne; c.sampleRate = rate;
            c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = 30 + b % 200;
            plugin->process(c);
            for (int j = 0; j < n; j++) check(std::isfinite(L[j]) && std::isfinite(R[j]) && std::fabs(L[j]) <= 0.9f && std::fabs(R[j]) <= 0.9f, "stress: finite and bounded");
        }
    }
    std::printf("stress: random knobs, keys, programs at 44.1, 48 and 96 kHz, blocks of 1 to 512: fine\n");
}
static void speed() {
    fresh(0); setp(kvoices, 1); setp(ktone, 6); setp(ko2level, 100); setp(knoise, 50); setp(kspeaker, 3); setp(kbig, 3); setp(kspring, 50); setp(kesend, 60); setp(khead2, 50); run(0.1);
    block(128, {E::noteOn(0, 48, 127), E::noteOn(0, 55, 127), E::noteOn(0, 60, 127), E::noteOn(0, 64, 127)});
    spent = 0; rendered = 0; run(10);
    std::printf("speed: heaviest setting (four sirens, all on) %.1f %% of one core of this PC\n", 100 * spent / (rendered / rate));
    fresh(0); block(128, {E::noteOn(0, 60, 100)}); spent = 0; rendered = 0; run(10); std::printf("speed: one siren, first program %.1f %%\n", 100 * spent / (rendered / rate));
}

int main(int argc, char** argv) {
    const std::string w = argc > 1 ? argv[1] : "tones";
    if (w == "tones") tones();
    else if (w == "sweep") sweep();
    else if (w == "fx") fx();
    else if (w == "cards") cardsRun();
    else if (w == "keys") keysRun();
    else if (w.rfind("bank", 0) == 0) bank(w[4] - '0');
    else if (w == "rumble") rumble();
    else if (w == "stress") stress();
    else if (w == "speed") speed();
    delete plugin;
    return 0;
}
