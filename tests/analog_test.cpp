#include "../src/alm_engine.hpp"
#include <cstdio>
using namespace alm;
static void base(Engine& e) { e.p.mode = 1; e.p.filter_cut = 0.99; e.p.drive = 0.8; e.p.tension = 0; e.p.noise_mix = 0; e.p.master = 1; e.p.fx_in = 1; e.p.fx_wet = 1; e.p.hsh_mix = 0; e.p.in_level = 0; e.p.gen_level = 0; e.p.metal_level = 0; e.deterministic = true; }
static std::vector<float> run(Engine& e, double f, double amp, double secs) {
    const double fs = 48000; std::vector<float> in((size_t) (fs * secs)), o(in.size()); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (amp * std::sin(2 * 3.14159265358979 * f * (double) i / fs));
    for (size_t i = 0; i < in.size(); i += 512) e.process(in.data() + i, o.data() + i, (int) std::min<size_t>(512, in.size() - i)); return o; }
static double harm(const std::vector<float>& o, double f, int k) { double sn = 0, cs = 0; for (size_t i = o.size() / 2; i < o.size(); ++i) { const double t = (double) i / 48000.0; sn += o[i] * std::sin(2 * 3.14159265358979 * f * k * t); cs += o[i] * std::cos(2 * 3.14159265358979 * f * k * t); } return std::hypot(sn, cs); }
static double rms(const std::vector<float>& o, size_t from, size_t to) { double a = 0; for (size_t i = from; i < to; ++i) a += (double) o[i] * o[i]; return std::sqrt(a / (double) (to - from)); }
int main() {
    int fails = 0; auto ok = [&](bool c, const char* m) { std::printf("%s %s\n", c ? "PASS" : "FAIL", m); if (!c) ++fails; };
    char m[160];
    { Engine a, b; base(a); base(b); b.p.ana_amt = 0.0; b.p.ana_sag = 1; b.p.ana_warm = 1; b.p.ana_soft = 1; a.prepare(48000, 3); b.prepare(48000, 3); auto x = run(a, 300, 0.5, 1), y = run(b, 300, 0.5, 1); double d = 0; for (size_t i = 0; i < x.size(); ++i) d = std::max(d, (double) std::fabs(x[i] - y[i])); ok(d == 0.0, "Analog Amount 0 is a bit-exact bypass"); }
    { Engine e; base(e); e.p.ana_amt = 1; e.p.ana_sag = 0; e.p.ana_warm = 1; e.p.ana_soft = 0; e.prepare(48000, 3); auto o = run(e, 200, 0.5, 1.5); const double r2 = harm(o, 200, 2) / harm(o, 200, 1);
      std::snprintf(m, 160, "Warmth adds 2nd harmonic: 2nd/1st = %.3f", r2); ok(r2 > 0.02, m); }
    { Engine e; base(e); e.p.ana_amt = 1; e.p.ana_sag = 0; e.p.ana_warm = 1; e.p.ana_soft = 0; e.prepare(48000, 3); auto o = run(e, 300, 0.02, 1.5); const double g = harm(o, 300, 1) / (0.02 * 48000 * 0.25 * 0.5 * 2 / 2) ; (void) g;
      Engine r; base(r); r.prepare(48000, 3); auto q = run(r, 300, 0.02, 1.5); const double ratio = harm(o, 300, 1) / harm(q, 300, 1); std::snprintf(m, 160, "small signal gain is about unity (x%.3f)", ratio); ok(ratio > 0.8 && ratio < 1.25, m); }
    { Engine e; base(e); e.p.ana_amt = 1; e.p.ana_sag = 0; e.p.ana_warm = 0; e.p.ana_soft = 1; e.prepare(48000, 3); auto o = run(e, 10000, 0.3, 1.5); Engine r; base(r); r.prepare(48000, 3); auto q = run(r, 10000, 0.3, 1.5); const double ratio = harm(o, 10000, 1) / harm(q, 10000, 1);
      std::snprintf(m, 160, "Softness 1 darkens: 10 kHz level x%.2f", ratio); ok(ratio < 0.8, m); }
    { Engine e; base(e); e.p.ana_amt = 1; e.p.ana_sag = 1; e.p.ana_warm = 0; e.p.ana_soft = 0; e.prepare(48000, 3); auto o = run(e, 200, 0.7, 3.0); Engine r; base(r); r.prepare(48000, 3); auto q = run(r, 200, 0.7, 3.0);
      const double early = rms(o, 0, 1500) / rms(q, 0, 1500), late = rms(o, 120000, 140000) / rms(q, 120000, 140000);
      std::snprintf(m, 160, "Sag: level x%.2f right at the start, x%.2f after 2.5 s of loud sound", early, late); ok(late < early - 0.05 && late > 0.6, m); }
    { Engine e; base(e); e.p.ana_amt = 1; e.p.ana_sag = 0; e.p.ana_warm = 1; e.p.ana_soft = 0; e.prepare(48000, 3); auto o = run(e, 200, 0.9, 2.0); double s = 0; for (size_t i = 48000; i < o.size(); ++i) s += o[i]; s /= (double) (o.size() - 48000);
      std::snprintf(m, 160, "no DC offset from the asymmetric stage (%.4f; was -0.035)", s); ok(std::fabs(s) < 0.003, m); }
    { bool good = true; for (double v : {0.0, 1.0}) { Engine e; base(e); e.p.ana_amt = 1; e.p.ana_sag = v; e.p.ana_warm = v; e.p.ana_soft = v; e.p.out_db = 24; e.p.rt_mix = 1; e.p.wl_mix = 1; e.prepare(48000, 3); auto o = run(e, 150, 0.9, 1.0); for (float x : o) if (!std::isfinite(x) || std::fabs(x) > 1.0001) good = false; } ok(good, "Analog on with everything hot: finite and <= 1"); }
    std::printf("%s\n", fails ? "FAILED" : "ALL PASSED"); return fails; }
