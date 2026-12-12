// Effect-mode tests on the engine (no JUCE): silence in = silence out, dry/wet, latency, ceiling, stability.
#include "../src/alm_engine.hpp"
#include <cstdio>
using namespace alm;
static int fails = 0;
static void ok(bool c, const char* m) { std::printf("%s %s\n", c ? "PASS" : "FAIL", m); if (!c) ++fails; }
static void neutral(Engine& e) {              // clean-ish effect: open filter, light drive, nothing else
    e.p.mode = 1; e.p.filter_cut = 0.99; e.p.drive = 0.8; e.p.tension = 0; e.p.stress = 0; e.p.fatigue = 0; e.p.mood = 0;
    e.p.feedback = 0; e.p.cavity_size = 0; e.p.noise_mix = 0.4; e.p.master = 1.0; e.p.fx_in = 1.0; e.p.fx_wet = 1.0;
    e.p.hsh_mix = 0; e.p.in_level = 0; e.p.gen_level = 0; e.p.metal_level = 0;
}
static std::vector<float> run(Engine& e, const std::vector<float>& in, int blk) {
    std::vector<float> out(in.size());
    for (size_t i = 0; i < in.size(); i += (size_t) blk) { int m = (int) std::min<size_t>((size_t) blk, in.size() - i); e.process(in.data() + i, out.data() + i, m); }
    return out;
}
static double rms(const std::vector<float>& v, size_t a = 0, size_t b = 0) { if (!b) b = v.size(); double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return std::sqrt(s / double(b - a)); }
int main() {
    const double fs = 48000; const int N = (int) fs * 3;
    std::vector<float> sine(N), zeros(N, 0.0f);
    for (int i = 0; i < N; ++i) sine[(size_t) i] = 0.3f * (float) std::sin(2 * kPi * 440.0 * i / fs);

    // 1 silence in = silence out, even with every self-noisy feature on
    {
        Engine e; neutral(e); e.p.tape_hiss = 1; e.p.tape_wobble = 1; e.p.hsh_mix = 1; e.p.hsh_crumb = 1; e.p.hsh_fb = 1; e.p.hsh_gate = 1;
        e.p.noise_mix = 1; e.p.gen_level = 1; e.p.metal_level = 1; e.p.metal_scrape = 1; e.p.metal_hit = 1; e.p.scr_mix = 1; e.p.scr_fb = 1;
        e.p.feedback = 0.95; e.p.rm_mix = 1; e.p.in_level = 1;
        e.prepare(fs, 5);
        auto a = run(e, zeros, 512); double m = 0; for (float v : a) m = std::max(m, (double) std::fabs(v));
        ok(m == 0.0, "no input -> output exactly 0 with noise, generator, metal, tape hiss, crumble, feedback all on");
        std::vector<float> out(512); for (int i = 0; i < 100; ++i) e.process(nullptr, out.data(), 512); m = 0; for (float v : out) m = std::max(m, (double) std::fabs(v));
        ok(m == 0.0, "no input bus at all (nullptr) -> output exactly 0");
    }
    // 2 clean pass: the input is what we hear (440 Hz stays 440 Hz, level close)
    {
        Engine e; neutral(e); e.prepare(fs, 5);
        auto o = run(e, sine, 512);
        // find dominant frequency in the second half
        const int L = 1 << 15; double best = 0; int bk = 0;
        for (int k = 100; k < 2000; ++k) { double re = 0, im = 0; for (int i = 0; i < L; i += 2) { double ph = 2 * kPi * k * i / L; double x = o[(size_t) (N / 2 + i)]; re += x * std::cos(ph); im += x * std::sin(ph); } double mg = re * re + im * im; if (mg > best) { best = mg; bk = k; } }
        const double f = bk * fs / L;
        const double ratio = rms(o, (size_t) N / 2, (size_t) N) / rms(sine, (size_t) N / 2, (size_t) N);
        std::printf("   dominant %.1f Hz, level ratio %.2f\n", f, ratio);
        ok(std::fabs(f - 440.0) < 5.0 && ratio > 0.5 && ratio < 1.6, "sine in -> same pitch out, level within -6 / +4 dB");
    }
    // 3 wet = 0 gives the dry input, delayed by LATENCY, times Master (oversampling on and off)
    for (int os = 0; os < 2; ++os) {
        Engine e; neutral(e); e.p.fx_wet = 0.0; e.p.master = 0.7; e.p.oversample = os; e.p.hsh_mix = 1; e.p.hsh_gain = 1; e.p.rm_mix = 1; e.prepare(fs, 5);
        auto o = run(e, sine, 300); double md = 0;
        for (int i = LATENCY + 600; i < N; ++i) md = std::max(md, (double) std::fabs(o[(size_t) i] - 0.7f * sine[(size_t) (i - LATENCY)]));
        char m[160]; std::snprintf(m, sizeof m, "dry/wet = 0 -> dry x Master delayed %d samples, oversample %d (max diff %.1e)", LATENCY, os, md);
        ok(md < 1e-5, m);
    }
    // 4 latency of the wet path equals LATENCY (so dry and wet line up), both oversampling settings
    for (int os = 0; os < 2; ++os) {
        Engine e; neutral(e); e.p.oversample = os; e.p.drive = 0.3; e.prepare(fs, 5);
        std::vector<float> imp(4096, 0.0f); imp[1000] = 0.2f;
        auto o = run(e, imp, 512); int pk = 0; for (int i = 0; i < 4096; ++i) if (std::fabs(o[(size_t) i]) > std::fabs(o[(size_t) pk])) pk = i;
        char m[120]; std::snprintf(m, sizeof m, "impulse latency oversample %d: peak %d samples after input (expect %d +-1)", os, pk - 1000, LATENCY);
        ok(std::abs(pk - 1000 - LATENCY) <= 1, m);
    }
    // 5 Master is still the ceiling, even with the dry path
    {
        Engine e; neutral(e); e.p.master = 0.4; e.p.hsh_mix = 1; e.p.hsh_gain = 1; e.p.hsh_loud = 1; e.p.fx_in = 8; e.p.fx_wet = 0.5; e.prepare(fs, 5);
        std::vector<float> loud(N); for (int i = 0; i < N; ++i) loud[(size_t) i] = 0.9f * (float) std::sin(2 * kPi * 100.0 * i / fs);
        auto o = run(e, loud, 512); double m = 0; for (size_t i = 6000; i < o.size(); ++i) m = std::max(m, (double) std::fabs(o[i]));
        char buf[100]; std::snprintf(buf, sizeof buf, "Master 0.4, Harsh max, input +18 dB: peak %.3f <= 0.4 (+dry share)", m);
        ok(m <= 0.4 * 1.0001 + 0.4 * 0.5 * 0.9 + 1e-3, buf);
    }
    // 6 tail: after the input stops the effect falls silent by itself
    {
        Engine e; neutral(e); e.p.feedback = 0.8; e.p.hsh_mix = 1; e.p.tape_hiss = 0.8; e.p.hsh_crumb = 1; e.prepare(fs, 5);
        std::vector<float> in((size_t) fs * 14, 0.0f); Rng r; r.seed(3); for (int i = 0; i < (int) fs; ++i) in[(size_t) i] = 0.3f * (float) r.normal();
        auto o = run(e, in, 512); double tail = 0; for (size_t i = (size_t) fs * 8; i < o.size(); ++i) tail = std::max(tail, (double) std::fabs(o[i]));
        char m[100]; std::snprintf(m, sizeof m, "silent after the input stops: peak after 8 s = %.1e", tail);
        ok(tail < 1e-4, m);
    }
    // 7 block-size invariance with input (deterministic mode, constant parameters)
    {
        Engine a, b; neutral(a); neutral(b); a.deterministic = b.deterministic = true; a.p.rm_mix = b.p.rm_mix = 0.6; a.p.feedback = b.p.feedback = 0.4;
        a.prepare(fs, 9); b.prepare(fs, 9);
        auto x = run(a, sine, 4096); auto y = run(b, sine, 64); double md = 0; for (size_t i = 0; i < x.size(); ++i) md = std::max(md, (double) std::fabs(x[i] - y[i]));
        char m[100]; std::snprintf(m, sizeof m, "block sizes 4096 vs 64 give the same audio (max diff %.1e)", md); ok(md < 1e-5, m);
    }
    // 8 switching modes and hostile settings while audio runs
    {
        Engine e; neutral(e); e.prepare(fs, 11); Rng r; r.seed(1); std::vector<float> in(777), out(777); bool fin = true;
        for (int it = 0; it < 400; ++it) {
            for (auto& v : in) v = (float) r.uniform(-4, 4);
            e.p.mode = (it / 7) % 2; e.p.fx_wet = r.uniform(-1, 2); e.p.fx_in = (it % 11 == 0) ? 1e6 : r.uniform(0, 5);
            e.p.hsh_mix = r.coin(); e.p.rm_mix = r.coin(); e.p.feedback = r.uniform(0, 1.2); e.p.oversample = r.coin();
            e.process(in.data(), out.data(), 777); for (float v : out) if (!std::isfinite(v) || std::fabs(v) > 4.5f) fin = false;
        }
        ok(fin, "mode switching, huge input gain, wet out of range, odd block size: always finite");
    }
    // 9 very low / very high sample rates with the harshest settings: finite AND really producing sound (not just guarded silence)
    for (double rate : { 8000.0, 11025.0, 22050.0, 48000.0, 192000.0, 384000.0 }) {
        Engine e; neutral(e); e.p.hsh_mix = 1; e.p.hsh_fb = 0.8; e.p.hsh_tone = 8000; e.p.hsh_gain = 1; e.p.scr_mix = 1; e.p.scr_fb = 0.5;
        e.p.scr_cut = 12000; e.p.tape_wobble = 1; e.p.rm_mix = 1; e.p.rm_freq = 4000; e.prepare(rate, 3);
        std::vector<float> in((size_t) rate), out((size_t) rate); for (int i = 0; i < (int) rate; ++i) in[(size_t) i] = 0.5f * (float) std::sin(2 * kPi * 220.0 * i / rate);
        e.process(in.data(), out.data(), (int) rate);
        double rms = 0; bool fin = true; for (float v : out) { if (!std::isfinite(v)) fin = false; rms += v * v; }
        rms = std::sqrt(rms / out.size());
        char m[120]; std::snprintf(m, sizeof m, "sample rate %.0f Hz, Harsh tone 8000: finite, rms %.3f (not silent)", rate, rms);
        ok(fin && rms > 0.01, m);
    }
    // 10 pedals: 10-band EQ gain at each band centre (Pre and Post), HM-2 behaviour, ceiling, off = untouched
    {
        static const double F[10] = {31.5, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
        auto rmsAt = [&](int mode, int band, double gdb, double f) {
            Engine e; neutral(e); e.deterministic = true; e.p.eq_mode = mode;
            double* bands[10] = { &e.p.eq_31, &e.p.eq_63, &e.p.eq_125, &e.p.eq_250, &e.p.eq_500, &e.p.eq_1k, &e.p.eq_2k, &e.p.eq_4k, &e.p.eq_8k, &e.p.eq_16k };
            if (band >= 0) *bands[band] = gdb;
            e.prepare(fs, 4);
            std::vector<float> in((size_t) fs * 2); for (size_t i = 0; i < in.size(); ++i) in[i] = 0.02f * (float) std::sin(2 * kPi * f * (double) i / fs);
            auto o = run(e, in, 512); double acc = 0; size_t c = 0; for (size_t i = o.size() / 2; i < o.size(); ++i) { acc += (double) o[i] * o[i]; ++c; }
            return std::sqrt(acc / (double) c);
        };
        for (int mode : { 1, 2 }) {
            bool good = true; double worst = 0;
            for (int b = 0; b < 10; ++b) {
                const double flat = rmsAt(mode, -1, 0, F[b]);
                const double up = rmsAt(mode, b, 12, F[b]), dn = rmsAt(mode, b, -12, F[b]);
                const double gu = 20 * std::log10(up / flat), gd = 20 * std::log10(dn / flat);
                worst = std::max(worst, std::max(std::fabs(gu - 12), std::fabs(gd + 12)));
                if (std::fabs(gu - 12) > 1.0 || std::fabs(gd + 12) > 1.0) good = false;
            }
            char m[120]; std::snprintf(m, sizeof m, "EQ %s: every band gives +-12 dB at its centre (worst error %.2f dB)", mode == 1 ? "Pre" : "Post", worst);
            ok(good, m);
        }
        // neighbour bands overlap smoothly: a +12 dB band at 1 kHz still lifts 707 Hz and 1.4 kHz by 3..10 dB, far bands under 1.5 dB
        {
            const double flat = rmsAt(2, -1, 0, 707), nb = rmsAt(2, 5, 12, 707), far = rmsAt(2, 5, 12, 125);
            const double fflat = rmsAt(2, -1, 0, 125);
            const double a = 20 * std::log10(nb / flat), c = 20 * std::log10(far / fflat);
            char m[120]; std::snprintf(m, sizeof m, "EQ shape: +12 dB at 1 kHz gives %.1f dB at 707 Hz and %.2f dB at 125 Hz", a, c);
            ok(a > 3 && a < 10 && std::fabs(c) < 1.5, m);
        }
        // off = exactly untouched, HM-2 off = exactly untouched
        {
            Engine a, b; neutral(a); neutral(b); a.deterministic = b.deterministic = true; b.p.eq_mode = 0; b.p.hm_mix = 0; b.p.eq_500 = 9; b.p.hm_dist = 1; a.prepare(fs, 6); b.prepare(fs, 6);
            auto x = run(a, sine, 512); auto y = run(b, sine, 512); double md = 0; for (size_t i = 0; i < x.size(); ++i) md = std::max(md, (double) std::fabs(x[i] - y[i]));
            char m[100]; std::snprintf(m, sizeof m, "EQ off + HM-2 off: output identical (max diff %.1e)", md); ok(md == 0.0, m);
        }
        // switching the HM-2 on slowly must not move the timing: Amount 0 vs 0.001 stay within 1% of the signal
        {
            Engine a, b; neutral(a); neutral(b); a.deterministic = b.deterministic = true; a.p.hm_mix = 0.0; b.p.hm_mix = 0.001; a.prepare(fs, 8); b.prepare(fs, 8);
            auto x = run(a, sine, 512); auto y = run(b, sine, 512); double md = 0, pk = 0; for (size_t i = 0; i < x.size(); ++i) { md = std::max(md, (double) std::fabs(x[i] - y[i])); pk = std::max(pk, (double) std::fabs(x[i])); }
            char m[120]; std::snprintf(m, sizeof m, "HM-2 Amount 0 vs 0.001: max diff %.4f of peak %.3f (no timing jump)", md, pk); ok(md < 0.02 * pk + 1e-4, m);
        }
        // ---- Big Muff
        {
            auto bm = [&](double sus, double tone, double lvl, double f, double amp) {
                Engine e; neutral(e); e.deterministic = true; e.p.bm_mix = 1; e.p.bm_sustain = sus; e.p.bm_tone = tone; e.p.bm_level = lvl; e.prepare(fs, 4);
                std::vector<float> in((size_t) fs * 2); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (amp * std::sin(2 * kPi * f * (double) i / fs));
                auto o = run(e, in, 512); double acc = 0, pk = 0; size_t c = 0; for (size_t i = o.size() / 2; i < o.size(); ++i) { acc += (double) o[i] * o[i]; pk = std::max(pk, (double) std::fabs(o[i])); ++c; }
                return std::pair<double, double>(std::sqrt(acc / (double) c), pk);
            };
            // Big Muff off = untouched even with its knobs turned
            Engine a, b2; neutral(a); neutral(b2); a.deterministic = b2.deterministic = true; b2.p.bm_mix = 0; b2.p.bm_sustain = 1; b2.p.bm_tone = 1; a.prepare(fs, 6); b2.prepare(fs, 6);
            auto x = run(a, sine, 512); auto y = run(b2, sine, 512); double md = 0; for (size_t i = 0; i < x.size(); ++i) md = std::max(md, (double) std::fabs(x[i] - y[i]));
            char m0[100]; std::snprintf(m0, sizeof m0, "Big Muff off: output identical (max diff %.1e)", md); ok(md == 0.0, m0);
            // sustain = compression: a 26 dB louder input comes out less than 10 dB louder at Sustain 1
            auto q = bm(1.0, 0.5, 1.0, 220, 0.01), l = bm(1.0, 0.5, 1.0, 220, 0.2);
            const double comp = 20 * std::log10(l.first / q.first);
            char m1[120]; std::snprintf(m1, sizeof m1, "Big Muff sustain 1: input +26 dB -> output only %+.1f dB (compression)", comp); ok(comp < 10.0 && comp > 0.0, m1);
            // sustain knob changes how much is clipped: at a quiet input the output is much louder at 1 than at 0.3
            auto lo = bm(0.3, 0.5, 1.0, 220, 0.01), hi = bm(1.0, 0.5, 1.0, 220, 0.01);
            char m2[120]; std::snprintf(m2, sizeof m2, "Big Muff Sustain 0.3 -> 1.0 at a quiet input: %+.1f dB", 20 * std::log10(hi.first / lo.first)); ok(hi.first > 3.0 * lo.first, m2);
            // tone: mid scoop. At 900 Hz, Tone 0.5 is below both Tone 0 and Tone 1 (small signal, linear regime)
            const double m0t = bm(0.5, 0.0, 1.0, 900, 1e-3).first, m5t = bm(0.5, 0.5, 1.0, 900, 1e-3).first, m1t = bm(0.5, 1.0, 1.0, 900, 1e-3).first;
            const double lo2 = bm(0.5, 0.5, 1.0, 120, 1e-3).first, hi2 = bm(0.5, 0.5, 1.0, 3500, 1e-3).first;
            char m3[160]; std::snprintf(m3, sizeof m3, "Big Muff tone at 900 Hz: Tone 0 %.1f, 0.5 %.1f, 1 %.1f dB; (0.5: 120 Hz %.1f, 3.5 kHz %.1f dB)", 20 * std::log10(m0t / m5t), 0.0, 20 * std::log10(m1t / m5t), 20 * std::log10(lo2 / m5t), 20 * std::log10(hi2 / m5t));
            ok(m5t < 0.7 * m0t && m5t < 0.7 * m1t, m3);
            // ceiling at maximum
            auto big = bm(1.0, 1.0, 1.0, 110, 0.7); char m4[100]; std::snprintf(m4, sizeof m4, "Big Muff at maximum: rms %.3f, peak %.3f <= 1", big.first, big.second); ok(big.second <= 1.0001 && big.first > 0.05, m4);
            // fuzz character: strong harmonics, and 3rd/1st grows with sustain
            auto harm = [&](double sus) { Engine e; neutral(e); e.deterministic = true; e.p.bm_mix = 1; e.p.bm_sustain = sus; e.p.bm_tone = 0.5; e.prepare(fs, 4);
                std::vector<float> in((size_t) fs); for (size_t i = 0; i < in.size(); ++i) in[i] = 0.1f * (float) std::sin(2 * kPi * 220.0 * (double) i / fs);
                auto o = run(e, in, 512); double s1 = 0, c1 = 0, s3 = 0, c3 = 0; for (size_t i = o.size() / 2; i < o.size(); ++i) { const double t = (double) i / fs; s1 += o[i] * std::sin(2 * kPi * 220 * t); c1 += o[i] * std::cos(2 * kPi * 220 * t); s3 += o[i] * std::sin(2 * kPi * 660 * t); c3 += o[i] * std::cos(2 * kPi * 660 * t); }
                return std::hypot(s3, c3) / std::hypot(s1, c1); };
            const double hlow = harm(0.3), hhigh = harm(1.0);
            char m5[100]; std::snprintf(m5, sizeof m5, "Big Muff harmonics: 3rd/1st %.2f at Sustain 0.3, %.2f at 1.0", hlow, hhigh); ok(hhigh > 0.1 && hhigh >= hlow, m5);
            // no timing jump when it is switched on slowly
            Engine c, d; neutral(c); neutral(d); c.deterministic = d.deterministic = true; c.p.bm_mix = 0.0; d.p.bm_mix = 0.001; c.prepare(fs, 8); d.prepare(fs, 8);
            auto u = run(c, sine, 512); auto w = run(d, sine, 512); double mdd = 0, pk = 0; for (size_t i = 0; i < u.size(); ++i) { mdd = std::max(mdd, (double) std::fabs(u[i] - w[i])); pk = std::max(pk, (double) std::fabs(u[i])); }
            char m6[120]; std::snprintf(m6, sizeof m6, "Big Muff Amount 0 vs 0.001: max diff %.4f of peak %.3f (no timing jump)", mdd, pk); ok(mdd < 0.02 * pk + 1e-4, m6);
        }
        // both pedals on together: finite, bounded, dry/wet=0 still the dry input delayed by the total latency
        {
            Engine e; neutral(e); e.p.bm_mix = 1; e.p.hm_mix = 1; e.p.hm_dist = 1; e.p.bm_sustain = 1; e.p.eq_mode = 2; e.p.eq_63 = 12; e.p.master = 1.0; e.prepare(fs, 9);
            auto o = run(e, sine, 512); double m = 0; bool fin = true; for (float v : o) { if (!std::isfinite(v)) fin = false; m = std::max(m, (double) std::fabs(v)); }
            ok(fin && m <= 1.0001 && rms(o, o.size() / 2) > 0.05, "Big Muff + HM-2 + EQ together: finite, <= 1, sounding");
        }
        // ---- Fuzz wah
        {
            auto fw = [&](double pedal, double bal, double fuzz, double f, double amp) {
                Engine e; neutral(e); e.deterministic = true; e.p.fw_mix = 1; e.p.fw_pedal = pedal; e.p.fw_balance = bal; e.p.fw_fuzz = fuzz; e.p.fw_level = 1.0; e.prepare(fs, 4);
                std::vector<float> in((size_t) fs * 2); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (amp * std::sin(2 * kPi * f * (double) i / fs));
                auto o = run(e, in, 512); double acc = 0, pk = 0; size_t c = 0; for (size_t i = o.size() / 2; i < o.size(); ++i) { acc += (double) o[i] * o[i]; pk = std::max(pk, (double) std::fabs(o[i])); ++c; }
                return std::pair<double, double>(std::sqrt(acc / (double) c), pk);
            };
            { Engine a, b2; neutral(a); neutral(b2); a.deterministic = b2.deterministic = true; b2.p.fw_mix = 0; b2.p.fw_fuzz = 1; b2.p.fw_pedal = 1; a.prepare(fs, 6); b2.prepare(fs, 6);
              auto x = run(a, sine, 512); auto y = run(b2, sine, 512); double md = 0; for (size_t i = 0; i < x.size(); ++i) md = std::max(md, (double) std::fabs(x[i] - y[i]));
              char m0[100]; std::snprintf(m0, sizeof m0, "Fuzz wah off: output identical (max diff %.1e)", md); ok(md == 0.0, m0); }
            // wah only (Balance 0): the sweep moves the peak. Heel favours 400 Hz, toe favours 2.2 kHz (small signal, linear)
            const double h400 = fw(0.0, 0.0, 0.5, 400, 5e-3).first, h2200 = fw(0.0, 0.0, 0.5, 2200, 5e-3).first;
            const double t400 = fw(1.0, 0.0, 0.5, 400, 5e-3).first, t2200 = fw(1.0, 0.0, 0.5, 2200, 5e-3).first;
            const double m1k = fw(0.5, 0.0, 0.5, 1000, 5e-3).first, m100 = fw(0.5, 0.0, 0.5, 100, 5e-3).first, m8k = fw(0.5, 0.0, 0.5, 8000, 5e-3).first;
            char m1[200]; std::snprintf(m1, sizeof m1, "Wah sweep: heel 400 vs 2200 Hz %+.1f dB, toe %+.1f dB; mid pedal 1 kHz vs 100 Hz %+.1f dB, vs 8 kHz %+.1f dB",
                20 * std::log10(h400 / h2200), 20 * std::log10(t400 / t2200), 20 * std::log10(m1k / m100), 20 * std::log10(m1k / m8k));
            ok(h400 > 3.0 * h2200 && t2200 > 3.0 * t400 && m1k > 3.0 * m100 && m1k > 3.0 * m8k, m1);
            // fuzz only (Balance 1): strong harmonics including the octave, gated: loud/quiet ratio compressed
            Engine e; neutral(e); e.deterministic = true; e.p.fw_mix = 1; e.p.fw_balance = 1.0; e.p.fw_fuzz = 0.8; e.p.fw_tone = 1.0; e.prepare(fs, 4);
            std::vector<float> in((size_t) fs); for (size_t i = 0; i < in.size(); ++i) in[i] = 0.2f * (float) std::sin(2 * kPi * 220.0 * (double) i / fs);
            auto o = run(e, in, 512); double s1 = 0, c1 = 0, s2 = 0, c2 = 0, s3 = 0, c3 = 0; for (size_t i = o.size() / 2; i < o.size(); ++i) { const double t = (double) i / fs;
                s1 += o[i] * std::sin(2 * kPi * 220 * t); c1 += o[i] * std::cos(2 * kPi * 220 * t); s2 += o[i] * std::sin(2 * kPi * 440 * t); c2 += o[i] * std::cos(2 * kPi * 440 * t); s3 += o[i] * std::sin(2 * kPi * 660 * t); c3 += o[i] * std::cos(2 * kPi * 660 * t); }
            const double h1 = std::hypot(s1, c1), h2 = std::hypot(s2, c2), h3 = std::hypot(s3, c3);
            char m2[120]; std::snprintf(m2, sizeof m2, "Fuzz wah fuzz: 2nd/1st %.2f (octave grit), 3rd/1st %.2f", h2 / h1, h3 / h1); ok(h2 / h1 > 0.1 && h3 / h1 > 0.1, m2);
            const double lo = fw(0.5, 1.0, 0.8, 220, 0.005).first, hi = fw(0.5, 1.0, 0.8, 220, 0.2).first;
            char m3[120]; std::snprintf(m3, sizeof m3, "Fuzz wah fuzz: input +32 dB -> output %+.1f dB (gated + compressed)", 20 * std::log10(hi / lo)); ok(20 * std::log10(hi / lo) < 28.0, m3);
            auto big = fw(1.0, 0.7, 1.0, 150, 0.8); char m4[100]; std::snprintf(m4, sizeof m4, "Fuzz wah at maximum: rms %.3f, peak %.3f <= 1", big.first, big.second); ok(big.second <= 1.0001 && big.first > 0.05, m4);
            // pedal automation: moving the pedal every block gives no NaN and no jump bigger than the signal itself
            { Engine g; neutral(g); g.p.fw_mix = 1; g.p.fw_balance = 0.5; g.prepare(fs, 4); std::vector<float> in2(512), o2(512); bool fin = true; double pk = 0;
              for (int b = 0; b < 400; ++b) { g.p.fw_pedal = 0.5 + 0.5 * std::sin(b * 0.3); for (int i = 0; i < 512; ++i) in2[(size_t) i] = 0.3f * (float) std::sin(2 * kPi * 200.0 * (double) (b * 512 + i) / fs); g.process(in2.data(), o2.data(), 512); for (float v : o2) { if (!std::isfinite(v)) fin = false; pk = std::max(pk, (double) std::fabs(v)); } }
              ok(fin && pk <= 1.0001, "Fuzz wah with the pedal moving every block: finite, <= 1"); }
            // no timing jump when switched on slowly
            Engine c, d; neutral(c); neutral(d); c.deterministic = d.deterministic = true; c.p.fw_mix = 0.0; d.p.fw_mix = 0.001; c.prepare(fs, 8); d.prepare(fs, 8);
            auto u = run(c, sine, 512); auto w = run(d, sine, 512); double mdd = 0, pk = 0; for (size_t i = 0; i < u.size(); ++i) { mdd = std::max(mdd, (double) std::fabs(u[i] - w[i])); pk = std::max(pk, (double) std::fabs(u[i])); }
            char m6[120]; std::snprintf(m6, sizeof m6, "Fuzz wah Amount 0 vs 0.001: max diff %.4f of peak %.3f (no timing jump)", mdd, pk); ok(mdd < 0.02 * pk + 1e-4, m6);
        }
        // ---- output gain
        {
            auto lvl = [&](double og, double wet, double amp) { Engine e; neutral(e); e.deterministic = true; e.p.out_db = og; e.p.fx_wet = wet; e.prepare(fs, 4);
                std::vector<float> in((size_t) fs * 2); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (amp * std::sin(2 * kPi * 330.0 * (double) i / fs));
                auto o = run(e, in, 512); return o; };
            auto a0 = lvl(0, 1, 0.02), a6 = lvl(6, 1, 0.02);
            const double g = 20 * std::log10(rms(a6, a6.size() / 2) / rms(a0, a0.size() / 2));
            char m1[100]; std::snprintf(m1, sizeof m1, "output gain +6 dB at a quiet signal: %+.2f dB", g); ok(std::fabs(g - 6.0) < 0.1, m1);
            auto d0 = lvl(0, 0, 0.3), d12 = lvl(12, 0, 0.3); double md = 0; for (size_t i = 0; i < d0.size(); ++i) md = std::max(md, (double) std::fabs(d0[i] - d12[i]));
            char m2[100]; std::snprintf(m2, sizeof m2, "output gain does not touch the dry path (Dry/Wet 0, max diff %.1e)", md); ok(md == 0.0, m2);
            auto hot = lvl(24, 1, 0.9); double pk = 0; for (float v : hot) pk = std::max(pk, (double) std::fabs(v));
            char m3[100]; std::snprintf(m3, sizeof m3, "output gain +24 dB with a loud signal: peak %.3f <= 1", pk); ok(pk <= 1.0001, m3);
        }
        // HM-2: finite, adds harmonics, bounded, Low/High knobs shape the tone
        {
            auto hm = [&](double dist, double lo, double hi, double f, double amp) {
                Engine e; neutral(e); e.deterministic = true; e.p.hm_mix = 1; e.p.hm_dist = dist; e.p.hm_low = lo; e.p.hm_high = hi; e.p.hm_level = 1.0; e.prepare(fs, 4);
                std::vector<float> in((size_t) fs * 2); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (amp * std::sin(2 * kPi * f * (double) i / fs));
                auto o = run(e, in, 512); double acc = 0, pk = 0; size_t c = 0; for (size_t i = o.size() / 2; i < o.size(); ++i) { acc += (double) o[i] * o[i]; pk = std::max(pk, (double) std::fabs(o[i])); ++c; }
                return std::pair<double, double>(std::sqrt(acc / (double) c), pk);
            };
            auto lowFlat = hm(0.2, 0, 0, 87, 0.001), lowUp = hm(0.2, 1, 0, 87, 0.001), highFlat = hm(0.2, 0, 0, 1100, 0.001), highUp = hm(0.2, 0, 1, 1100, 0.001);
            const double gl = 20 * std::log10(lowUp.first / lowFlat.first), gh = 20 * std::log10(highUp.first / highFlat.first);
            char m[140]; std::snprintf(m, sizeof m, "HM-2 tone: Low +1 gives %+.1f dB at 87 Hz, High +1 gives %+.1f dB at 1.1 kHz", gl, gh);
            ok(gl > 10 && gl < 18 && gh > 8 && gh < 18, m);
            auto big = hm(1.0, 1, 1, 110, 0.7); char m2[100]; std::snprintf(m2, sizeof m2, "HM-2 at maximum: rms %.3f, peak %.3f <= 1", big.first, big.second);
            ok(big.second <= 1.0001 && big.first > 0.05, m2);
            // clipped square-ish: strong odd harmonics (3rd harmonic of 220 Hz well above a clean sine's)
            Engine e; neutral(e); e.deterministic = true; e.p.hm_mix = 1; e.p.hm_dist = 0.8; e.prepare(fs, 4);
            std::vector<float> in((size_t) fs); for (size_t i = 0; i < in.size(); ++i) in[i] = 0.3f * (float) std::sin(2 * kPi * 220.0 * (double) i / fs);
            auto o = run(e, in, 512); double s1 = 0, c1 = 0, s3 = 0, c3 = 0; const size_t st = o.size() / 2;
            for (size_t i = st; i < o.size(); ++i) { const double t = (double) i / fs; s1 += o[i] * std::sin(2 * kPi * 220 * t); c1 += o[i] * std::cos(2 * kPi * 220 * t); s3 += o[i] * std::sin(2 * kPi * 660 * t); c3 += o[i] * std::cos(2 * kPi * 660 * t); }
            const double h1 = std::hypot(s1, c1), h3 = std::hypot(s3, c3);
            char m3[100]; std::snprintf(m3, sizeof m3, "HM-2 distortion adds harmonics: 3rd/1st = %.2f", h3 / h1); ok(h3 / h1 > 0.15, m3);
        }
        // ---- Turbo RAT and Wall
        {
            auto sineIn = [&](double f, double amp, double secs) { std::vector<float> in((size_t) (fs * secs)); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (amp * std::sin(2 * kPi * f * (double) i / fs)); return in; };
            auto harm = [&](const std::vector<float>& o, double f, int k) { double sn = 0, cs = 0; for (size_t i = o.size() / 2; i < o.size(); ++i) { const double t = (double) i / fs; sn += o[i] * std::sin(2 * kPi * f * k * t); cs += o[i] * std::cos(2 * kPi * f * k * t); } return std::hypot(sn, cs); };
            auto rat = [&](double dist, double fil, double clip, double f, double amp) {
                Engine e; neutral(e); e.deterministic = true; e.p.rt_mix = 1; e.p.rt_dist = dist; e.p.rt_filter = fil; e.p.rt_clip = clip; e.p.rt_level = 1.0; e.prepare(fs, 4);
                return run(e, sineIn(f, amp, 1.5), 512);
            };
            auto pkOf = [&](const std::vector<float>& o) { double pk = 0; bool fin = true; for (float v : o) { if (!std::isfinite(v)) fin = false; pk = std::max(pk, (double) std::fabs(v)); } return fin ? pk : 1e9; };
            auto o1 = rat(0.8, 0.0, 0.0, 220, 0.3);
            const double r3 = harm(o1, 220, 3) / harm(o1, 220, 1);
            char m1[100]; std::snprintf(m1, sizeof m1, "Turbo RAT adds harmonics: 3rd/1st = %.2f", r3); ok(r3 > 0.1, m1);
            auto lo = rat(0.6, 0.0, 0.0, 5000, 0.2), dk = rat(0.6, 1.0, 0.0, 5000, 0.2);
            const double ratio = rms(dk, dk.size() / 2) / std::max(1e-9, rms(lo, lo.size() / 2));
            char m2[100]; std::snprintf(m2, sizeof m2, "Turbo RAT Filter 1 darkens: 5 kHz level x%.3f of open", ratio); ok(ratio < 0.3, m2);
            auto si = rat(0.7, 0.2, 0.0, 330, 0.2), led = rat(0.7, 0.2, 1.0, 330, 0.2);
            char m3[100]; std::snprintf(m3, sizeof m3, "Turbo RAT LED clip louder than silicon: rms %.3f vs %.3f", rms(led, led.size() / 2), rms(si, si.size() / 2));
            ok(rms(led, led.size() / 2) > rms(si, si.size() / 2), m3);
            auto big = rat(1.0, 0.0, 1.0, 110, 1.0); char m4[100]; std::snprintf(m4, sizeof m4, "Turbo RAT at maximum: peak %.3f <= 1, rms %.3f", pkOf(big), rms(big, big.size() / 2)); ok(pkOf(big) <= 1.0001 && rms(big, big.size() / 2) > 0.05, m4);
            auto quiet = rat(1.0, 0.0, 1.0, 330, 0.001); char m5[100]; std::snprintf(m5, sizeof m5, "Turbo RAT is a high-gain stage: a 0.001 input reaches rms %.3f", rms(quiet, quiet.size() / 2)); ok(rms(quiet, quiet.size() / 2) > 0.05, m5);
            // Amount 0 vs 0.001: no timing jump
            Engine a, b; neutral(a); neutral(b); a.deterministic = b.deterministic = true; a.p.rt_mix = 0.0; b.p.rt_mix = 0.001; a.prepare(fs, 8); b.prepare(fs, 8);
            auto ua = run(a, sineIn(300, 0.4, 1.0), 512), ub = run(b, sineIn(300, 0.4, 1.0), 512); double md = 0, pk = 0; for (size_t i = 0; i < ua.size(); ++i) { md = std::max(md, (double) std::fabs(ua[i] - ub[i])); pk = std::max(pk, (double) std::fabs(ua[i])); }
            char m6[100]; std::snprintf(m6, sizeof m6, "Turbo RAT Amount 0 vs 0.001: max diff %.4f of peak %.3f", md, pk); ok(md < 0.02 * pk + 1e-4, m6);
            // Wall
            auto wallRun = [&](double drive, double lowg, double highg, double split, double f, double amp) {
                Engine e; neutral(e); e.deterministic = true; e.p.wl_mix = 1; e.p.wl_drive = drive; e.p.wl_low = lowg; e.p.wl_high = highg; e.p.wl_split = split; e.p.wl_level = 1.0; e.prepare(fs, 4);
                return run(e, sineIn(f, amp, 1.5), 512);
            };
            auto w1 = wallRun(1.0, 1, 1, 0.5, 220, 1.0); char m7[100]; std::snprintf(m7, sizeof m7, "Wall at maximum: peak %.3f <= 1, rms %.3f", pkOf(w1), rms(w1, w1.size() / 2)); ok(pkOf(w1) <= 1.0001 && rms(w1, w1.size() / 2) > 0.1, m7);
            auto w2 = wallRun(0.8, 0, 0, 0.5, 440, 0.05);
            const double h = harm(w2, 440, 1); double hs = 0; for (int k = 3; k <= 9; k += 2) hs += harm(w2, 440, k);
            char m8[100]; std::snprintf(m8, sizeof m8, "Wall makes a dense spectrum: odd harmonics/1st = %.2f", hs / h); ok(hs / h > 0.3, m8);
            // two sines far apart both survive (the low and the high are clipped separately, not one by the other)
            Engine e; neutral(e); e.deterministic = true; e.p.wl_mix = 1; e.p.wl_drive = 0.8; e.p.wl_level = 1.0; e.prepare(fs, 4);
            std::vector<float> two((size_t) (fs * 1.5)); for (size_t i = 0; i < two.size(); ++i) two[i] = (float) (0.1 * std::sin(2 * kPi * 100.0 * (double) i / fs) + 0.01 * std::sin(2 * kPi * 6000.0 * (double) i / fs));
            auto ot = run(e, two, 512); const double a100 = harm(ot, 100, 1), a6k = harm(ot, 6000, 1);
            char m9[120]; std::snprintf(m9, sizeof m9, "Wall: a quiet 6 kHz tone next to a loud 100 Hz one is kept (ratio %.2f)", a6k / a100); ok(a6k / a100 > 0.1, m9);
            Engine all; neutral(all); all.p.rt_mix = 1; all.p.rt_dist = 1; all.p.bm_mix = 1; all.p.hm_mix = 1; all.p.wl_mix = 1; all.p.wl_drive = 1; all.p.fw_mix = 1; all.p.eq_mode = 2; all.p.eq_63 = 12; all.p.master = 1.0; all.prepare(fs, 9);
            auto oa = run(all, sineIn(110, 0.6, 1.5), 512); char m10[100]; std::snprintf(m10, sizeof m10, "all five pedals together: finite, peak %.3f <= 1, sounding", pkOf(oa)); ok(pkOf(oa) <= 1.0001 && rms(oa, oa.size() / 2) > 0.05, m10);
        }
        // EQ Post +12 dB on every band with a hot signal: still never above 1.0 (wet only)
        {
            Engine e; neutral(e); e.p.eq_mode = 2; e.p.eq_31 = e.p.eq_63 = e.p.eq_125 = e.p.eq_250 = e.p.eq_500 = e.p.eq_1k = e.p.eq_2k = e.p.eq_4k = e.p.eq_8k = e.p.eq_16k = 12;
            e.p.master = 1.0; e.p.fx_wet = 1.0; e.prepare(fs, 5);
            std::vector<float> loud(N); for (int i = 0; i < N; ++i) loud[(size_t) i] = 0.9f * (float) std::sin(2 * kPi * 300.0 * i / fs);
            auto o = run(e, loud, 512); double m = 0; for (float v : o) m = std::max(m, (double) std::fabs(v));
            char mm[100]; std::snprintf(mm, sizeof mm, "EQ Post, all bands +12 dB, loud input: peak %.3f <= 1", m); ok(m <= 1.0001, mm);
        }
    }
    std::printf("%s (%d failures)\n", fails ? "SOME FAILED" : "ALL PASSED", fails);
    return fails ? 1 : 0;
}
