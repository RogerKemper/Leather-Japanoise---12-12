// One audio block: mirrors ALM_DSP_5_4.py _audio_block() line by line. Included by alm_engine.hpp.
#pragma once
namespace alm {

inline void Engine::block(const float* in, float* out, int n) {
    if (resetReq.exchange(false)) resetState();
    const Params& P = p;
    // intern noise mode change
    curMode = P.noise_mode;

    if (!deterministic) {
        drift = clamp(drift + rng.uniform(-0.00001, 0.00001), -0.01, 0.01);
        jitter = clamp(jitter + rng.uniform(-0.0005, 0.0005), -0.15, 0.15);
    }
    double* t = tt.data();
    for (int i = 0; i < n; ++i) t[i] = (double(i) + sampleCount) / fs;
    sampleCount += n;
    const double lfo = 0.0;                                   // age is frozen at 0 (as in Python)
    const double age_norm = 0.0;

    auto S = [&](int id, double target) { return sm(id, target, n); };
    auto C01 = [&](const double* a, double* o) { for (int i = 0; i < n; ++i) o[i] = clamp(a[i], 0.0, 1.0); return o; };
    (void)C01;

    const double* sub_f  = S(SUB, P.sub_freq);
    const double* fm_f   = S(FM_F, P.fm_freq);
    const double* fm_m   = S(FM_M, P.fm_mod);
    const double* n_mix  = S(N_MIX, P.noise_mix);
    const double* fback  = S(FBACK, P.feedback);
    const double  f_cut  = S(F_CUT, P.filter_cut)[n - 1];
    const double* tex    = S(TEX, P.texture_wave);
    const double  cavv   = S(CAV, P.cavity_size)[n - 1];
    const double* asym_p = S(ASYM, P.asymmetry);
    const double* creep  = S(CREEP, P.creep);
    const double* fric   = S(FRIC, P.friction);
    const double* drv    = S(DRV, P.drive);
    const double* slope  = S(SLOPE, P.noise_slope);
    const double* tens   = S(TENS, P.tension);
    const double* stress = S(STRESS, P.stress);
    const double* fat    = S(FAT, P.fatigue);
    const double* mood_a = S(MOOD, P.mood);
    const double* elast  = S(ELAST, P.elasticity);
    const double  mood   = mood_a[n - 1];

    const double* g_lvl_r = S(G_LVL, P.gen_level);
    const double* g_frq  = S(G_FRQ, P.gen_freq);
    const double  g_clk  = S(G_CLK, P.gen_clock)[n - 1];
    const double* g_inst = S(G_INST, P.gen_inst);
    const double* g_fb   = S(G_FB, P.gen_fb);
    const double  c_rate = S(C_RATE, P.clk_rate)[n - 1];
    const double  c_rnd  = S(C_RND, P.clk_random)[n - 1];
    const double  c_att  = S(C_ATT, P.clk_attack)[n - 1];
    const double  c_rel  = S(C_REL, P.clk_release)[n - 1];
    const double* c_env_r = S(C_ENV, P.clk_env);
    double c_cut = S(C_CUT, P.clk_cut)[n - 1];
    const double* s_mix_r = S(S_MIX, P.scr_mix);
    const double  s_fb   = S(S_FB, P.scr_fb)[n - 1];
    const double  s_cut  = S(S_CUT, P.scr_cut)[n - 1];
    const double  s_pit  = S(S_PIT, P.scr_pitch)[n - 1];
    const double* t_wob_r = S(T_WOB, P.tape_wobble);
    const double* t_sat_r = S(T_SAT, P.tape_sat);
    const double* t_his_r = S(T_HIS, P.tape_hiss);
    const double* rm_mix_r = S(RM_MIX, P.rm_mix);
    const double* rm_frq  = S(RM_FRQ, P.rm_freq);
    const double* rm_shp  = S(RM_SHP, P.rm_shape);
    const double* bm_mix_r = S(BM_MIX, P.bm_mix);
    const double  bm_sus  = S(BM_SUS, P.bm_sustain)[n - 1];
    const double  bm_tone = S(BM_TONE, P.bm_tone)[n - 1];
    const double* bm_lvl  = S(BM_LVL, P.bm_level);
    const double* outg_r = S(OUT_G, std::pow(10.0, clamp(P.out_db, 0.0, 24.0) / 20.0));
    const double* ana_amt_r = S(ANA_AMT, P.ana_amt);
    const double  ana_sag = S(ANA_SAG, P.ana_sag)[n - 1];
    const double  ana_wrm = S(ANA_WRM, P.ana_warm)[n - 1];
    const double  ana_sft = S(ANA_SFT, P.ana_soft)[n - 1];
    const double* ct_mix_r = S(CT_MIX, P.ct_mix);
    const double  ct_cut = S(CT_CUT, P.ct_cutoff)[n - 1];
    const double  ct_dec = S(CT_DEC, P.ct_decim)[n - 1];
    const double  ct_gan = S(CT_GAN, P.ct_gain)[n - 1];
    const double  ct_bit = S(CT_BIT, P.ct_bits)[n - 1];
    const double* ct_lvl = S(CT_LVL, P.ct_level);
    const double* rt_mix_r = S(RT_MIX, P.rt_mix);
    const double  rt_dist = S(RT_DST, P.rt_dist)[n - 1];
    const double  rt_fil  = S(RT_FIL, P.rt_filter)[n - 1];
    const double  rt_clp  = S(RT_CLP, P.rt_clip)[n - 1];
    const double* rt_lvl  = S(RT_LVL, P.rt_level);
    const double* wl_mix_r = S(WL_MIX, P.wl_mix);
    const double  wl_drv  = S(WL_DRV, P.wl_drive)[n - 1];
    const double  wl_low  = S(WL_LOW, P.wl_low)[n - 1];
    const double  wl_hig  = S(WL_HIG, P.wl_high)[n - 1];
    const double  wl_spl  = S(WL_SPL, P.wl_split)[n - 1];
    const double* wl_lvl  = S(WL_LVL, P.wl_level);
    const double* fw_mix_r = S(FW_MIX, P.fw_mix);
    const double* fw_ped  = S(FW_PED, P.fw_pedal);
    const double  fw_fuz  = S(FW_FUZ, P.fw_fuzz)[n - 1];
    const double  fw_ton  = S(FW_TON, P.fw_tone)[n - 1];
    const double  fw_bal  = S(FW_BAL, P.fw_balance)[n - 1];
    const double* fw_lvl  = S(FW_LVL, P.fw_level);
    const double* hm_mix_r = S(HM_MIX, P.hm_mix);
    const double  hm_dist = S(HM_DST, P.hm_dist)[n - 1];
    const double  hm_low  = S(HM_LOW, P.hm_low)[n - 1];
    const double  hm_high = S(HM_HIG, P.hm_high)[n - 1];
    const double* hm_lvl  = S(HM_LVL, P.hm_level);
    const double* eqg[10] = { S(EQ_0, P.eq_31), S(EQ_1, P.eq_63), S(EQ_2, P.eq_125), S(EQ_3, P.eq_250), S(EQ_4, P.eq_500),
                              S(EQ_5, P.eq_1k), S(EQ_6, P.eq_2k), S(EQ_7, P.eq_4k), S(EQ_8, P.eq_8k), S(EQ_9, P.eq_16k) };
    const int eqm = (P.eq_mode == 1 || P.eq_mode == 2) ? P.eq_mode : 0;
    const double* h_mix_r = S(H_MIX, P.hsh_mix);
    const double* h_gain_r = S(H_GAIN, P.hsh_gain);
    const double* h_clip_r = S(H_CLIP, P.hsh_clip);
    const double* h_fold_r = S(H_FOLD, P.hsh_fold);
    const double  h_fb   = S(H_FB, P.hsh_fb)[n - 1];
    const double  h_tone = S(H_TONE, P.hsh_tone)[n - 1];
    const double* h_crsh_r = S(H_CRSH, P.hsh_crush);
    const double* h_loud_r = S(H_LOUD, P.hsh_loud);
    const double  h_bite = S(H_BITE, P.hsh_bite)[n - 1];
    const double  h_gate = S(H_GATE, P.hsh_gate)[n - 1];
    const double  h_grt  = S(H_GRT, P.hsh_rate)[n - 1];
    const double  h_duty = S(H_DUTY, P.hsh_duty)[n - 1];
    const double  h_splt = S(H_SPLT, P.hsh_split)[n - 1];
    const double  h_bass = S(H_BASS, P.hsh_bass)[n - 1];
    const double  h_lofi = S(H_LOFI, P.hsh_lofi)[n - 1];
    const double  h_crmb = S(H_CRMB, P.hsh_crumb)[n - 1];
    const double  h_crt  = S(H_CRT, P.hsh_crate)[n - 1];
    const double* m_lvl_r = S(M_LVL, P.metal_level);
    const double  m_size = S(M_SIZE, P.metal_size)[n - 1];
    const double  m_damp = S(M_DAMP, P.metal_damp)[n - 1];
    const double  m_scr  = S(M_SCR, P.metal_scrape)[n - 1];
    const double  m_hit  = S(M_HIT, P.metal_hit)[n - 1];
    const double* in_lvl_r = S(IN_LVL, P.in_level);
    const double* fx_in_r = S(FX_IN, P.fx_in);
    const double* fx_wet_r = S(FX_WET, P.fx_wet);
    const bool effect = (P.mode == 1);
    const double* master_r = S(MASTER, P.master);

    // clipped copies (in place on the control arrays, they are ours)
    auto clip01 = [&](const double* a) { double* w = const_cast<double*>(a); for (int i = 0; i < n; ++i) w[i] = clamp(w[i], 0.0, 1.0); return (const double*)w; };
    const double* rm_mix = clip01(rm_mix_r);
    const double* hm_mix = clip01(hm_mix_r);
    const double* bm_mix = clip01(bm_mix_r);
    const double* fw_mix = clip01(fw_mix_r);
    const double* ana_amt = clip01(ana_amt_r);
    const double* ct_mix = clip01(ct_mix_r);
    const double* rt_mix = clip01(rt_mix_r);
    const double* wl_mix = clip01(wl_mix_r);
    const double* h_mix = clip01(h_mix_r);  const double* h_gain = clip01(h_gain_r);
    const double* h_clip = clip01(h_clip_r); const double* h_fold = clip01(h_fold_r);
    const double* h_crsh = clip01(h_crsh_r); const double* h_loud = clip01(h_loud_r);
    const double* g_lvl = clip01(g_lvl_r);   const double* c_env = clip01(c_env_r);
    const double* s_mix = clip01(s_mix_r);
    const double* t_wob = clip01(t_wob_r);   const double* t_sat = clip01(t_sat_r); const double* t_his = clip01(t_his_r);
    const double* m_lvl = clip01(m_lvl_r);   const double* in_lvl = clip01(in_lvl_r);
    c_cut = clamp(c_cut, 0.0, 1.0);

    // ---- breath
    double* breath = wh1.data();                               // reuse scratch carefully: generator uses wh1 too -> compute later
    (void)breath;
    // ---- noise bus
    double* noise = noiseBus.data();
    if (effect) { for (int i = 0; i < n; ++i) noise[i] = 0.0; } else noiseBusRun(n, noise);
    for (int i = 0; i < n; ++i) {
        const double slope_gain = std::pow(10.0, clamp(slope[i], -60.0, 60.0) / 20.0);
        const double nm = n_mix[i] * (0.9 + lfo * 0.1) * slope_gain * (1.0 + fric[i] * 0.5) * (1.0 + age_norm * 0.4) *
                          (1.0 + mood_a[i] * 0.15);
        noise[i] *= nm;
    }

    // ---- FM voice and sub
    double* voiceb = voice.data(); double* subb = sub.data();
    if (effect) { for (int i = 0; i < n; ++i) { voiceb[i] = 0.0; subb[i] = 0.0; } }
    else {
        double mp = modPhase, cp = fmPhase, sp = subPhase;
        for (int i = 0; i < n; ++i) {
            const double fm_env = (120.0 + stress[i] * 1400.0) * (1.0 - age_norm * 0.5) * (0.6 + 0.8 * elast[i]);
            const double dfreq = fm_f[i] * (1.0 + drift + lfo * 0.002 + mood_a[i] * 0.015);
            mp += kTwoPi * fm_m[i] / fs;
            cp += kTwoPi * dfreq / fs;
            sp += kTwoPi * sub_f[i] / fs;
            voiceb[i] = std::sin(cp + std::sin(mp) * fm_env + jitter);
            subb[i] = std::sin(sp) * (0.25 + tens[i]) * (1.0 + mood_a[i] * 0.3);
        }
        modPhase = std::fmod(mp, kTwoPi); fmPhase = std::fmod(cp, kTwoPi); subPhase = std::fmod(sp, kTwoPi);
    }

    // ---- generator, clock/env/S&H
    double* genb = gen.data();
    if (effect) { for (int i = 0; i < n; ++i) genb[i] = 0.0; }
    else generator(n, g_lvl, g_frq, g_clk, g_inst, g_fb, c_rnd, genb);
    clockEvents(K_CTRL, c_rate, c_rnd, n, ev);
    double* envb = env.data();
    clockEnv(n, ev, c_att, c_rel, envb);
    double* shb = sh.data();
    sampleHold(n, ev, shb);

    if (effect) { for (int i = 0; i < n; ++i) metal[i] = 0.0; }
    else metalRun(n, m_lvl, m_size, m_damp, m_scr, m_hit, metal.data());

    // ---- live input
    double* liveb = live.data();
    if (effect) {
        // Effect mode: the input audio is the only source (gain fx_in, no soft limiter, no breath).
        double pk = 0.0;
        for (int i = 0; i < n; ++i) {
            double x = in ? double(in[i]) : 0.0;
            if (!std::isfinite(x)) x = 0.0;
            pk = std::max(pk, std::fabs(x));
            liveb[i] = clamp(x * clamp(fx_in_r[i], 0.0, 16.0), -16.0, 16.0);
        }
        inPeak = std::min(std::max(pk, inPeak * 0.9), 4.0);
    } else {
        double lmax = in_lvl[0];
        for (int i = 1; i < n; ++i) lmax = std::max(lmax, in_lvl[i]);
        if (!in || lmax <= 0.0) { inPeak *= 0.9; for (int i = 0; i < n; ++i) liveb[i] = 0.0; }
        else {
            double pk = 0.0;
            for (int i = 0; i < n; ++i) {
                double x = in[i]; if (!std::isfinite(x)) x = 0.0;
                pk = std::max(pk, std::fabs(x));
                liveb[i] = std::tanh(x * in_lvl[i] * 6.0);
            }
            inPeak = std::min(std::max(pk, inPeak * 0.9), 4.0);
        }
    }

    // ---- sum
    double* rawb = raw.data();
    for (int i = 0; i < n; ++i) {
        const double bd = 0.35 * (1.0 - age_norm * 0.45) * (1.0 + mood_a[i] * 0.2);
        const double br = effect ? 1.0 : 0.6 + std::sin(kTwoPi * 0.02 * t[i]) * bd;
        const double eg = (1.0 - c_env[i]) + c_env[i] * envb[i];
        envG[i] = eg;
        rawb[i] = (voiceb[i] * 0.45 + noise[i] + subb[i] + genb[i] * 0.5 + metal[i] * 0.8 + liveb[i]) * br * eg;
    }

    // ---- feedback buffer read
    double* mixedb = mixed.data();
    for (int i = 0; i < n; ++i) {
        double delay = 2000.0 + 800.0 * tex[i] + creep[i] * 1200.0;
        delay = clamp(delay, n + 2.0, double(bufLen) - n - 2.0);
        const double pos = double(ptr) - delay + double(i);
        const double i0f = std::floor(pos);
        const double fr = pos - i0f;
        const long long i0 = (long long)i0f;
        const int a = int(((i0 % bufLen) + bufLen) % bufLen);
        const int b = int((((i0 + 1) % bufLen) + bufLen) % bufLen);
        const double tp = double(leatherBuf[a]) * (1.0 - fr) + double(leatherBuf[b]) * fr;
        mixedb[i] = rawb[i] + tp * fback[i];
    }

    // ---- saturation
    double* asymv = delayv.data(); double* drivev = mask.data();
    for (int i = 0; i < n; ++i) {
        asymv[i] = (asym_p[i] - 0.5) * 0.6;
        drivev[i] = (1.0 + tens[i] * 2.0 + stress[i] * 3.0 + fat[i] * 4.0) * drv[i] * (1.0 - age_norm * 0.35);
    }
    double* satb = satv.data();
    saturate(n, mixedb, asymv, drivev, satb);

    // ---- cavity
    if (cavv > 0.01) {
        if (cavv != cavCached) {
            const double freq = 150.0 + cavv * 900.0, Q = 2.0 + cavv * 10.0;
            const double w0 = kTwoPi * freq / fs, alpha = std::sin(w0) / (2.0 * Q), c = std::cos(w0);
            cav.set(alpha / (1.0 + alpha), 0.0, -alpha / (1.0 + alpha), -2.0 * c / (1.0 + alpha), (1.0 - alpha) / (1.0 + alpha));
            cavCached = cavv;
        }
        for (int i = 0; i < n; ++i) satb[i] = satb[i] + cav.tick(satb[i]) * cavv * 0.65;
    } else cav.reset();

    // ---- one-pole lowpass
    const double cut = clamp(f_cut + stress[n - 1] * 0.35 - fat[n - 1] * 0.25 + lfo * 0.03 - age_norm * 0.12 + mood * 0.05 +
                                 c_cut * shb[n - 1] * 0.30, 0.001, 0.99);
    double* outfb = outf.data();
    lp.set(cut, 0.0, 0.0, -(1.0 - cut), 0.0);
    for (int i = 0; i < n; ++i) outfb[i] = lp.tick(satb[i]);

    scream(n, outfb, s_mix, s_fb, s_cut, s_pit);

    // ---- DC block + tanh limiter
    bool bad = false;
    float* outBlk = lastOut;
    double* sg = sig.data();
    for (int i = 0; i < n; ++i) {
        const double d = dc.tick(outfb[i]);
        const float o = float(std::tanh(d * 0.85) * (1.0 / 0.85));
        if (!std::isfinite(o)) bad = true;
        outBlk[i] = o;
    }
    if (bad) { resetState(); for (int i = 0; i < n; ++i) { outBlk[i] = 0.0f; out[i] = 0.0f; } return; }
    for (int i = 0; i < n; ++i) { leatherBuf[(ptr + i) % bufLen] = outBlk[i]; sg[i] = double(outBlk[i]) * 0.707; }
    ptr = (ptr + n) % bufLen;

    // ---- tape, harsh, master
    double* tapeo = tapeOut.data();
    tape(n, sg, t, t_wob, t_sat, t_his, tapeo);
    for (int i = 0; i < n; ++i) sg[i] = tapeo[i];
    ringMod(n, sg, rm_mix, rm_frq, rm_shp);
    if (eqm != eqLast) { for (auto& b : eqBq) b.reset(); eqLast = eqm; }      // Off / Pre / Post: start clean
    if (eqm == 1) { eqRun(n, sg, eqg); for (int i = 0; i < n; ++i) sg[i] = softKnee(sg[i]); }   // boosts never pass full scale
    turboRat(n, sg, rt_mix, rt_dist, rt_fil, rt_clp, rt_lvl);
    fuzzWah(n, sg, fw_mix, fw_ped, fw_fuz, fw_ton, fw_bal, fw_lvl);
    bigMuff(n, sg, bm_mix, bm_sus, bm_tone, bm_lvl);
    hm2(n, sg, hm_mix, hm_dist, hm_low, hm_high, hm_lvl);
    wall(n, sg, wl_mix, wl_drv, wl_low, wl_hig, wl_spl, wl_lvl);
    crusher(n, sg, ct_mix, ct_cut, ct_dec, ct_gan, ct_bit, ct_lvl);
    harsh(n, sg, h_mix, h_gain, h_clip, h_fold, h_fb, h_tone, h_crsh, h_loud, h_bite, h_gate, h_grt, h_duty, h_splt, h_bass,
          h_lofi, h_crmb, h_crt);
    if (eqm == 2) { eqRun(n, sg, eqg); for (int i = 0; i < n; ++i) sg[i] = kneeEq.tick(sg[i]); }
    analog(n, sg, ana_amt, ana_sag, ana_wrm, ana_sft);
    {   // output gain: makes quiet sounds louder, soft ceiling keeps it inside full scale (then Master). Off = bit-exact.
        bool useG = false;
        for (int i = 0; i < n; ++i) if (outg_r[i] > 1.000001) { useG = true; break; }
        if (useG) for (int i = 0; i < n; ++i) sg[i] = kneeOut.tick(sg[i] * outg_r[i]); else kneeOut.reset();
    }
    if (effect) {
        // dry path delayed by LATENCY so dry and wet line up; wet is silenced when the input has been silent (no sound of its own)
        const double decay = std::exp(-1.0 / (0.4 * fs));
        double* dd = dryD.data();
        for (int i = 0; i < n; ++i) {
            double x = in ? double(in[i]) : 0.0;
            if (!std::isfinite(x)) x = 0.0;
            dryRing[(size_t) dryPos] = x;
            dryPos = (dryPos + 1) % (LATENCY + 1);
            dd[i] = dryRing[(size_t) dryPos];                // sample from LATENCY samples ago
            fxEnv = std::max(std::fabs(x * clamp(fx_in_r[i], 0.0, 16.0)), fxEnv * decay);
            // smooth gate: fully closed below -80 dBFS of input activity, fully open above -60 dBFS
            const double gx = clamp((fxEnv - 1.0e-4) / (1.0e-3 - 1.0e-4), 0.0, 1.0);
            const double gate = gx * gx * (3.0 - 2.0 * gx);
            const double w = clamp(fx_wet_r[i], 0.0, 1.0);
            sg[i] = dd[i] * (1.0 - w) + sg[i] * gate * w;
        }
    }
    // last line of defence: anything non-finite after the chain (harsh / ring / tape) clears the state and outputs silence
    {
        bool bad2 = false;
        for (int i = 0; i < n; ++i) if (!std::isfinite(sg[i])) { bad2 = true; break; }
        if (bad2) { resetState(); for (int i = 0; i < n; ++i) out[i] = 0.0f; return; }
    }
    double pk = 0.0;
    for (int i = 0; i < n; ++i) {
        const float m = float(sg[i] * clamp(master_r[i], 0.0, 1.0));
        out[i] = m;
        pk = std::max(pk, double(std::fabs(m)));
    }
    level = std::max(pk, level * 0.9);
}

} // namespace alm
