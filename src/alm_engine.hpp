// Leather Sound Module: engine (C++17, no dependencies). Port of ALM_DSP_5_4.py v2.8.1.
// Mono in (optional) -> mono out. Real-time safe: no allocation, locks or I/O in process().
#pragma once
#include <atomic>
#include "alm_dsp.hpp"
#include "alm_params.hpp"

namespace alm {

// ------------------------------------------------------------------ constants (same as the Python)
constexpr double SMOOTH_TAU = 0.030;
constexpr int    OS_TAPS = 63;
constexpr int    SCR_DMAX = 1500;
constexpr int    TAPE_LEN = 8192;
constexpr double SCR_GMAX = 1.15, SCR_TAPER = 1.5, SCR_CEIL = 0.45, SCR_COMP = 0.35;
constexpr double HSH_GAIN_DB = 54.0, HSH_FBMAX = 2.0, HSH_BITE_HZ = 1200.0;
constexpr int    HSH_DMAX = 1500;
constexpr double GEN_KICK = 1.5, GEN_NOISE = 1.0;
constexpr int    LAT_SAT = 31;                      // samples: saturator 2x FIR oversampler (constant, also when oversampling is off)
constexpr int    LAT_PEDAL = 31;                    // samples: pedal slot (2x oversampled HM-2; the slot always delays this much, on or off)
constexpr int    NUM_PEDALS = 5;                    // Turbo RAT, Fuzz wah, Big Muff, HM-2, Wall: every pedal slot delays LAT_PEDAL samples, always
constexpr int    LATENCY = LAT_SAT + NUM_PEDALS * LAT_PEDAL;   // total reported latency
constexpr int    MAXB = 2048;                       // internal processing chunk
constexpr int    N_METAL = 8;
constexpr double METAL_RATIOS[N_METAL] = {1.0, 1.593, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501};

// ------------------------------------------------------------------ parameters
struct Params {
#define ALM_X(id, lo, hi, df, lg) double id = df;
    ALM_PARAMS(ALM_X)
#undef ALM_X
    double master = 0.8;
    int    noise_mode = 0;                          // 0 brown 1 pink 2 white 3 blue 4 violet 5 grey
    bool   oversample = true;
    // Effect mode: no internal sound sources, the input audio runs through the chain
    int    mode = 0;                                // 0 synth, 1 effect
    double fx_in = 1.0;                             // effect input gain (linear)
    double fx_wet = 1.0;                            // effect dry/wet, 0..1
    double out_db = 0.0;                            // output gain in dB (0 = off); soft ceiling at full scale, effect mode: wet path only
    int    eq_mode = 0;                             // 10-band EQ: 0 off, 1 pre (before the HM-2), 2 post (end of chain)
};

class Engine {
public:
    Params p;
    bool deterministic = false;                     // test hook: no random drift / jitter
    double level = 0.0;                             // output peak meter
    double inPeak = 0.0;                            // input peak meter
    float  lastOut[MAXB] = {0};                     // last processed chunk (for scope/spectrum views)

    void prepare(double sampleRate, uint64_t seed = 1) {
        fs = sampleRate;
        rng.seed(seed);
        bufLen = int(fs * 4);
        leatherBuf.assign(size_t(bufLen), 0.0f);
        osH = firwinKaiser(OS_TAPS, 0.45, 8.0);
        xfadeLen = int(fs * 0.30);
        sampleCount = 0.0; fmPhase = modPhase = subPhase = 0.0; drift = jitter = 0.0;
        ptr = 0;
        ng.fill(0.0); ng[intern(p.noise_mode)] = 1.0; curMode = p.noise_mode;
        a_scale();
        resetState();
        for (auto& c : ctl) c.s.clear();
        for (auto* v : allVec()) v->assign(MAXB, 0.0);
        ybuf.assign(size_t(HSH_DMAX + MAXB), 0.0);
        sbuf.assign(size_t(SCR_DMAX + MAXB), 0.0);
        bassLp.design(2, 200.0, fs);
        hmOs.prepare(OS_TAPS, MAXB); bmOs.prepare(OS_TAPS, MAXB); fwOs.prepare(OS_TAPS, MAXB); rtOs.prepare(OS_TAPS, MAXB); (void) Clip4Adaa::table(); /* anti-aliasing table is built here, not on the audio thread */ wlOs.prepare(OS_TAPS, MAXB);
        osExt.reserve(OS_TAPS + 2 * MAXB); osExt2.reserve(OS_TAPS + 2 * MAXB); osY2.reserve(2 * MAXB);
        ev.reserve(4200); ev2.reserve(4200);
    }

    // Clears every recursive state (the Python _reset_dsp_state()).
    void resetState() {
        std::fill(leatherBuf.begin(), leatherBuf.end(), 0.0f);
        lp.reset(); cav.reset(); dc.reset();
        osUp.assign(OS_TAPS - 1, 0.0); osDn.assign(OS_TAPS - 1, 0.0);
        for (auto& b : brown) b.reset();
        for (auto& b : pink) b.reset();
        blue_prev = 0.0; vio1 = vio2 = 0.0; grey.reset();
        for (auto& c : ctl) c.s.clear();
        initBento();
        level = 0.0;
    }

    // Processes n samples. in may be nullptr (no live input). out receives n mono samples.
    void process(const float* in, float* out, int n) {
        int done = 0;
        while (done < n) {
            const int m = std::min(MAXB, n - done);
            block(in ? in + done : nullptr, out + done, m);
            done += m;
        }
    }

    void requestReset() { resetReq = true; }        // may be called from any thread

private:
    // ---------------------------------------------------------------- state
    double fs = 44100.0;
    Rng rng;
    std::atomic<bool> resetReq{false};
    int bufLen = 0, ptr = 0;
    std::vector<float> leatherBuf;
    double sampleCount = 0.0, fmPhase = 0, modPhase = 0, subPhase = 0, drift = 0, jitter = 0;
    int xfadeLen = 13230;
    // noise: internal order brown,pink,blue,violet,grey,white (same as the Python dict)
    std::array<double, 6> ng{};
    int curMode = 0;
    Biquad brown[1];
    Biquad pink[6];
    double blue_prev = 0, vio1 = 0, vio2 = 0;
    Biquad grey;
    // filters
    std::vector<double> osH, osUp, osDn;
    Biquad lp, cav, dc;
    double cavCached = -1.0;
    // bento
    double gx = 0.01, gy = 0.0;
    double clk[6] = {0, 0, 0, 0, 0, 0};            // gen ctrl hsh crb mhit mscr
    enum { K_GEN, K_CTRL, K_HSH, K_CRB, K_MHIT, K_MSCR };
    double envLvl = 1.0; bool envAttack = false;
    double shVal = 0.0; OnePole shLp;
    ButterLP scr; double scrKey = -1e30; std::vector<double> scrHist;
    std::vector<double> tapeBuf; int tapePtr = 0; double tapeDrift = 0.0; Biquad tapeHiss;
    // harsh
    Biquad hshBp; double hshKey = -1e30; std::vector<double> hshHist;
    double hshHold = 0.0; long long hshPos = 0;
    Biquad hshDc, hshDc2, hshHp, hshHpb;
    bool hshOpen = true; OnePole hshGl;
    ButterLP bassLp, lofiLp; double lofiKey = -1e30;
    bool hshCopen = true; OnePole hshCl;
    Biquad metalBq[N_METAL]; double mtEnv = 0.0; OnePole mtEnvLp;
    double rmPhase = 0.0;                          // ring modulator carrier phase
    // pedals: 10-band graphic EQ and HM-2 style distortion
    Biquad eqBq[10]; double eqCache[10]; int eqLast = 0;
    Biquad hmHp, hmDc, hmLow, hmHi1, hmHi2; ButterLP hmLp1, hmLp2, hmOut; double hmLowC = 1e9, hmHiC = 1e9; bool hmReady = false; TanhAdaa hmT; Clip4Adaa hmC1, hmC2; KneeAdaa kneeEq, kneeOut; TanhAdaa hshT; TanhAdaa ctT; ButterLP ctLp; double ctPh = 0.0, ctHold = 0.0, ctCutKey = -1.0; bool ctReady = false; TriodeStage anaS[2]; OnePole anaLp; double anaEnv = 0.0; bool anaReady = false;
    Os2x hmOs; std::array<double, LAT_PEDAL + 1> hmRing{}; int hmPos = 0;
    // Turbo RAT slot
    Os2x rtOs; std::array<double, LAT_PEDAL + 1> rtRing{}; int rtPos = 0; bool rtReady = false;
    OnePole rtHpA, rtHpB, rtGbw, rtC4, rtTone; Biquad rtDc; double rtSlew = 0.0;
    // Wall slot (three-band hard clipping)
    Os2x wlOs; std::array<double, LAT_PEDAL + 1> wlRing{}; int wlPos = 0; bool wlReady = false;
    ButterLP wlLp1, wlLp2; Clip4Adaa wlC[4]; double wlKey = -1e30; Biquad wlDc;
    // Fuzz wah slot
    Os2x fwOs; std::array<double, LAT_PEDAL + 1> fwRing{}; int fwPos = 0; bool fwReady = false;
    double fwEnv = 0; double fwIc1 = 0, fwIc2 = 0, fwA1 = 0, fwA2 = 0, fwA3 = 0, fwK = 0.2;       // wah: state variable filter (TPT)
    OnePole fwT1, fwT2; Biquad fwDc;                                             // fuzz tone (2 poles) and DC block
    // Big Muff slot
    Os2x bmOs; std::array<double, LAT_PEDAL + 1> bmRing{}; int bmPos = 0; bool bmReady = false;
    enum { B_HP0, B_LP0, B_HP1, B_LP1, B_HP2, B_LP2, B_TLP, B_THP, B_N };
    OnePole bmOp[B_N]; Biquad bmDc;     // pedal slot: oversampler + constant delay of the dry path
    // effect mode helpers
    std::array<double, LATENCY + 1> dryRing{}; int dryPos = 0;      // dry path delayed to match the wet latency
    std::array<double, LAT_SAT + 1> satRing{}; int satPos = 0;      // keeps latency constant with oversampling off
    double fxEnv = 0.0;                                             // input activity follower (silent input -> silent output)

    struct Ctl { Smoother s; std::vector<double> v; };
    enum { SUB, FM_F, FM_M, N_MIX, FBACK, F_CUT, TEX, CAV, ASYM, CREEP, FRIC, DRV, SLOPE, TENS, STRESS, FAT, MOOD, ELAST,
           G_LVL, G_FRQ, G_CLK, G_INST, G_FB, C_RATE, C_RND, C_ATT, C_REL, C_ENV, C_CUT, S_MIX, S_FB, S_CUT, S_PIT,
           FX_IN, FX_WET, OUT_G, ANA_AMT, ANA_SAG, ANA_WRM, ANA_SFT, CT_MIX, CT_CUT, CT_DEC, CT_GAN, CT_BIT, CT_LVL, RT_MIX, RT_DST, RT_FIL, RT_CLP, RT_LVL, WL_MIX, WL_DRV, WL_LOW, WL_HIG, WL_SPL, WL_LVL, FW_MIX, FW_PED, FW_FUZ, FW_TON, FW_BAL, FW_LVL, BM_MIX, BM_SUS, BM_TONE, BM_LVL, HM_MIX, HM_DST, HM_LOW, HM_HIG, HM_LVL, EQ_0, EQ_1, EQ_2, EQ_3, EQ_4, EQ_5, EQ_6, EQ_7, EQ_8, EQ_9, T_WOB, T_SAT, T_HIS, RM_MIX, RM_FRQ, RM_SHP, H_MIX, H_GAIN, H_CLIP, H_FOLD, H_FB, H_TONE, H_CRSH, H_LOUD, H_BITE, H_GATE, H_GRT,
           H_DUTY, H_SPLT, H_BASS, H_LOFI, H_CRMB, H_CRT, M_LVL, M_SIZE, M_DAMP, M_SCR, M_HIT, IN_LVL, MASTER, N_CTL };
    std::array<Ctl, N_CTL> ctl;

    // scratch (all MAXB long)
    std::vector<double> dryD, tt, raw, noiseBus, noiseTmp, voice, sub, gen, metal, live, env, envG, sh, tap, mixed, satv, osBuf,
        outf, outd, sig, wob_tmp, wh1, wh2, wh3, mask, delayv, tapeOut, hy, hyb, ex1, ex2, upBuf, upOut;
    std::vector<double> ybuf, sbuf;
    std::vector<int> ev, ev2;
    std::vector<double> osExt, osExt2, osY2;

    std::vector<std::vector<double>*> allVec() {
        return {&tt, &raw, &noiseBus, &noiseTmp, &voice, &sub, &gen, &metal, &live, &env, &envG, &sh, &tap, &mixed, &satv,
                &osBuf, &outf, &outd, &sig, &wob_tmp, &wh1, &wh2, &wh3, &mask, &delayv, &tapeOut, &hy, &hyb, &ex1, &ex2,
                &upBuf, &upOut, &dryD};
    }
    void a_scale() { for (auto& c : ctl) c.v.assign(MAXB, 0.0); }
    static int intern(int pub) { static const int m[6] = {0, 1, 5, 2, 3, 4}; return m[std::min(std::max(pub, 0), 5)]; }

    void initBento() {
        gx = 0.01; gy = 0.0;
        for (double& c : clk) c = 0.0;
        envLvl = 1.0; envAttack = false;
        shVal = 0.0; shLp.reset();
        scr.reset(); scrKey = -1e30; scrHist.assign(SCR_DMAX, 0.0);
        tapeBuf.assign(TAPE_LEN, 0.0); tapePtr = 0; tapeDrift = 0.0; tapeHiss.set(1.0, -1.0, 0.0, -0.6, 0.0); tapeHiss.reset();
        hshBp.reset(); hshKey = -1e30; hshHist.assign(HSH_DMAX, 0.0);
        hshHold = 0.0; hshPos = 0; hshT.reset();
        hshDc.set(1.0, -1.0, 0.0, -0.995, 0.0); hshDc.reset();
        hshDc2.set(1.0, -1.0, 0.0, -0.997, 0.0); hshDc2.reset();
        hshHp.reset(); hshHpb.reset();
        hshOpen = true; hshGl.reset();
        bassLp.reset(); lofiLp.reset(); lofiKey = -1e30;
        hshCopen = true; hshCl.reset();
        for (auto& b : metalBq) b.reset();
        mtEnv = 0.0; mtEnvLp.reset();
        rmPhase = 0.0;
        for (auto& b : eqBq) { b.reset(); b.set(1, 0, 0, 0, 0); }
        for (double& c : eqCache) c = 1e9;
        eqLast = 0; ctT.reset(); ctLp.reset(); ctPh = 0.0; ctHold = 0.0; ctCutKey = -1.0; ctReady = false; anaS[0].reset(); anaS[1].reset(); anaLp.reset(); anaEnv = 0.0; anaReady = false; kneeEq.reset(); kneeOut.reset(); hmT.reset(0.3); hmC1.reset(); hmC2.reset(); for (auto& c : wlC) c.reset(); hmReady = false; hmLowC = hmHiC = 1e9; hmOs.reset(); hmRing.fill(0.0); hmPos = 0;
        rtOs.reset(); rtRing.fill(0.0); rtPos = 0; rtReady = false; rtHpA.reset(); rtHpB.reset(); rtGbw.reset(); rtC4.reset(); rtTone.reset(); rtDc.reset(); rtSlew = 0;
        wlOs.reset(); wlRing.fill(0.0); wlPos = 0; wlReady = false; wlLp1.reset(); wlLp2.reset(); wlDc.reset(); wlKey = -1e30;
        fwOs.reset(); fwRing.fill(0.0); fwPos = 0; fwReady = false; fwIc1 = fwIc2 = 0; fwEnv = 0; fwT1.reset(); fwT2.reset(); fwDc.reset();
        bmOs.reset(); bmRing.fill(0.0); bmPos = 0; bmReady = false; for (auto& o : bmOp) o.reset(); bmDc.reset();
        hmHp.reset(); hmDc.reset(); hmLow.reset(); hmHi1.reset(); hmHi2.reset(); hmLp1.reset(); hmLp2.reset(); hmOut.reset();
        dryRing.fill(0.0); dryPos = 0; satRing.fill(0.0); satPos = 0; fxEnv = 0.0;
        brown[0].set(0.02, 0, 0, -0.98, 0);
        static const double POLES[6] = {0.99886, 0.99332, 0.96900, 0.86650, 0.55000, -0.76160};
        static const double GAINS[6] = {0.0555179, 0.0750759, 0.1538520, 0.3104856, 0.5329522, -0.0168980};
        for (int j = 0; j < 6; ++j) pink[j].set(GAINS[j], 0, 0, -POLES[j], 0);
        grey.set(1.0, -0.85, 0.0, -0.6, 0.0);
        lp.set(1, 0, 0, 0, 0);
        const double dcR = 1.0 - (kTwoPi * 5.0 / fs);
        dc.set(1.0, -1.0, 0.0, -dcR, 0.0);
        cavCached = -1.0;
    }

    const double* sm(int id, double target, int n) {
        ctl[id].s.run(target, n, fs, SMOOTH_TAU, ctl[id].v.data());
        return ctl[id].v.data();
    }

    // ---------------------------------------------------------------- clock & friends
    void clockEvents(int key, double rate, double rnd, int n, std::vector<int>& out) {
        const double base = fs / std::max(rate, 1e-3);
        rnd = clamp(rnd, 0.0, 1.0);
        double t = std::min(clk[key], 5.0 * base);
        out.clear();
        int guard = 0;
        while (t < n && guard < 4096) {
            out.push_back(int(t));
            const double interval = base * ((1.0 - rnd) + rnd * (-std::log(1.0 - rng.uniform())));
            t += std::max(1.0, interval);
            ++guard;
        }
        clk[key] = t - n;
    }

    void clockEnv(int n, const std::vector<int>& events, double att, double rel, double* e) {
        double lvl = envLvl; bool attack = envAttack;
        const double aStep = 1.0 / std::max(att * fs, 1.0);
        const double dec = std::exp(-1.0 / std::max(rel * fs, 1.0));
        int pos = 0;
        const int ne = int(events.size());
        for (int k = 0; k <= ne; ++k) {
            const int stop = (k < ne) ? events[k] : n;
            if (stop > pos) {
                const int L = stop - pos;
                if (attack) {
                    const int need = (lvl < 1.0) ? int(std::ceil((1.0 - lvl) / aStep)) : 0;
                    const int m = std::min(L, need);
                    for (int j = 1; j <= m; ++j) e[pos + j - 1] = std::min(1.0, lvl + aStep * j);
                    if (m > 0) lvl = e[pos + m - 1];
                    if (m < L) {
                        attack = false;
                        const int r = L - m;
                        for (int j = 1; j <= r; ++j) e[pos + m + j - 1] = lvl * std::pow(dec, j);
                        lvl = e[stop - 1];
                    }
                } else {
                    for (int j = 1; j <= L; ++j) e[pos + j - 1] = lvl * std::pow(dec, j);
                    lvl = e[stop - 1];
                }
                pos = stop;
            }
            if (k < ne) attack = true;
        }
        envLvl = lvl; envAttack = attack;
    }

    void sampleHold(int n, const std::vector<int>& events, double* o) {
        for (int i = 0; i < n; ++i) o[i] = shVal;
        for (int e : events) {
            shVal = rng.uniform(-1.0, 1.0);
            for (int i = e; i < n; ++i) o[i] = shVal;
        }
        shLp.setCoef(1.0 - std::exp(-1.0 / (0.020 * fs)));
        for (int i = 0; i < n; ++i) o[i] = shLp.tick(o[i]);
    }

    // ---------------------------------------------------------------- unstable generator
    void generator(int n, const double* lvl, const double* freq, double clock, const double* inst, const double* fb,
                   double rnd, double* o) {
        double mx = lvl[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, lvl[i]);
        if (mx <= 0.0) { gx = 0.01; gy = 0.0; clk[K_GEN] = 0.0; for (int i = 0; i < n; ++i) o[i] = 0.0; return; }
        double* imp = wh1.data();
        for (int i = 0; i < n; ++i) imp[i] = 0.0;
        const double r = clamp(rnd, 0.0, 1.0);
        clockEvents(K_GEN, clock, rnd, n, ev);
        for (int e : ev) imp[e] = GEN_KICK * ((1.0 - r) + r * rng.uniform(-1.5, 1.5));
        for (int i = 0; i < n; ++i) {
            const double w = (kTwoPi / fs) * freq[i];
            const double a = inst[i] * std::fabs(inst[i]);
            const double nz = rng.normal() * (GEN_NOISE * std::max(a, 0.0) * (0.3 + 0.7 * fb[i]));
            gy += w * (-gx - fb[i] * gx * gx * gx + a * gy - 0.5 * gy * gy * gy) + imp[i] + nz;
            gx += w * gy;
            gy = clamp(gy, -6.0, 6.0);
            gx = clamp(gx, -6.0, 6.0);
            o[i] = std::tanh((0.7 * gx + 0.3 * gy) * 0.8) * (1.0 / 0.8) * lvl[i];
        }
    }

    // ---------------------------------------------------------------- noise colours
    double whiteSample() { return rng.normal(); }
    void generateNoise(int n, int mode, double* o) {          // mode in internal order
        switch (mode) {
        case 0: for (int i = 0; i < n; ++i) o[i] = brown[0].tick(whiteSample()) * 12.0; break;
        case 1:
            for (int i = 0; i < n; ++i) {
                const double w = whiteSample();
                double s = 0.0;
                for (int j = 0; j < 6; ++j) s += pink[j].tick(w);
                s += 0.115926 * w;
                s += w * 0.5362;
                o[i] = s * 0.11;
            }
            break;
        case 2: for (int i = 0; i < n; ++i) { const double w = whiteSample(); o[i] = (w - blue_prev) * 0.7; blue_prev = w; } break;
        case 3:
            for (int i = 0; i < n; ++i) {
                const double w = whiteSample();
                const double d1 = w - vio1;
                const double d2 = d1 - vio2;
                vio1 = w; vio2 = d1;
                o[i] = d2 * 0.5;
            }
            break;
        case 4:
            for (int i = 0; i < n; ++i) { const double w = whiteSample(); const double h = grey.tick(w); o[i] = (w * 0.45 + h * 0.55) * 0.85; }
            break;
        default: for (int i = 0; i < n; ++i) o[i] = whiteSample(); break;
        }
    }

    void noiseBusRun(int n, double* total) {
        const double step = double(n) / double(xfadeLen);
        for (int i = 0; i < n; ++i) total[i] = 0.0;
        const int cur = intern(curMode);
        for (int name = 0; name < 6; ++name) {
            const double g = ng[name];
            const double tgt = (name == cur) ? 1.0 : 0.0;
            if (g == 0.0 && tgt == 0.0) continue;
            double g2;
            if (tgt > g) g2 = std::min(1.0, g + step);
            else if (tgt < g) g2 = std::max(0.0, g - step);
            else g2 = g;
            generateNoise(n, name, noiseTmp.data());
            { static const double NORM[6] = {0.8256, 2.931, 1.0114, 0.8150, 1.1594, 1.0};   // equal RMS per colour
              const double nn = NORM[name]; for (int i = 0; i < n; ++i) noiseTmp[i] *= nn; }
            if (g == 1.0 && g2 == 1.0) {
                for (int i = 0; i < n; ++i) total[i] += noiseTmp[i];
            } else {
                const double ds = (g2 - g) / double(n);
                for (int i = 0; i < n; ++i) {
                    const double gg = (i == n - 1) ? g2 : g + ds * (i + 1);
                    total[i] += noiseTmp[i] * std::sin(gg * (kPi / 2.0));
                }
            }
            ng[name] = g2;
        }
    }

    // ---------------------------------------------------------------- saturator (2x oversampled)
    static inline double satCore(double x, double asym, double drive) {
        const double s1 = std::tanh((x + asym) * drive);
        return std::tanh(s1 * 1.3) - asym * 0.4;
    }
    void saturate(int n, const double* x, const double* asym, const double* drive, double* o) {
        if (!p.oversample) {                                    // plain saturator, delayed so latency equals the oversampled path
            for (int i = 0; i < n; ++i) {
                satRing[(size_t) satPos] = satCore(x[i], asym[i], drive[i]);
                satPos = (satPos + 1) % (LAT_SAT + 1);
                o[i] = satRing[(size_t) satPos];                // oldest sample = LAT_SAT samples ago
            }
            return;
        }
        const int H = OS_TAPS - 1;
        // up: zero-stuff (x*2 on even slots), FIR with history
        double* up = upBuf.data();                              // size 2n + H : [history | new]
        // use a local contiguous buffer: history first
        std::vector<double>& ext = osExt;
        ext.assign(size_t(H + 2 * n), 0.0);
        for (int i = 0; i < H; ++i) ext[i] = osUp[i];
        for (int i = 0; i < n; ++i) ext[H + 2 * i] = x[i] * 2.0;
        std::vector<double>& ys = osBuf;                        // 2n filtered samples (scratch is MAXB: use dedicated)
        std::vector<double>& y2 = osY2;
        y2.assign(size_t(2 * n), 0.0);
        for (int k = 0; k < 2 * n; ++k) {
            double acc = 0.0;
            const int base = H + k;
            for (int j = (k & 1) ? 1 : 0; j < OS_TAPS; j += 2) acc += osH[j] * ext[base - j];   // odd input slots are zero
            y2[k] = acc;
        }
        for (int i = 0; i < H; ++i) osUp[i] = ext[2 * n + i];
        (void)up; (void)ys;
        // nonlinearity at 2x
        for (int k = 0; k < 2 * n; ++k) y2[k] = satCore(y2[k], asym[k >> 1], drive[k >> 1]);
        // down: FIR (history of the nonlinear output), keep even outputs
        std::vector<double>& ext2 = osExt2;
        ext2.assign(size_t(H + 2 * n), 0.0);
        for (int i = 0; i < H; ++i) ext2[i] = osDn[i];
        for (int k = 0; k < 2 * n; ++k) ext2[H + k] = y2[k];
        for (int i = 0; i < n; ++i) {
            const int base = H + 2 * i;
            double acc = 0.0;
            for (int j = 0; j < OS_TAPS; ++j) acc += osH[j] * ext2[base - j];
            o[i] = acc;
        }
        for (int i = 0; i < H; ++i) osDn[i] = ext2[2 * n + i];
    }

    // ---------------------------------------------------------------- screaming filter
    void scream(int n, double* x, const double* mix, double fb, double fcIn, double pitch) {
        double mx = mix[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, mix[i]);
        if (mx <= 0.0) { scr.reset(); std::fill(scrHist.begin(), scrHist.end(), 0.0); return; }
        const double fc = clamp(fcIn, 80.0, 0.45 * fs);
        const double key = std::nearbyint(fc);
        if (key != scrKey) { scr.design(4, fc, fs); scrKey = key; }
        double* y = outd.data();
        if (fb < 1e-3) {
            for (int i = 0; i < n; ++i) y[i] = scr.tick(x[i]);
            std::fill(scrHist.begin(), scrHist.end(), 0.0);
        } else {
            const double g = SCR_GMAX * std::pow(clamp(fb, 0.0, 1.0), SCR_TAPER);
            const int D = int(clamp(std::nearbyint(fs / std::max(pitch, 1.0)), 24.0, double(SCR_DMAX)));
            double* yb = sbuf.data();
            for (int i = 0; i < SCR_DMAX; ++i) yb[i] = scrHist[i];
            int i = 0;
            while (i < n) {
                const int L = std::min(D, n - i);
                const int s0 = SCR_DMAX + i - D;
                for (int j = 0; j < L; ++j) {
                    const double v = x[i + j] + g * SCR_CEIL * std::tanh(yb[s0 + j] / SCR_CEIL);
                    yb[SCR_DMAX + i + j] = scr.tick(v);
                }
                i += L;
            }
            for (int k = 0; k < SCR_DMAX; ++k) scrHist[k] = yb[n + k];
            const double comp = 1.0 / (1.0 + SCR_COMP * g);
            for (int k = 0; k < n; ++k) y[k] = yb[SCR_DMAX + k] * comp;
        }
        for (int i = 0; i < n; ++i) x[i] = x[i] * (1.0 - mix[i]) + y[i] * mix[i];
    }

    // ---------------------------------------------------------------- tape
    void tapeChunk(int n, const double* x, const double* t, const double* wob, const double* sat, const double* hiss, double* o) {
        for (int i = 0; i < n; ++i) tapeBuf[(tapePtr + i) % TAPE_LEN] = x[i];
        const int wptr = tapePtr;
        tapePtr = (tapePtr + n) % TAPE_LEN;
        for (int i = 0; i < n; ++i) o[i] = x[i];
        double wmax = wob[0], smax = sat[0], hmax = hiss[0];
        for (int i = 1; i < n; ++i) { wmax = std::max(wmax, wob[i]); smax = std::max(smax, sat[i]); hmax = std::max(hmax, hiss[i]); }
        if (wmax > 0.0) {
            const double d0 = tapeDrift;
            tapeDrift = clamp(d0 + rng.uniform(-0.03, 0.03), -1.0, 1.0);
            for (int i = 0; i < n; ++i) {
                const double drift_i = (i == n - 1) ? tapeDrift : d0 + (tapeDrift - d0) / double(n) * double(i + 1);
                double d = wob[i] * (160.0 + 100.0 * std::sin(kTwoPi * 0.55 * t[i]) + 30.0 * std::sin(kTwoPi * 6.3 * t[i]) + 60.0 * drift_i);
                d = clamp(d, 1.0, double(TAPE_LEN) - n - 4.0);
                const double pos = double(wptr + i) - d + 1.0;
                const double i0f = std::floor(pos);
                const double fr = pos - i0f;
                long long i0 = (long long)i0f;
                const int a = int(((i0 % TAPE_LEN) + TAPE_LEN) % TAPE_LEN);
                const int b = int((((i0 + 1) % TAPE_LEN) + TAPE_LEN) % TAPE_LEN);
                o[i] = tapeBuf[a] * (1.0 - fr) + tapeBuf[b] * fr;
            }
        }
        if (smax > 0.0) for (int i = 0; i < n; ++i) { const double g = 1.0 + 4.0 * sat[i]; o[i] = std::tanh(o[i] * g) / g; }
        if (hmax > 0.0) for (int i = 0; i < n; ++i) o[i] += tapeHiss.tick(rng.normal()) * (0.02 * hiss[i]);
    }
    void tape(int n, const double* x, const double* t, const double* wob, const double* sat, const double* hiss, double* o) {
        const int h = TAPE_LEN / 4;
        for (int i = 0; i < n; i += h) {
            const int m = std::min(h, n - i);
            tapeChunk(m, x + i, t + i, wob + i, sat + i, hiss + i, o + i);
        }
    }

    // ---------------------------------------------------------------- contact metal
    void metalRun(int n, const double* lvl, double size, double damp, double scrape, double hit, double* o) {
        double mx = lvl[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, lvl[i]);
        if (mx <= 0.0) { for (auto& b : metalBq) b.reset(); mtEnvLp.reset(); for (int i = 0; i < n; ++i) o[i] = 0.0; return; }
        size = clamp(size, 0.0, 1.0); damp = clamp(damp, 0.0, 1.0); scrape = clamp(scrape, 0.0, 1.0); hit = clamp(hit, 0.0, 1.0);
        const double base = 110.0 * std::pow(12.0, size);
        const double tau0 = 1.6 * std::pow(0.02 / 1.6, damp);
        double* exc = ex1.data();
        for (int i = 0; i < n; ++i) exc[i] = 0.0;
        if (hit > 0.0) {
            clockEvents(K_MHIT, 0.2 * std::pow(60.0, hit), 1.0, n, ev);
            for (int e : ev) exc[e] += rng.uniform(0.3, 1.0) * (rng.coin() ? 1.0 : -1.0);
        }
        double* noise = ex2.data();
        const bool hasNoise = scrape > 0.0;
        if (hasNoise) {
            double* st = wh2.data();
            for (int i = 0; i < n; ++i) st[i] = mtEnv;
            clockEvents(K_MSCR, 5.0, 1.0, n, ev);
            for (int e : ev) { const double r = rng.uniform(); mtEnv = r * r; for (int i = e; i < n; ++i) st[i] = mtEnv; }
            mtEnvLp.setCoef(1.0 - std::exp(-1.0 / (0.04 * fs)));
            for (int i = 0; i < n; ++i) noise[i] = rng.normal() * mtEnvLp.tick(st[i]) * scrape;
        }
        for (int i = 0; i < n; ++i) o[i] = 0.0;
        for (int k = 0; k < N_METAL; ++k) {
            const double f = base * METAL_RATIOS[k];
            if (f >= 0.45 * fs) break;
            const double w = kTwoPi * f / fs;
            const double r = std::exp(-1.0 / ((tau0 / (1.0 + 0.35 * k)) * fs));
            Biquad& b = metalBq[k];
            b.set(std::sin(w), 0.0, 0.0, -2.0 * r * std::cos(w), r * r);
            const double nz = hasNoise ? std::sqrt(2.0 * (1.0 - r)) * 0.5 : 0.0;
            const double wgt = 1.0 / (1.0 + 0.3 * k);
            for (int i = 0; i < n; ++i) o[i] += b.tick(exc[i] + (hasNoise ? noise[i] * nz : 0.0)) * wgt;
        }
        if (hasNoise) for (int i = 0; i < n; ++i) o[i] += noise[i] * 0.06;
        for (int i = 0; i < n; ++i) o[i] = std::tanh(o[i] * 0.9) * lvl[i];
    }

    // ---------------------------------------------------------------- ring modulator
    // x * carrier. shape 0 = sine, 1 = hard square-ish. |carrier| <= 1 so wet never exceeds dry.
    void ringMod(int n, double* x, const double* mix, const double* freq, const double* shape) {
        double mx = mix[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, mix[i]);
        if (mx <= 0.0) return;
        const double th = std::tanh(8.0);
        double ph = rmPhase;
        for (int i = 0; i < n; ++i) {
            ph += (kTwoPi / fs) * clamp(freq[i], 0.1, 0.45 * fs);
            const double c = std::sin(ph);
            const double sh = clamp(shape[i], 0.0, 1.0);
            const double car = c * (1.0 - sh) + sh * (std::tanh(c * 8.0) / th);
            x[i] = x[i] * (1.0 - mix[i]) + x[i] * car * mix[i];
        }
        rmPhase = std::fmod(ph, kTwoPi);
    }

    // ---------------------------------------------------------------- pedals
    // RBJ peaking filter, a1/a2 normalised (a0 = 1). Bands at or above 0.45 x fs are left flat.
    static void peaking(Biquad& b, double f, double q, double gdb, double fs) {
        if (f >= 0.45 * fs || std::fabs(gdb) < 0.02) { b.b0 = 1; b.b1 = b.b2 = b.a1 = b.a2 = 0; return; }
        const double A = std::pow(10.0, gdb / 40.0), w0 = kTwoPi * f / fs, al = std::sin(w0) / (2.0 * q), c = std::cos(w0);
        const double a0 = 1.0 + al / A;
        b.set((1.0 + al * A) / a0, -2.0 * c / a0, (1.0 - al * A) / a0, -2.0 * c / a0, (1.0 - al / A) / a0);
    }
    // 10-band graphic EQ: octave-spaced peaking bands (31.5 Hz .. 16 kHz), Q 1.41, +-12 dB each.
    void eqRun(int n, double* x, const double* const* g) {
        static const double F[10] = {31.5, 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0};
        for (int k = 0; k < 10; ++k) {
            const double gk = clamp(g[k][n - 1], -12.0, 12.0);
            if (gk != eqCache[k]) { peaking(eqBq[k], F[k], 1.41, gk, fs); eqCache[k] = gk; }
            if (std::fabs(gk) < 0.02) { eqBq[k].reset(); continue; }
            Biquad& b = eqBq[k];
            for (int i = 0; i < n; ++i) x[i] = b.tick(x[i]);
        }
    }
    static inline double softKnee(double v) {            // transparent below 0.8, never above 1.0
        const double a = std::fabs(v);
        return a <= 0.8 ? v : std::copysign(0.8 + 0.2 * std::tanh((a - 0.8) / 0.2), v);
    }
    static inline double clip4(double v, double c) {     // diode-pair style clipper, fairly hard knee, limit +-c
        const double u = v / c, u2 = u * u;
        return v / std::sqrt(std::sqrt(1.0 + u2 * u2));
    }
    // HM-2 style distortion (after the Boss Heavy Metal): input high-pass, big gain, asymmetric clipping amp with
    // crossover grit, two diode-pair clippers (band-limited between stages like the op-amps), then the Low (87 Hz) and
    // High (960 + 1300 Hz humps) tone section, level. The whole pedal runs at 2x (aliasing of the hard clipping is
    // much lower). The slot ALWAYS delays the signal by LAT_PEDAL samples (dry path through a ring when the pedal is
    // off or partly mixed in), so switching it never changes timing. Template for the next pedal: copy this function.
    void hm2(int n, double* x, const double* mix, double dist, double low, double high, const double* level) {
        double* dry = outd.data();
        for (int i = 0; i < n; ++i) {
            hmRing[(size_t) hmPos] = x[i];
            hmPos = (hmPos + 1) % (LAT_PEDAL + 1);
            dry[i] = hmRing[(size_t) hmPos];                       // sample from LAT_PEDAL samples ago
        }
        double mx = mix[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, mix[i]);
        if (mx <= 0.0) {
            if (hmReady) { hmHp.reset(); hmDc.reset(); hmLow.reset(); hmHi1.reset(); hmHi2.reset(); hmLp1.reset(); hmLp2.reset(); hmOut.reset(); hmOs.reset(); hmT.reset(0.3); hmC1.reset(); hmC2.reset(); hmReady = false; }
            for (int i = 0; i < n; ++i) x[i] = dry[i];
            return;
        }
        const double fs2 = 2.0 * fs;
        if (!hmReady) {
            const double a = 1.0 / (1.0 + kTwoPi * 80.0 / fs2);
            hmHp.set(a, -a, 0.0, -a, 0.0);
            hmDc.set(1.0, -1.0, 0.0, -(1.0 - kTwoPi * 10.0 / fs2), 0.0);
            hmLp1.design(2, 5500.0, fs2);
            hmLp2.design(2, 6000.0, fs2);
            hmOut.design(2, 7000.0, fs2);
            hmLowC = hmHiC = 1e9; hmReady = true;
        }
        const double d = clamp(dist, 0.0, 1.0), lo = clamp(low, -1.0, 1.0), hi = clamp(high, -1.0, 1.0);
        if (lo != hmLowC) { peaking(hmLow, 87.0, 0.9, lo * 15.0, fs2); hmLowC = lo; }
        if (hi != hmHiC) { peaking(hmHi1, 960.0, 1.0, hi * 8.0, fs2); peaking(hmHi2, 1300.0, 1.0, hi * 8.0, fs2); hmHiC = hi; }
        const double G = std::pow(10.0, (6.0 + 54.0 * d) / 20.0);
        const double b0 = std::tanh(0.3);
        double* gl = wh2.data();
        for (int i = 0; i < n; ++i) gl[i] = std::pow(10.0, (-24.0 + 24.0 * clamp(level[i], 0.0, 1.0)) / 20.0) * 1.6;
        double* wet = ex1.data();
        hmOs.run(osH, n, x, wet, [&](double* y, int m) {
            for (int k = 0; k < m; ++k) {
                double v = hmHp.tick(y[k]) * G;
                v = hmT.tick(v + 0.3) - b0;                                   // asymmetric clipping amp (anti-aliased)
                v -= 0.03 * std::tanh(v / 0.03);                              // crossover grit
                v = hmLp1.tick(v);
                v = hmC1.tick(v * 3.0, 0.6);                                  // diode pair 1 (anti-aliased)
                v = hmLp2.tick(v);
                v = hmC2.tick(v * 2.5, 0.5);                                  // diode pair 2 (anti-aliased)
                v = hmDc.tick(v);
                v = hmLow.tick(v); v = hmHi1.tick(v); v = hmHi2.tick(v);      // Low / High tone section
                v = hmOut.tick(v);
                y[k] = std::tanh(v * gl[k >> 1]);
            }
        });
        // the down-sampling FIR can overshoot a clipped wave a little: soft ceiling keeps the pedal inside full scale
        for (int i = 0; i < n; ++i) x[i] = dry[i] * (1.0 - mix[i]) + softKnee(wet[i]) * mix[i];
    }

    // Analog character (opt-in, off = bit-exact bypass), rebuilt after the class-A triode cascade of Pirkle's "Designing Audio
    // Effect Plugins in C++" (ch. 19: TriodeClassA / ClassATubePre): power-supply sag (slow level-dependent gain, which the book's
    // model leaves out), then two triode stages in cascade (biased arctangent waveshaper = asymmetric without a kink, inverted
    // plate output, coupling-capacitor high-pass, cathode-bypass low shelf; two inversions cancel), then a finite-bandwidth
    // low-pass. The waveshapers are anti-aliased with ADAA. No latency.
    void analog(int n, double* x, const double* amt, double sag, double warm, double soft) {
        double mx = amt[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, amt[i]);
        if (mx <= 0.0) {
            if (anaReady) { anaS[0].reset(); anaS[1].reset(); anaLp.reset(); anaEnv = 0.0; anaReady = false; }
            return;
        }
        const double sg = clamp(sag, 0.0, 1.0), wm = clamp(warm, 0.0, 1.0), sf = clamp(soft, 0.0, 1.0);
        anaS[0].set(1.0 + 1.2 * wm, 0.12 * wm, fs, 18.0, 90.0, 4.0 * wm);
        anaS[1].set(1.0 + 0.6 * wm, 0.06 * wm, fs, 18.0, 90.0, 2.0 * wm);
        if (!anaReady) { anaS[0].reset(); anaS[1].reset(); anaReady = true; }
        const double fc = std::min(16000.0 * std::pow(7000.0 / 16000.0, sf), 0.45 * fs);
        anaLp.setCoef(1.0 - std::exp(-kTwoPi * fc / fs));
        const double aA = 1.0 - std::exp(-1.0 / (0.15 * fs)), aR = 1.0 - std::exp(-1.0 / (0.4 * fs));
        for (int i = 0; i < n; ++i) {
            const double in = std::isfinite(x[i]) ? x[i] : 0.0, a = std::fabs(in);
            anaEnv += (a > anaEnv ? aA : aR) * (a - anaEnv);
            double v = in * (1.0 - 0.3 * sg * std::min(1.0, anaEnv * 1.2));                    // sag
            v = anaS[1].tick(anaS[0].tick(v));                                                  // two triode stages
            v = anaLp.tick(v);                                                                  // finite bandwidth
            x[i] = in * (1.0 - amt[i]) + softKnee(v) * amt[i];
        }
    }

    // Crusher (digital lo-fi, original design inspired by the usual "Cutoff / Decim / Gain / Out" crusher pedals): Gain into a
    // soft clipper, Cutoff low-pass, sample-rate reduction by sample-and-hold (Decim, fractional), bit-depth reduction, Level.
    // The aliasing of the decimator is the effect, so it runs at the normal rate without oversampling and has no latency.
    void crusher(int n, double* x, const double* mix, double cutoff, double decim, double gaindb, double bits, const double* level) {
        double mx = mix[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, mix[i]);
        if (mx <= 0.0) {
            if (ctReady) { ctT.reset(); ctLp.reset(); ctPh = 0.0; ctHold = 0.0; ctCutKey = -1.0; ctReady = false; }
            return;
        }
        ctReady = true;
        const double fc = clamp(cutoff, 200.0, std::min(20000.0, 0.45 * fs));
        if (fc != ctCutKey) { ctLp.design(2, fc, fs); ctCutKey = fc; }
        const double D = clamp(decim, 1.0, 64.0), step = 1.0 / D;
        const double G = std::pow(10.0, clamp(gaindb, 0.0, 36.0) / 20.0), Gn = 1.0 / std::sqrt(G);
        const double b = clamp(bits, 2.0, 16.0), q = b >= 15.5 ? 0.0 : std::pow(2.0, b - 1.0);
        for (int i = 0; i < n; ++i) {
            double v = ctT.tick(x[i] * G) * Gn;
            v = ctLp.tick(v);
            ctPh += step;
            if (ctPh >= 1.0) { ctPh -= std::floor(ctPh); ctHold = v; }
            double w = ctHold;
            if (q > 0.0) w = std::floor(w * q + 0.5) / q;
            const double lv = std::pow(10.0, (-24.0 + 24.0 * clamp(level[i], 0.0, 1.0)) / 20.0) * 1.6;
            x[i] = x[i] * (1.0 - mix[i]) + softKnee(w * lv) * mix[i];
        }
    }

    // ProCo Turbo RAT style distortion (from the public analysis of the RAT circuit, LM308 non-inverting stage): gain
    // 1 + Rd/Zg where Zg = (47 ohm + 2.2 uF) || (560 ohm + 4.7 uF) (so the gain rises with frequency: below 60 Hz and
    // below 1.5 kHz it is lower), the LM308 limits bandwidth (gain-bandwidth about 300 kHz, 100 pF across the Distortion
    // pot) and slew rate (0.3 V/us), then a diode pair clips (Clip 0 = 1N914 silicon 0.65 V like the RAT, 1 = LEDs 1.7 V
    // like the Turbo RAT: louder, more open), then the Filter (one-pole low-pass from 32 kHz down to 475 Hz), then Level.
    // Runs at 2x. Slot delay LAT_PEDAL always (dry path through a ring).
    void turboRat(int n, double* x, const double* mix, double dist, double filter, double clip, const double* level) {
        double* dry = outd.data();
        for (int i = 0; i < n; ++i) {
            rtRing[(size_t) rtPos] = x[i];
            rtPos = (rtPos + 1) % (LAT_PEDAL + 1);
            dry[i] = rtRing[(size_t) rtPos];
        }
        double mx = mix[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, mix[i]);
        if (mx <= 0.0) {
            if (rtReady) { rtHpA.reset(); rtHpB.reset(); rtGbw.reset(); rtC4.reset(); rtTone.reset(); rtDc.reset(); rtOs.reset(); rtSlew = 0; rtReady = false; }
            for (int i = 0; i < n; ++i) x[i] = dry[i];
            return;
        }
        const double fs2 = 2.0 * fs;
        auto lpc = [&](double f) { return 1.0 - std::exp(-kTwoPi * std::min(f, 0.45 * fs2) / fs2); };
        const double d = clamp(dist, 0.0, 1.0), fl = clamp(filter, 0.0, 1.0), cl = clamp(clip, 0.0, 1.0);
        const double Rd = 100000.0 * d * d;                                     // audio taper
        const double Gcl = 1.0 + Rd * (1.0 / 47.0 + 1.0 / 560.0);                // closed-loop gain at high frequency
        if (!rtReady) { rtDc.set(1.0, -1.0, 0.0, -(1.0 - kTwoPi * 8.0 / fs2), 0.0); rtReady = true; }
        rtHpA.setCoef(lpc(1539.0)); rtHpB.setCoef(lpc(60.0));                    // HP = x - LP(x)
        rtGbw.setCoef(lpc(300000.0 / Gcl));                                      // gain-bandwidth limit
        rtC4.setCoef(lpc(Rd > 100.0 ? 1.0 / (kTwoPi * Rd * 100e-12) : 0.45 * fs2));
        rtTone.setCoef(lpc(32000.0 * std::pow(475.0 / 32000.0, fl)));
        const double Vf = 0.65 + 1.05 * cl;                                      // diode / LED forward voltage
        const double inV = 0.5;                                                  // volts per unit of input signal
        const double slewMax = 0.3e6 / fs2;                                      // volts per (oversampled) sample
        const double outScale = (1.0 / Vf) * (1.0 + 0.5 * cl);
        double* gl = wh2.data();
        for (int i = 0; i < n; ++i) gl[i] = std::pow(10.0, (-24.0 + 24.0 * clamp(level[i], 0.0, 1.0)) / 20.0) * 1.6;
        double* wet = ex1.data();
        rtOs.run(osH, n, x, wet, [&](double* y, int m) {
            for (int k = 0; k < m; ++k) {
                const double in = y[k] * inV;
                const double h1 = in - rtHpA.tick(in);                           // 1.5 kHz branch (47 ohm)
                const double h2 = in - rtHpB.tick(in);                           // 60 Hz branch (560 ohm)
                double v = in + Rd * (h1 / 47.0 + h2 / 560.0);                   // non-inverting gain stage
                v = rtGbw.tick(v);
                v = rtC4.tick(v);
                v = 4.0 * std::tanh(v * 0.25);                                   // op-amp output swing (9 V rail)
                const double dv = clamp(v - rtSlew, -slewMax, slewMax);          // LM308 slew rate
                rtSlew += dv; v = rtSlew;
                v = clip4(v, Vf);                                                // diode pair
                v = rtDc.tick(v);
                v = rtTone.tick(v) * outScale;                                   // Filter knob
                y[k] = std::tanh(v * gl[k >> 1]);
            }
        });
        for (int i = 0; i < n; ++i) x[i] = dry[i] * (1.0 - mix[i]) + softKnee(wet[i]) * mix[i];
    }

    // Wall stage: splits the sound into low / mid / high (crossovers 80..400 Hz and 1.2..5 kHz, set by Split), drives each
    // band into hard clipping separately (Low and High add extra gain to those bands: concussive low end, piercing highs),
    // adds them and clips the sum again: a dense full-spectrum wall that cannot get thin when one band dies. Runs at 2x,
    // slot delay LAT_PEDAL always, ceiling full scale (soft knee).
    void wall(int n, double* x, const double* mix, double drive, double low, double high, double split, const double* level) {
        double* dry = outd.data();
        for (int i = 0; i < n; ++i) {
            wlRing[(size_t) wlPos] = x[i];
            wlPos = (wlPos + 1) % (LAT_PEDAL + 1);
            dry[i] = wlRing[(size_t) wlPos];
        }
        double mx = mix[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, mix[i]);
        if (mx <= 0.0) {
            if (wlReady) { for (auto& c : wlC) c.reset(); wlLp1.reset(); wlLp2.reset(); wlDc.reset(); wlOs.reset(); wlReady = false; wlKey = -1e30; }
            for (int i = 0; i < n; ++i) x[i] = dry[i];
            return;
        }
        const double fs2 = 2.0 * fs;
        if (!wlReady) { wlDc.set(1.0, -1.0, 0.0, -(1.0 - kTwoPi * 10.0 / fs2), 0.0); wlReady = true; }
        const double sp = clamp(split, 0.0, 1.0);
        if (sp != wlKey) {
            wlLp1.design(2, 80.0 * std::pow(5.0, sp), fs2);
            wlLp2.design(2, std::min(1200.0 * std::pow(4.2, sp), 0.4 * fs2), fs2);
            wlKey = sp;
        }
        const double G = std::pow(10.0, (12.0 + 42.0 * clamp(drive, 0.0, 1.0)) / 20.0);
        const double GL = G * std::pow(10.0, clamp(low, -1.0, 1.0) * 12.0 / 20.0);
        const double GM = G;
        const double GH = G * std::pow(10.0, clamp(high, -1.0, 1.0) * 12.0 / 20.0);
        double* gl = wh2.data();
        for (int i = 0; i < n; ++i) gl[i] = std::pow(10.0, (-24.0 + 24.0 * clamp(level[i], 0.0, 1.0)) / 20.0) * 1.6;
        double* wet = ex1.data();
        wlOs.run(osH, n, x, wet, [&](double* y, int m) {
            for (int k = 0; k < m; ++k) {
                const double in = y[k];
                const double lo = wlLp1.tick(in);
                const double rest = in - lo;
                const double mid = wlLp2.tick(rest);
                const double hi = rest - mid;
                double v = wlC[0].tick(lo * GL, 0.5) + wlC[1].tick(mid * GM, 0.5) + wlC[2].tick(hi * GH, 0.5);   // each band slammed
                v = wlC[3].tick(v * 1.5, 1.0);                                                   // brickwall on the sum
                v = wlDc.tick(v);
                y[k] = std::tanh(v * gl[k >> 1]);
            }
        });
        for (int i = 0; i < n; ++i) x[i] = dry[i] * (1.0 - mix[i]) + softKnee(wet[i]) * mix[i];
    }

    // Fuzz wah (vintage Japanese style, in the spirit of the Guyatone FS-5 / Shin-ei fuzz wahs; no schematic was available,
    // so this is a character model): wah = resonant band-pass sweeping about 400 Hz .. 2.2 kHz (Q 4.5, state variable filter
    // updated every 16 samples so automation never steps), then a raspy asymmetric fuzz with crossover gating and a little
    // octave-up rectifier grit, tone, level. Balance: 0 wah only, 0.5 both, 1 fuzz only. Runs at 2x, slot delay LAT_PEDAL always.
    void fuzzWah(int n, double* x, const double* mix, const double* pedal, double fuzz, double tone, double balance, const double* level) {
        double* dry = outd.data();
        for (int i = 0; i < n; ++i) {
            fwRing[(size_t) fwPos] = x[i];
            fwPos = (fwPos + 1) % (LAT_PEDAL + 1);
            dry[i] = fwRing[(size_t) fwPos];
        }
        double mx = mix[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, mix[i]);
        if (mx <= 0.0) {
            if (fwReady) { fwIc1 = fwIc2 = 0; fwEnv = 0; fwT1.reset(); fwT2.reset(); fwDc.reset(); fwOs.reset(); fwReady = false; }
            for (int i = 0; i < n; ++i) x[i] = dry[i];
            return;
        }
        const double fs2 = 2.0 * fs;
        if (!fwReady) { fwDc.set(1.0, -1.0, 0.0, -(1.0 - kTwoPi * 12.0 / fs2), 0.0); fwK = 1.0 / 4.5; fwReady = true; }
        const double fz = clamp(fuzz, 0.0, 1.0), tn = clamp(tone, 0.0, 1.0), bl = clamp(balance, 0.0, 1.0);
        const double wahAmt = clamp(2.0 * (1.0 - bl), 0.0, 1.0), fuzzAmt = clamp(2.0 * bl, 0.0, 1.0);
        const double Gf = std::pow(10.0, (12.0 + 48.0 * fz) / 20.0), Gw = 2.5, b0 = std::tanh(0.25);
        const double envDecay = std::exp(-1.0 / (0.06 * fs2));
        const double aT = 1.0 - std::exp(-kTwoPi * (700.0 * std::pow(9000.0 / 700.0, tn)) / std::min(fs2, 1e9) );
        fwT1.setCoef(aT); fwT2.setCoef(aT);
        double* gl = wh2.data();
        for (int i = 0; i < n; ++i) gl[i] = std::pow(10.0, (-24.0 + 24.0 * clamp(level[i], 0.0, 1.0)) / 20.0) * 1.6;
        double* wet = ex1.data();
        const double* ped = pedal;
        int cnt = 0;
        fwOs.run(osH, n, x, wet, [&](double* y, int m) {
            for (int k = 0; k < m; ++k) {
                if ((cnt++ & 31) == 0) {                                          // wah coefficients every 16 base samples
                    const double p = clamp(ped[std::min(k >> 1, n - 1)], 0.0, 1.0);
                    const double fc = std::min(400.0 * std::pow(5.5, p), 0.45 * fs2);
                    const double g = std::tan(kPi * fc / fs2);
                    fwA1 = 1.0 / (1.0 + g * (g + fwK)); fwA2 = g * fwA1; fwA3 = g * fwA2;
                }
                const double in = y[k];
                const double v3 = in - fwIc2, v1 = fwA1 * fwIc1 + fwA2 * v3, v2 = fwIc2 + fwA2 * fwIc1 + fwA3 * v3;
                fwIc1 = 2.0 * v1 - fwIc1; fwIc2 = 2.0 * v2 - fwIc2;
                const double w = in * (1.0 - wahAmt) + (v1 * fwK * Gw) * wahAmt;           // wah (band-pass, unity at the peak)
                double a = std::tanh(w * Gf + 0.25) - b0;                                   // asymmetric fuzz
                const double aw = std::fabs(w); fwEnv = std::max(aw, fwEnv * envDecay);
                a -= 0.05 * std::tanh(a / 0.05);                                           // crossover gating (raspy)
                a = clipSoft(a * 1.5, 0.7);
                a += 0.9 * std::min(aw / std::max(fwEnv, 0.01), 1.2) * 0.5;               // octave-up rectifier grit, level independent (added after the clipper so it survives)
                a = fwDc.tick(a);
                a = fwT2.tick(fwT1.tick(a));                                               // fuzz tone
                const double o = w * (1.0 - fuzzAmt) + a * fuzzAmt;
                y[k] = std::tanh(o * gl[k >> 1]);
            }
        });
        for (int i = 0; i < n; ++i) x[i] = dry[i] * (1.0 - mix[i]) + softKnee(wet[i]) * mix[i];
    }

    // Big Muff style fuzz (after the Electro-Harmonix Big Muff Pi, values from public circuit analyses): input booster
    // (about 17 dB), two cascaded clipping stages (23 dB and 25 dB, diode pairs clip at about +-0.6 V, band-limited by their
    // coupling caps and Miller poles), the Sustain control between them, the passive tone stack (low-pass 589 Hz blended with
    // high-pass 1250 Hz: mid scoop near 900 Hz), recovery stage (13 dB), Volume. Runs at 2x, slot delay LAT_PEDAL always.
    static inline double clipSoft(double v, double c) { return v / std::sqrt(1.0 + (v / c) * (v / c)); }   // diode pair in a feedback loop: round knee
    void bigMuff(int n, double* x, const double* mix, double sustain, double tone, const double* level) {
        double* dry = outd.data();
        for (int i = 0; i < n; ++i) {
            bmRing[(size_t) bmPos] = x[i];
            bmPos = (bmPos + 1) % (LAT_PEDAL + 1);
            dry[i] = bmRing[(size_t) bmPos];
        }
        double mx = mix[0];
        for (int i = 1; i < n; ++i) mx = std::max(mx, mix[i]);
        if (mx <= 0.0) {
            if (bmReady) { for (auto& o : bmOp) o.reset(); bmDc.reset(); bmOs.reset(); bmReady = false; }
            for (int i = 0; i < n; ++i) x[i] = dry[i];
            return;
        }
        const double fs2 = 2.0 * fs;
        if (!bmReady) {
            static const double FC[B_N] = { 20.0, 1200.0, 55.0, 1780.0, 94.0, 1170.0, 589.0, 1250.0 };   // HP entries hold a low-pass: HP = x - LP(x)
            for (int j = 0; j < B_N; ++j) bmOp[j].setCoef(1.0 - std::exp(-kTwoPi * FC[j] / fs2));
            bmDc.set(1.0, -1.0, 0.0, -(1.0 - kTwoPi * 8.0 / fs2), 0.0);
            bmReady = true;
        }
        const double s = clamp(sustain, 0.0, 1.0), t = clamp(tone, 0.0, 1.0);
        const double sAtt = std::pow(10.0, -50.0 * (1.0 - s) / 20.0);         // sustain pot: -50 dB .. 0 dB into stage 2
        const double G0 = std::pow(10.0, 17.0 / 20.0), G1 = std::pow(10.0, 23.0 / 20.0), G2 = std::pow(10.0, 25.0 / 20.0), GR = std::pow(10.0, 13.0 / 20.0);
        const double c0 = clipSoft(0.05, 0.6), c1 = clipSoft(0.03, 0.6);
        double* gl = wh2.data();
        for (int i = 0; i < n; ++i) gl[i] = std::pow(10.0, (-30.0 + 30.0 * clamp(level[i], 0.0, 1.0)) / 20.0);
        double* wet = ex1.data();
        bmOs.run(osH, n, x, wet, [&](double* y, int m) {
            for (int k = 0; k < m; ++k) {
                double v = y[k]; v -= bmOp[B_HP0].tick(v);
                v = bmOp[B_LP0].tick(v * G0);                                  // input booster
                v -= bmOp[B_HP1].tick(v);
                v = clipSoft(v * G1 + 0.05, 0.6) - c0;                          // clipping stage 1
                v = bmOp[B_LP1].tick(v);
                v *= sAtt;                                                      // Sustain
                v -= bmOp[B_HP2].tick(v);
                v = clipSoft(v * G2 + 0.03, 0.6) - c1;                          // clipping stage 2
                v = bmOp[B_LP2].tick(v);
                v = bmDc.tick(v);
                const double lp = bmOp[B_TLP].tick(v), hp = v - bmOp[B_THP].tick(v);
                v = ((1.0 - t) * lp + t * hp) * GR;                             // tone stack, recovery stage
                y[k] = std::tanh(v * gl[k >> 1]);
            }
        });
        for (int i = 0; i < n; ++i) x[i] = dry[i] * (1.0 - mix[i]) + softKnee(wet[i]) * mix[i];
    }

    // ---------------------------------------------------------------- harsh stage
    static inline double hshShape(double v, double G, double clip, double fold) {
        const double z = v * G;
        const double y = std::tanh(z) * (1.0 - clip) + std::min(std::max(z, -1.0), 0.8) * clip;
        return y * (1.0 - fold) + std::sin(y * ((1.0 + 5.0 * fold) * (kPi / 2.0))) * fold;
    }

    // x: wet/dry input, modified in place into the blend. All array args are per-sample (length n).
    void harsh(int n, double* x, const double* mix, const double* gain, const double* clip, const double* fold, double fbIn,
               double toneIn, const double* crush, const double* loud, double biteIn, double gateIn, double grate,
               double dutyIn, double splitIn, double bassIn, double lofiIn, double crumbIn, double crate) {
        double mmx = mix[0];
        for (int i = 1; i < n; ++i) mmx = std::max(mmx, mix[i]);
        if (mmx <= 0.0) {
            hshBp.reset(); std::fill(hshHist.begin(), hshHist.end(), 0.0);
            hshHold = 0.0; hshDc.reset(); hshDc2.reset(); hshT.reset();
            hshOpen = true; hshGl.reset(); bassLp.reset(); lofiLp.reset(); hshCopen = true; hshCl.reset();
            return;
        }
        double* G = wh1.data();
        double gmean = 0.0;
        for (int i = 0; i < n; ++i) { G[i] = std::pow(10.0, gain[i] * (HSH_GAIN_DB / 20.0)); gmean += gain[i]; }
        gmean /= n;
        double* dry = sig.data();
        for (int i = 0; i < n; ++i) dry[i] = x[i];
        const double bite = clamp(biteIn, 0.0, 1.0);
        double* xin = hy.data();                                   // clipper input (after bite)
        for (int i = 0; i < n; ++i) xin[i] = x[i];
        if (bite > 0.0) {
            const double a = 1.0 / (1.0 + kTwoPi * HSH_BITE_HZ / fs);
            hshHp.set(a, -a, 0.0, -a, 0.0);
            for (int i = 0; i < n; ++i) { const double h = hshHp.tick(dry[i]); xin[i] = dry[i] * (1.0 - bite) + h * (bite * 6.0); }
        }
        double* y = hyb.data();
        const double fb = clamp(fbIn, 0.0, 1.0);
        if (fb < 1e-3) {
            for (int i = 0; i < n; ++i) y[i] = hshShape(xin[i], G[i], clip[i], fold[i]);
            std::fill(hshHist.begin(), hshHist.end(), 0.0);
        } else {
            const double tone = clamp(toneIn, 80.0, std::min(8000.0, 0.4 * fs));   // upper limit keeps the band-pass valid at very low sample rates
            const double key = std::nearbyint(tone);
            if (key != hshKey) {
                designBandpass1(hshBp, tone / 1.8 / (0.5 * fs), std::min(tone * 1.8, 0.45 * fs) / (0.5 * fs));
                hshKey = key;
            }
            const double g = HSH_FBMAX * std::pow(fb, 1.5);
            const int D = int(clamp(std::nearbyint(fs / tone), 24.0, double(HSH_DMAX)));
            double* yb = ybuf.data();
            for (int i = 0; i < HSH_DMAX; ++i) yb[i] = hshHist[i];
            int i = 0;
            while (i < n) {
                const int L = std::min(D, n - i);
                const int s0 = HSH_DMAX + i - D;
                for (int j = 0; j < L; ++j) {
                    const double tapv = hshBp.tick(yb[s0 + j]);
                    yb[HSH_DMAX + i + j] = hshShape(xin[i + j] + g * tapv, G[i + j], clip[i + j], fold[i + j]);
                }
                i += L;
            }
            for (int k = 0; k < HSH_DMAX; ++k) hshHist[k] = yb[n + k];
            for (int k = 0; k < n; ++k) y[k] = yb[HSH_DMAX + k];
        }
        double cmax = crush[0];
        for (int i = 1; i < n; ++i) cmax = std::max(cmax, crush[i]);
        if (cmax > 0.0) {
            const long long k = 1 + (long long)(crush[n - 1] * 40.0);
            double* tmp = wh2.data();
            for (int i = 0; i < n; ++i) {
                const long long idx = ((hshPos + i) / k) * k - hshPos;
                tmp[i] = (idx >= 0) ? y[std::min<long long>(std::max<long long>(idx, 0), n - 1)] : hshHold;
            }
            hshHold = tmp[n - 1];
            for (int i = 0; i < n; ++i) {
                const double lv = std::pow(2.0, 15.0 - 13.0 * crush[i]);
                y[i] = std::nearbyint(tmp[i] * lv) / lv;
            }
        }
        hshPos += n;
        const double split = clamp(splitIn, 0.0, 1.0);
        if (split > 0.0) {
            const double a2 = 1.0 / (1.0 + kTwoPi * 2500.0 / fs);
            hshHpb.set(a2, -a2, 0.0, -a2, 0.0);
            const double Gb = std::pow(10.0, HSH_GAIN_DB / 20.0);
            for (int i = 0; i < n; ++i) {
                const double yb2 = hshShape(hshHpb.tick(xin[i]), Gb, 1.0, 1.0);
                y[i] = (y[i] + split * yb2) / (1.0 + 0.5 * split);
            }
        }
        const double bass = clamp(bassIn, 0.0, 1.0);
        if (bass > 0.0) {
            const double Gl = std::pow(10.0, (20.0 + 30.0 * gmean) / 20.0);
            for (int i = 0; i < n; ++i) {
                const double yl = hshShape(bassLp.tick(dry[i]), Gl, 1.0, 0.0);
                y[i] = (y[i] + bass * yl) / (1.0 + 0.5 * bass);
            }
        }
        const double softC = clamp(p.hsh_soft, 0.0, 1.0);
        for (int i = 0; i < n; ++i) {
            y[i] = hshDc.tick(y[i]);
            const double v = y[i] * (0.8 + 3.2 * loud[i]);
            y[i] = softC > 0.0 ? (1.0 - softC) * clamp(v, -1.0, 1.0) + softC * hshT.tick(v) : clamp(v, -1.0, 1.0);
        }
        const double lofi = clamp(lofiIn, 0.0, 1.0);
        if (lofi > 0.0) {
            const double fc = 16000.0 * std::pow(2500.0 / 16000.0, lofi);
            const double key = std::nearbyint(fc / 50.0);
            if (key != lofiKey) { lofiLp.design(2, std::min(fc, 0.45 * fs), fs); lofiKey = key; }
            for (int i = 0; i < n; ++i) y[i] = clamp(lofiLp.tick(y[i]) * (1.0 + 0.6 * lofi), -1.0, 1.0);
        }
        const double crumb = clamp(crumbIn, 0.0, 1.0);
        if (crumb > 0.0) {
            double* st = wh3.data();
            bool cur = hshCopen; int pos = 0;
            std::vector<int>& spikes = ev2;
            spikes.clear();
            clockEvents(K_CRB, clamp(crate, 1.0, 4000.0), 1.0, n, ev);
            for (int e : ev) {
                for (int i = pos; i < e; ++i) st[i] = cur ? 1.0 : 0.0;
                cur = rng.uniform() < 0.6; pos = e;
                if (!cur) spikes.push_back(e);
            }
            for (int i = pos; i < n; ++i) st[i] = cur ? 1.0 : 0.0;
            hshCopen = cur;
            hshCl.setCoef(1.0 - std::exp(-1.0 / (0.0003 * fs)));
            for (int i = 0; i < n; ++i) y[i] = y[i] * (1.0 - crumb * (1.0 - hshCl.tick(st[i])));
            for (int e : spikes) y[e] += crumb * (rng.coin() ? 1.0 : -1.0) * rng.uniform(0.3, 1.0);
            for (int i = 0; i < n; ++i) y[i] = clamp(y[i], -1.0, 1.0);
        }
        const double gate = clamp(gateIn, 0.0, 1.0);
        if (gate > 0.0) {
            const double duty = clamp(dutyIn, 0.0, 1.0);
            double* st = wh3.data();
            bool cur = hshOpen; int pos = 0;
            clockEvents(K_HSH, std::max(grate, 0.05), 0.85, n, ev);
            for (int e : ev) {
                for (int i = pos; i < e; ++i) st[i] = cur ? 1.0 : 0.0;
                cur = rng.uniform() < duty; pos = e;
            }
            for (int i = pos; i < n; ++i) st[i] = cur ? 1.0 : 0.0;
            hshOpen = cur;
            hshGl.setCoef(1.0 - std::exp(-1.0 / (0.001 * std::pow(60.0, clamp(p.hsh_edge, 0.0, 1.0)) * fs)));
            for (int i = 0; i < n; ++i) y[i] *= (1.0 - gate) + gate * hshGl.tick(st[i]);
        }
        for (int i = 0; i < n; ++i) {
            const double w = clamp(hshDc2.tick(y[i]), -1.0, 1.0);
            x[i] = dry[i] * (1.0 - mix[i]) + w * mix[i];
        }
    }

    // ---------------------------------------------------------------- one block (n <= MAXB)
    void block(const float* in, float* out, int n);
};

} // namespace alm

#include "alm_block.hpp"
