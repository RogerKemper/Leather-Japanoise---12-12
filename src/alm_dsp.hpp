// Leather Sound Module: DSP building blocks (no dependencies, C++17).
// Everything mirrors the Python engine (scipy lfilter / butter / firwin semantics) so the port
// can be checked sample by sample.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace alm {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

// ---------------------------------------------------------------- random numbers
// xoshiro256++ seeded through splitmix64. Fast, no allocation, no locks: safe in the audio thread.
struct Rng {
    uint64_t s[4] = {1, 2, 3, 4};
    bool haveSpare = false;
    double spare = 0.0;

    void seed(uint64_t v) {
        for (auto& w : s) {
            v += 0x9E3779B97F4A7C15ull;
            uint64_t z = v;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            w = z ^ (z >> 31);
        }
        haveSpare = false;
    }
    static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
    uint64_t next() {
        const uint64_t r = rotl(s[0] + s[3], 23) + s[0];
        const uint64_t t = s[1] << 17;
        s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3];
        s[2] ^= t; s[3] = rotl(s[3], 45);
        return r;
    }
    double uniform() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }          // [0, 1)
    double uniform(double a, double b) { return a + (b - a) * uniform(); }
    bool coin() { return (next() >> 63) != 0; }
    double normal() {                                                                    // N(0, 1), polar method
        if (haveSpare) { haveSpare = false; return spare; }
        double u, v, q;
        do { u = 2.0 * uniform() - 1.0; v = 2.0 * uniform() - 1.0; q = u * u + v * v; } while (q >= 1.0 || q == 0.0);
        const double m = std::sqrt(-2.0 * std::log(q) / q);
        spare = v * m; haveSpare = true;
        return u * m;
    }
};

// ---------------------------------------------------------------- filters
// Transposed direct form II, the same structure as scipy.signal.lfilter (so states match).
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;     // a0 == 1
    double z1 = 0, z2 = 0;
    void set(double B0, double B1, double B2, double A1, double A2) { b0 = B0; b1 = B1; b2 = B2; a1 = A1; a2 = A2; }
    void reset() { z1 = z2 = 0.0; }
    inline double tick(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void process(const double* x, double* y, int n) { for (int i = 0; i < n; ++i) y[i] = tick(x[i]); }
};

// One-pole lowpass: y = a*x + (1-a)*y_prev   (== lfilter([a], [1, -(1-a)]))
struct OnePole {
    double a = 1.0, z = 0.0;
    void setCoef(double A) { a = A; }
    inline double tick(double x) { const double y = a * x + z; z = (1.0 - a) * y; return y; }
    void reset() { z = 0.0; }
};

// Butterworth lowpass, even order (2 or 4): cascade of biquads, same transfer function as
// scipy.signal.butter(order, fc/(fs/2), output='sos').
struct ButterLP {
    int sections = 0;
    std::array<Biquad, 2> bq;
    void design(int order, double fc, double fs) {
        sections = order / 2;
        const double K = std::tan(kPi * fc / fs);
        for (int k = 1; k <= sections; ++k) {
            const double Q = 1.0 / (2.0 * std::cos(kPi * (2.0 * k - 1.0) / (2.0 * order)));
            const double norm = 1.0 / (1.0 + K / Q + K * K);
            const double b0 = K * K * norm;
            bq[k - 1].set(b0, 2.0 * b0, b0, 2.0 * (K * K - 1.0) * norm, (1.0 - K / Q + K * K) * norm);   // state kept
        }
    }
    void reset() { for (auto& b : bq) b.reset(); }
    inline double tick(double x) { for (int k = 0; k < sections; ++k) x = bq[k].tick(x); return x; }
};

// 1st-order Butterworth bandpass, like scipy butter(1, [lo, hi], 'bandpass'): unity gain at the
// geometric centre. lo/hi are normalised to Nyquist.
inline void designBandpass1(Biquad& bq, double lo, double hi) {
    const double w1 = 4.0 * std::tan(kPi * lo / 2.0), w2 = 4.0 * std::tan(kPi * hi / 2.0);
    const double bw = w2 - w1, wo = std::sqrt(w1 * w2);
    const double disc = bw * bw / 4.0 - wo * wo;                 // always < 0 (complex pole pair)
    const double re = -bw / 2.0, im = std::sqrt(std::max(-disc, 0.0));
    const double fs2 = 4.0;
    // bilinear transform of the pole pair; zero at 0 -> z = 1, plus one zero at z = -1
    const double dr = fs2 - re, di = -im;                        // (fs2 - p)
    const double nr = fs2 + re, ni = im;                         // (fs2 + p)
    const double den = dr * dr + di * di;
    const double pzr = (nr * dr + ni * di) / den, pzi = (ni * dr - nr * di) / den;
    const double gain = bw * fs2 / (dr * dr + di * di);          // k * prod(fs2 - z) / prod(fs2 - p)
    bq.b0 = gain; bq.b1 = 0.0; bq.b2 = -gain;
    bq.a1 = -2.0 * pzr; bq.a2 = pzr * pzr + pzi * pzi;
}

// ---------------------------------------------------------------- FIR for the 2x oversampler
inline double besselI0(double x) {
    double sum = 1.0, term = 1.0;
    const double q = x * x / 4.0;
    for (int k = 1; k < 80; ++k) { term *= q / (double(k) * k); sum += term; if (term < 1e-18 * sum) break; }
    return sum;
}
// == scipy.signal.firwin(taps, cutoff, window=('kaiser', beta)), DC gain normalised to 1
inline std::vector<double> firwinKaiser(int taps, double cutoff, double beta) {
    std::vector<double> h(taps);
    const double alpha = 0.5 * (taps - 1);
    double sum = 0.0;
    for (int n = 0; n < taps; ++n) {
        const double m = n - alpha;
        const double x = cutoff * m;
        const double s = (x == 0.0) ? 1.0 : std::sin(kPi * x) / (kPi * x);
        const double r = (taps > 1) ? (2.0 * n / (taps - 1.0) - 1.0) : 0.0;
        const double w = besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / besselI0(beta);
        h[n] = cutoff * s * w;
        sum += h[n];
    }
    for (auto& v : h) v /= sum;
    return h;
}

// ---------------------------------------------------------------- control smoothing
// One value per control. Same algorithm as the Python _smooth(): exponential target, linear ramp over
// the block. The first call snaps to the target (no start-up sweep).
struct Smoother {
    double cur = 0.0;
    bool init = false;
    void clear() { init = false; }
    // fills out[0..n)
    void run(double target, int n, double fs, double tau, double* out) {
        if (!std::isfinite(target)) target = init ? cur : 0.0;
        if (!init) {
            init = true; cur = target;
            for (int i = 0; i < n; ++i) out[i] = target;
            return;
        }
        double end = target + (cur - target) * std::exp(-double(n) / (tau * fs));
        if (std::fabs(end - target) < 1e-6 * std::max(1.0, std::fabs(target))) end = target;
        const double step = (end - cur) / double(n);                 // numpy.linspace(cur, end, n + 1)[1:]
        for (int i = 0; i < n; ++i) out[i] = cur + step * double(i + 1);
        out[n - 1] = end;
        cur = end;
    }
};

// ---------------------------------------------------------------- 2x oversampling helper (for any non-linear pedal)
// up (zero-stuff + FIR) -> your function at 2x -> down (FIR, keep even samples). Constant delay: (taps-1)/2 samples at the
// base rate (31 with the 63-tap FIR). No allocation after prepare(): capacities are reserved for blocks up to maxN.
// A new distortion (fuzz, overdrive...) only has to supply the per-sample processing at 2x.
struct Os2x {
    std::vector<double> up, dn, ext, ext2, y2;
    int H = 0;
    void prepare(int taps, int maxN) {
        H = taps - 1; up.assign((size_t) H, 0.0); dn.assign((size_t) H, 0.0);
        ext.reserve((size_t) (H + 2 * maxN)); ext2.reserve((size_t) (H + 2 * maxN)); y2.reserve((size_t) (2 * maxN));
    }
    void reset() { std::fill(up.begin(), up.end(), 0.0); std::fill(dn.begin(), dn.end(), 0.0); }
    template <class F> void run(const std::vector<double>& h, int n, const double* x, double* y, F&& nl) {
        const int taps = H + 1;
        ext.assign((size_t) (H + 2 * n), 0.0);
        for (int i = 0; i < H; ++i) ext[(size_t) i] = up[(size_t) i];
        for (int i = 0; i < n; ++i) ext[(size_t) (H + 2 * i)] = x[i] * 2.0;
        y2.assign((size_t) (2 * n), 0.0);
        for (int k = 0; k < 2 * n; ++k) {
            double acc = 0.0; const int base = H + k;
            for (int j = (k & 1) ? 1 : 0; j < taps; j += 2) acc += h[(size_t) j] * ext[(size_t) (base - j)];
            y2[(size_t) k] = acc;
        }
        for (int i = 0; i < H; ++i) up[(size_t) i] = ext[(size_t) (2 * n + i)];
        nl(y2.data(), 2 * n);
        ext2.assign((size_t) (H + 2 * n), 0.0);
        for (int i = 0; i < H; ++i) ext2[(size_t) i] = dn[(size_t) i];
        for (int k = 0; k < 2 * n; ++k) ext2[(size_t) (H + k)] = y2[(size_t) k];
        for (int i = 0; i < n; ++i) {
            const int base = H + 2 * i; double acc = 0.0;
            for (int j = 0; j < taps; ++j) acc += h[(size_t) j] * ext2[(size_t) (base - j)];
            y[i] = acc;
        }
        for (int i = 0; i < H; ++i) dn[(size_t) i] = ext2[(size_t) (2 * n + i)];
    }
};

inline double clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }


// First-order antiderivative anti-aliasing (ADAA) for static clippers: instead of f(x[n]) the output is
// (F(x[n]) - F(x[n-1])) / (x[n] - x[n-1]) with F the antiderivative of f. It removes much of the folded-back
// (aliased) harmonics of hard clipping without extra latency (a fraction of a sample of delay only).
struct TanhAdaa {
    double x1 = 0.0;
    void reset(double rest = 0.0) { x1 = rest; }     // rest = the input value of a silent signal (e.g. a bias)
    static inline double lc(double x) { const double a = std::fabs(x); return a + std::log1p(std::exp(-2.0 * a)) - 0.6931471805599453; }   // log(cosh x)
    inline double tick(double x) {
        if (!std::isfinite(x)) x = 0.0;
        const double dx = x - x1; double r;
        if (std::fabs(dx) < 1e-4) r = std::tanh(0.5 * (x + x1)); else r = (lc(x) - lc(x1)) / dx;
        x1 = x; return r;
    }
};
// Same for the diode-pair clipper f(u) = u / (1 + u^4)^(1/4) (limit +-1 for u -> inf), antiderivative from a table.
struct Clip4Adaa {
    double x1 = 0.0;
    void reset() { x1 = 0.0; }
    static const std::vector<double>& table() {
        static const std::vector<double> t = [] {
            const int N = 65536; const double L = 16.0, h = L / N; std::vector<double> F((size_t) N + 1, 0.0);
            auto f = [](double u) { const double u2 = u * u; return u / std::sqrt(std::sqrt(1.0 + u2 * u2)); };
            for (int i = 0; i < N; ++i) { const double a = i * h, b = a + h; F[(size_t) i + 1] = F[(size_t) i] + h / 6.0 * (f(a) + 4.0 * f(0.5 * (a + b)) + f(b)); }
            return F; }();
        return t;
    }
    static inline double Fn(double u) {
        const auto& t = table(); const double a = std::fabs(u); const double pos = a * (65536.0 / 16.0);
        if (!(pos < 65536.0)) return t[65536] + (a - 16.0);
        const size_t i = (size_t) pos; const double fr = pos - (double) i; return t[i] + fr * (t[i + 1] - t[i]);
    }
    inline double tick(double v, double c) {
        if (!std::isfinite(v)) v = 0.0;
        const double u1 = v / c, u0 = x1; x1 = u1; const double du = u1 - u0;
        if (std::fabs(du) < 1e-3) { const double um = 0.5 * (u0 + u1), u2 = um * um; return c * um / std::sqrt(std::sqrt(1.0 + u2 * u2)); }
        return c * (Fn(u1) - Fn(u0)) / du;
    }
};
// ADAA version of the output soft knee (transparent below 0.8, tanh knee above, limit 1.0). F = antiderivative of the knee.
struct KneeAdaa {
    double x1 = 0.0;
    void reset() { x1 = 0.0; }
    static inline double f(double v) { const double a = std::fabs(v); return a <= 0.8 ? v : std::copysign(0.8 + 0.2 * std::tanh((a - 0.8) / 0.2), v); }
    static inline double F(double v) { const double a = std::fabs(v); return a <= 0.8 ? 0.5 * a * a : 0.32 + 0.8 * (a - 0.8) + 0.04 * TanhAdaa::lc((a - 0.8) / 0.2); }
    inline double tick(double x) {
        if (!std::isfinite(x)) x = 0.0;
        const double dx = x - x1; double r;
        if (std::fabs(dx) < 1e-4) r = f(0.5 * (x + x1)); else r = (F(x) - F(x1)) / dx;
        x1 = x; return r;
    }
};
// ADAA for the arctangent waveshaper (Pirkle, Designing Audio Effect Plugins in C++, ch. 19): f(x) = atan(x), F(x) = x atan(x) - 0.5 ln(1 + x^2).
struct AtanAdaa {
    double x1 = 0.0;
    void reset(double rest = 0.0) { x1 = rest; }
    static inline double F(double x) { return x * std::atan(x) - 0.5 * std::log1p(x * x); }
    inline double tick(double x) {
        if (!std::isfinite(x)) x = 0.0;
        const double dx = x - x1; double r;
        if (std::fabs(dx) < 1e-4) r = std::atan(0.5 * (x + x1)); else r = (F(x) - F(x1)) / dx;
        x1 = x; return r;
    }
};
// One class-A triode stage after the book's TriodeClassA object: waveshaper (atan, biased = asymmetric, no kink), inversion
// (plate output), coupling-capacitor high-pass (removes the DC of the asymmetry) and the low shelf of the cathode bypass
// capacitor. Small-signal gain is 1; the saturation limit is pi/(2k). Memory-less part is anti-aliased with ADAA.
struct TriodeStage {
    AtanAdaa ws; OnePole hp, shelf; double bias = 0.0, k = 1.0, shelfG = 1.0;
    void reset() { ws.reset(bias * k); hp.reset(); shelf.reset(); }
    void set(double sat, double asym, double fs, double hpHz, double shelfHz, double shelfCutDb) {
        k = std::max(0.2, sat); bias = asym;
        hp.setCoef(1.0 - std::exp(-6.283185307179586 * hpHz / fs)); shelf.setCoef(1.0 - std::exp(-6.283185307179586 * shelfHz / fs));
        shelfG = std::pow(10.0, -std::fabs(shelfCutDb) / 20.0);
    }
    inline double tick(double x) {
        const double b0 = std::atan(k * bias);
        double y = (ws.tick(k * (x + bias)) - b0) / k;      // waveshaper (unity slope at rest)
        y = -y;                                              // plate output is inverted
        y -= hp.tick(y);                                     // coupling capacitor
        y += (shelfG - 1.0) * shelf.tick(y);                 // cathode bypass shelf: bass gain drops by shelfCutDb
        return y;
    }
};
} // namespace alm
