#include "../src/alm_engine.hpp"
#include <cstdio>
using namespace alm;
// Folded-back (aliased) energy of a hard-clipped 3.4 kHz sine: share of the output power that is not on a harmonic.
static double nonHarm(Engine& e) {
    const int N = 1 << 16; const double fs = 48000; const int bin = (int) std::round(3400.0 * N / fs); const double f0 = bin * fs / N;
    std::vector<float> in(N + 48000), o(N + 48000); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (0.5 * std::sin(2 * 3.14159265358979 * f0 * (double) i / fs));
    e.prepare(fs, 4); for (size_t i = 0; i < in.size(); i += 512) e.process(in.data() + i, o.data() + i, (int) std::min<size_t>(512, in.size() - i));
    double tot = 0, harm = 0; for (int i = 0; i < N; ++i) tot += (double) o[48000 + i] * o[48000 + i];
    for (int k = 1; k * f0 < fs / 2 - f0; ++k) { double sn = 0, cs = 0; for (int i = 0; i < N; ++i) { const double t = 2 * 3.14159265358979 * k * bin * (double) i / N, v = o[48000 + i]; sn += v * std::sin(t); cs += v * std::cos(t); } harm += 2.0 * (sn * sn + cs * cs) / N; }
    return 10 * std::log10((tot - harm) / tot + 1e-12);
}
static void base(Engine& e) { e.p.mode = 1; e.p.filter_cut = 0.99; e.p.drive = 0.8; e.p.tension = 0; e.p.noise_mix = 0; e.p.master = 1; e.p.fx_in = 1; e.p.fx_wet = 1; e.p.hsh_mix = 0; e.p.in_level = 0; e.p.gen_level = 0; e.p.metal_level = 0; e.deterministic = true; }
int main() {
    int fails = 0; auto ok = [&](bool c, const char* m) { std::printf("%s %s\n", c ? "PASS" : "FAIL", m); if (!c) ++fails; };
    { Engine e; base(e); e.p.wl_mix = 1; e.p.wl_drive = 1; const double d = nonHarm(e); char m[100]; std::snprintf(m, 100, "Wall aliasing %.1f dB (was -17 before anti-aliasing)", d); ok(d < -30, m); }
    { Engine e; base(e); e.p.hm_mix = 1; e.p.hm_dist = 1; const double d = nonHarm(e); char m[100]; std::snprintf(m, 100, "HM-2 aliasing %.1f dB (was -24 before anti-aliasing)", d); ok(d < -40, m); }
    { Engine e; base(e); e.p.rt_mix = 1; e.p.wl_mix = 1; e.p.wl_drive = 1; e.p.out_db = 24; const double d = nonHarm(e); char m[100]; std::snprintf(m, 100, "RAT + Wall + Out 24 dB aliasing %.1f dB (was -13)", d); ok(d < -18, m); }
    std::printf("%s\n", fails ? "FAILED" : "ALL PASSED"); return fails; }
