#include "../src/alm_engine.hpp"
#include <cstdio>
#include <set>
using namespace alm;
static void base(Engine& e) { e.p.mode = 1; e.p.filter_cut = 0.99; e.p.drive = 0.8; e.p.tension = 0; e.p.noise_mix = 0; e.p.master = 1; e.p.fx_in = 1; e.p.fx_wet = 1; e.p.hsh_mix = 0; e.p.in_level = 0; e.p.gen_level = 0; e.p.metal_level = 0; e.deterministic = true; }
static std::vector<float> run(Engine& e, double f, double amp, double secs) {
    const double fs = 48000; std::vector<float> in((size_t) (fs * secs)), o(in.size()); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (amp * std::sin(2 * 3.14159265358979 * f * (double) i / fs));
    for (size_t i = 0; i < in.size(); i += 512) e.process(in.data() + i, o.data() + i, (int) std::min<size_t>(512, in.size() - i)); return o; }
static double rms(const std::vector<float>& o) { double a = 0; for (size_t i = o.size() / 2; i < o.size(); ++i) a += (double) o[i] * o[i]; return std::sqrt(a / (double) (o.size() - o.size() / 2)); }
int main() {
    int fails = 0; auto ok = [&](bool c, const char* m) { std::printf("%s %s\n", c ? "PASS" : "FAIL", m); if (!c) ++fails; }; char m[160];
    { Engine a, b; base(a); base(b); b.p.ct_mix = 0; b.p.ct_decim = 30; b.p.ct_bits = 3; a.prepare(48000, 3); b.prepare(48000, 3); auto x = run(a, 300, 0.5, 1), y = run(b, 300, 0.5, 1); double d = 0; for (size_t i = 0; i < x.size(); ++i) d = std::max(d, (double) std::fabs(x[i] - y[i])); ok(d == 0.0, "Crusher Amount 0 is a bit-exact bypass"); }
    { Engine e; base(e); e.p.ct_mix = 1; e.p.ct_decim = 8; e.p.ct_gain = 0; e.p.ct_cutoff = 20000; e.p.ct_bits = 16; e.prepare(48000, 3); auto o = run(e, 440, 0.4, 1.0); size_t same = 0, cnt = 0; for (size_t i = 24000; i < o.size(); ++i) { ++cnt; if (o[i] == o[i - 1]) ++same; }
      std::snprintf(m, 160, "Decim 8 holds each sample for 8 (%.0f%% of neighbours equal; expect about 88%%)", 100.0 * (double) same / (double) cnt); ok((double) same / (double) cnt > 0.8, m); }
    { Engine e; base(e); e.p.ct_mix = 1; e.p.ct_decim = 1; e.p.ct_gain = 0; e.p.ct_cutoff = 20000; e.p.ct_bits = 3; e.prepare(48000, 3); auto o = run(e, 440, 0.4, 1.0); std::set<float> v(o.begin() + 24000, o.end());
      std::snprintf(m, 160, "Bits 3 gives few levels (%zu distinct values)", v.size()); ok(v.size() <= 10 && v.size() >= 3, m); }
    { Engine e; base(e); e.p.ct_mix = 1; e.p.ct_decim = 4; e.p.ct_gain = 18; e.p.ct_cutoff = 8000; e.prepare(48000, 3); auto o = run(e, 440, 0.4, 1.0); std::snprintf(m, 160, "Crusher makes sound (rms %.3f)", rms(o)); ok(rms(o) > 0.05, m); }
    { Engine lo, hi; base(lo); base(hi); for (Engine* e : {&lo, &hi}) { e->p.ct_mix = 1; e->p.ct_decim = 1; e->p.ct_gain = 0; e->p.ct_level = 1; } lo.p.ct_cutoff = 300; hi.p.ct_cutoff = 20000; lo.prepare(48000, 3); hi.prepare(48000, 3); auto a = run(lo, 5000, 0.3, 1.0), b = run(hi, 5000, 0.3, 1.0); const double r = rms(a) / rms(b);
      std::snprintf(m, 160, "Cutoff 300 Hz darkens a 5 kHz tone (x%.3f)", r); ok(r < 0.05, m); }
    { bool good = true; for (double v : {-5.0, 0.0, 1.0, 100.0, (double) NAN, (double) INFINITY}) { Engine e; base(e); e.p.ct_mix = 1; e.p.ct_cutoff = v; e.p.ct_decim = v; e.p.ct_gain = v; e.p.ct_bits = v; e.p.ct_level = v; e.prepare(48000, 3); auto o = run(e, 200, 0.9, 0.5); for (float x : o) if (!std::isfinite(x) || std::fabs(x) > 1.0001) good = false; }
      ok(good, "out-of-range / NaN / inf on every Crusher control: finite and <= 1"); }
    std::printf("%s\n", fails ? "FAILED" : "ALL PASSED"); return fails; }
