#include "../src/alm_engine.hpp"
#include <cstdio>
using namespace alm;
// steepest drop of the 1 ms RMS envelope of the burst-gated harsh stage, for several Burst edge values
static double steep(double edge, bool& finite) {
    Engine e; e.deterministic = true; e.p.mode = 1; e.p.filter_cut = 0.99; e.p.drive = 0.8; e.p.tension = 0; e.p.noise_mix = 0; e.p.master = 1; e.p.fx_in = 1; e.p.fx_wet = 1;
    e.p.hsh_mix = 1; e.p.hsh_gain = 0.9; e.p.hsh_loud = 1; e.p.hsh_gate = 1; e.p.hsh_rate = 8; e.p.hsh_duty = 0.5; e.p.hsh_edge = edge; e.p.in_level = 0; e.prepare(48000, 3);
    std::vector<float> in(48000 * 6), o(in.size()); for (size_t i = 0; i < in.size(); ++i) in[i] = 0.5f * (float) std::sin(2 * 3.14159265 * 200.0 * i / 48000.0);
    for (size_t i = 0; i < in.size(); i += 512) e.process(in.data() + i, o.data() + i, (int) std::min<size_t>(512, in.size() - i));
    finite = true; for (float v : o) if (!std::isfinite(v) || std::fabs(v) > 1.0001f) finite = false;
    double worst = 0; const int W = 48; for (size_t i = 48000; i + 2 * W < o.size(); i += W / 2) { double a = 0, b = 0; for (int k = 0; k < W; ++k) { a += o[i + k] * o[i + k]; b += o[i + W + k] * o[i + W + k]; } worst = std::max(worst, std::sqrt(a / W) - std::sqrt(b / W)); }
    return worst;
}
int main() { bool f0, f1, fm; double a = steep(0, f0), m = steep(0.5, fm), c = steep(1, f1);
    std::printf("steepest 1 ms envelope drop: edge 0 -> %.3f, 0.5 -> %.3f, 1 -> %.3f\n", a, m, c);
    const bool good = f0 && f1 && fm && c < a * 0.5 && m < a;
    std::printf("%s burst edge softens the cuts, output finite and <= 1\n", good ? "PASS" : "FAIL"); return good ? 0 : 1; }
