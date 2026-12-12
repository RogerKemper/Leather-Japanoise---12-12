// Headless test of the plugin wrapper (no audio device). Prints PASS/FAIL lines.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>
#include <set>
static int fails = 0;
static void ok(bool c, const juce::String& m) { std::printf("%s %s\n", c ? "PASS" : "FAIL", m.toRawUTF8()); if (!c) ++fails; }
using G = AlmProcessor::Group;

static std::vector<float> snapshot(AlmProcessor& p)
{
    std::vector<float> v;
    for (int i = 0; i < AlmProcessor::kN; ++i) v.push_back(p.param(i)->convertFrom0to1(p.param(i)->getValue()));
    return v;
}
static std::set<juce::String> changed(AlmProcessor& p, const std::vector<float>& a)
{
    std::set<juce::String> s; auto b = snapshot(p);
    for (int i = 0; i < AlmProcessor::kN; ++i) if (std::fabs(a[(size_t) i] - b[(size_t) i]) > 1e-6f) s.insert(AlmProcessor::paramId(i));
    return s;
}
static bool anyWith(const std::set<juce::String>& s, const char* prefix) { for (auto& x : s) if (x.startsWith(prefix)) return true; return false; }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    AlmProcessor p;
    p.modeParam->setValueNotifyingHost(0.0f);   // the synth-side tests below run in Synth mode (the plugin itself loads as Effect)
    p.setPlayConfigDetails(2, 2, 48000, 512);
    p.prepareToPlay(48000, 512);
    ok(p.getParameters().size() == AlmProcessor::kN + 8, "host parameters (engine + master, noise, oversampling, mode, effect gain, dry/wet, EQ mode, output gain): " + juce::String(p.getParameters().size()));
    ok(p.getNumPrograms() == 27 && p.getProgramName(0) == "Init" && p.getProgramName(3) == "FX Ring metal", "27 programs, #3 = " + p.getProgramName(3));
    ok(p.isBusesLayoutSupported([] { juce::AudioProcessor::BusesLayout l; l.inputBuses.add(juce::AudioChannelSet::stereo()); l.outputBuses.add(juce::AudioChannelSet::stereo()); return l; }()), "stereo in/out layout accepted");

    // ---- audio: finite, non-silent, bounded by Master, mono on every channel
    juce::AudioBuffer<float> b(2, 512); juce::MidiBuffer mb;
    double rms = 0, pk = 0; bool finite = true, same = true;
    for (int i = 0; i < 400; ++i)
    {
        b.clear(); p.processBlock(b, mb);
        for (int s = 0; s < 512; ++s) { float v = b.getSample(0, s); rms += v * v; pk = std::max(pk, (double) std::fabs(v)); finite &= std::isfinite(v); same &= (v == b.getSample(1, s)); }
    }
    ok(finite && same && rms > 0, "defaults: finite, same on both channels, rms " + juce::String(std::sqrt(rms / (400 * 512)), 3));

    // ---- Master is a hard ceiling
    p.masterParam->setValueNotifyingHost(p.masterParam->convertTo0to1(0.3f));
    for (const char* id : { "hsh_mix", "hsh_gain", "hsh_loud", "hsh_fb", "drive" })
        p.param(p.indexOf(id))->setValueNotifyingHost(1.0f);
    pk = 0;
    for (int i = 0; i < 300; ++i) { b.clear(); p.processBlock(b, mb); if (i >= 40) for (int s = 0; s < 512; ++s) pk = std::max(pk, (double) std::fabs(b.getSample(0, s))); }
    ok(pk <= 0.3001 && pk > 0.05, "Harsh at maximum, Master 0.3 (after the 30 ms smoothing): peak " + juce::String(pk, 4) + " <= 0.3");
    p.panic();
    ok(p.param(p.indexOf("hsh_mix"))->getValue() == 0.0f && p.param(p.indexOf("hsh_gate"))->getValue() == 0.0f, "PANIC: harsh and gate off");
    p.masterParam->setValueNotifyingHost(p.masterParam->convertTo0to1(0.8f));

    // ---- randomize groups
    p.applyPreset(0);
    auto voiceSet = std::set<juce::String> { "sub_freq", "fm_freq", "fm_mod", "noise_mix", "feedback", "filter_cut", "texture_wave", "cavity_size", "asymmetry", "creep", "friction", "tension", "elasticity" };
    for (int t = 0; t < 40; ++t)
    {
        auto a = snapshot(p); p.randomize(G::Voice); auto c = changed(p, a);
        for (auto& x : c) if (!voiceSet.count(x)) { ok(false, "Voice randomize touched " + x); break; }
    }
    { auto a = snapshot(p); p.randomize(G::Voice); auto c = changed(p, a); ok(c.size() >= 8, "Voice randomize changed " + juce::String((int) c.size())); }
    { auto a = snapshot(p); p.randomize(G::Chaos); auto c = changed(p, a);
      bool bad = anyWith(c, "hsh_") || anyWith(c, "sub_") || anyWith(c, "fm_") || anyWith(c, "metal") || c.count("in_level");
      ok(!bad && c.size() >= 8, "Chaos randomize only Chaos controls (" + juce::String((int) c.size()) + ")"); }
    for (int t = 0; t < 40; ++t)
    {
        auto a = snapshot(p); p.randomize(G::Harsh); auto c = changed(p, a);
        bool bad = c.count("hsh_mix") || c.count("hsh_gate"); for (auto& x : c) if (!x.startsWith("hsh_")) bad = true;
        if (bad) { ok(false, "Harsh randomize touched something else"); break; }
        if (t == 39) ok(true, "Harsh randomize: only hsh_*, never hsh_mix / hsh_gate");
    }
    for (int t = 0; t < 60; ++t)
    {
        p.randomize(G::All);
        if (p.param(p.indexOf("hsh_mix"))->getValue() != 0.0f || p.param(p.indexOf("hsh_gate"))->getValue() != 0.0f || p.param(p.indexOf("in_level"))->getValue() != 0.0f)
        { ok(false, "ALL switched on harsh/gate/input"); break; }
        if (t == 59) ok(true, "Randomize ALL never switches Harsh / gate / input on (60 runs)");
    }
    // ---- ring modulator: off by default, only in Chaos group, only moves when mixed in
    {
        AlmProcessor r; r.setPlayConfigDetails(2, 2, 48000, 512); r.prepareToPlay(48000, 512);
        ok(r.param(r.indexOf("rm_mix"))->getValue() == 0.0f, "ring mod is off by default");
        bool inChaos = false; for (int t2 = 0; t2 < 80; ++t2) { auto a = snapshot(r); r.randomize(G::Chaos); auto c = changed(r, a); if (c.count("rm_freq")) inChaos = true; if (c.count("rm_mix") || c.count("rm_freq")) { if (anyWith(c, "hsh_") || c.count("sub_freq")) { ok(false, "Chaos randomize leaked"); break; } } }
        ok(inChaos, "Randomize Chaos reaches the ring modulator controls");
        auto a = snapshot(r); r.randomize(G::Voice); r.randomize(G::Harsh); auto c = changed(r, a); ok(!c.count("rm_mix") && !c.count("rm_freq") && !c.count("rm_shape"), "Voice and Harsh randomize leave ring mod alone");
    }
    // ---- mutate + locks
    p.applyPreset(0);
    const int ifc = p.indexOf("filter_cut"), ifm = p.indexOf("fm_freq");
    p.setLocked(ifc, true);
    const float lockedBefore = p.param(ifc)->getValue();
    p.mutateAmount.store(0.2f);
    for (int t = 0; t < 20; ++t) { p.mutate(); p.randomize(G::All); p.randomize(G::Voice); }
    ok(p.param(ifc)->getValue() == lockedBefore, "locked control survives Mutate and every randomize");
    ok(p.param(p.indexOf("hsh_mix"))->getValue() == 0.0f, "Mutate never turns harsh on");
    ok(p.param(ifm)->getValue() != 0.0f, "unlocked control moves");
    p.applyPreset(7);
    ok(p.param(ifc)->getValue() == lockedBefore, "factory preset leaves a locked control alone");
    p.setLocked(ifc, false);

    // ---- presets
    p.applyPreset(20);
    ok(p.param(p.indexOf("hsh_mix"))->getValue() == 1.0f && p.param(p.indexOf("hsh_gate"))->getValue() == 1.0f, "preset 'Masonna burst' sets harsh + gate");
    p.applyPreset(0);
    ok(p.param(p.indexOf("hsh_mix"))->getValue() == 0.0f, "preset 'Init' is all neutral");

    // ---- state round trip
    p.randomize(G::All); p.setLocked(3, true); p.setLocked(40, true);
    auto before = snapshot(p); juce::MemoryBlock mbk; p.getStateInformation(mbk);
    AlmProcessor q; q.setPlayConfigDetails(2, 2, 48000, 512); q.prepareToPlay(48000, 512);
    q.setStateInformation(mbk.getData(), (int) mbk.getSize());
    auto after = snapshot(q); bool same2 = true; for (size_t i = 0; i < before.size(); ++i) same2 &= std::fabs(before[i] - after[i]) < 1e-3f * std::max(1.0f, std::fabs(before[i]));
    ok(same2, "state save/restore keeps all engine values");
    ok(q.isLocked(3) && q.isLocked(40) && !q.isLocked(5), "state save/restore keeps locks");

    // ---- different block sizes, mono layout, input present
    for (int bs : { 1, 7, 64, 333, 4096 })
    {
        AlmProcessor r; r.setPlayConfigDetails(2, 2, 44100, bs); r.prepareToPlay(44100, bs);
        juce::AudioBuffer<float> bb(2, bs); bool fin = true;
        for (int i = 0; i < 40; ++i) { for (int s = 0; s < bs; ++s) { bb.setSample(0, s, 0.2f * std::sin(0.05f * (float) s)); bb.setSample(1, s, 0.1f); } r.processBlock(bb, mb); for (int s = 0; s < bs; ++s) fin &= std::isfinite(bb.getSample(0, s)); }
        ok(fin, "block size " + juce::String(bs) + ": finite");
    }
    // live input reaches the output only when Input Level > 0
    {
        AlmProcessor r; r.setPlayConfigDetails(2, 2, 48000, 512); r.prepareToPlay(48000, 512);
        r.applyPreset(0); r.modeParam->setValueNotifyingHost(0.0f);
        auto run = [&](float lvl) { r.param(r.indexOf("in_level"))->setValueNotifyingHost(lvl); juce::AudioBuffer<float> bb(2, 512); double e = 0; for (int i = 0; i < 60; ++i) { for (int s = 0; s < 512; ++s) { float x = 0.5f * std::sin(0.3f * (float) (s + i * 512)); bb.setSample(0, s, x); bb.setSample(1, s, x); } r.processBlock(bb, mb); if (i > 20) for (int s = 0; s < 512; ++s) e += std::fabs(bb.getSample(0, s)); } return e; };
        const double e0 = run(0.0f); const double e1 = run(1.0f);
        ok(e1 > e0 * 1.05, "Input Level 1 changes the output vs 0 (" + juce::String(e0, 1) + " -> " + juce::String(e1, 1) + ")");
    }

    // ---- Effect mode through the plugin: silent without input, stereo kept, dry/wet, latency, programs
    {
        AlmProcessor r; r.setPlayConfigDetails(2, 2, 48000, 512); r.prepareToPlay(48000, 512);
        ok(r.getLatencySamples() == alm::LATENCY, "plugin reports latency " + juce::String(r.getLatencySamples()) + " samples");
        r.applyPreset(3);
        ok(r.isEffectMode() && r.getProgramName(3) == "FX Ring metal", "FX preset switches to Effect mode");
        // silence in -> silence out
        juce::AudioBuffer<float> bb(2, 512); double e0 = 0; for (int i = 0; i < 100; ++i) { bb.clear(); r.processBlock(bb, mb); for (int c = 0; c < 2; ++c) for (int s = 0; s < 512; ++s) e0 += std::fabs(bb.getSample(c, s)); }
        ok(e0 == 0.0, "Effect mode, no audio in: output is exactly silent");
        // left only in -> right stays silent (stereo kept), left has sound
        double eL = 0, eR = 0;
        for (int i = 0; i < 60; ++i) { for (int s = 0; s < 512; ++s) { bb.setSample(0, s, 0.4f * std::sin(0.07f * (float) (s + i * 512))); bb.setSample(1, s, 0.0f); } r.processBlock(bb, mb); if (i > 10) for (int s = 0; s < 512; ++s) { eL += std::fabs(bb.getSample(0, s)); eR += std::fabs(bb.getSample(1, s)); } }
        ok(eL > 1.0 && eR == 0.0, "left-only input: left processed, right silent (L " + juce::String(eL, 1) + ", R " + juce::String(eR, 1) + ")");
        // dry/wet 0 passes the input
        r.fxWetParam->setValueNotifyingHost(0.0f); r.masterParam->setValueNotifyingHost(r.masterParam->convertTo0to1(1.0f));
        double d = 0; juce::AudioBuffer<float> keep(2, 512);
        for (int i = 0; i < 80; ++i) { for (int s = 0; s < 512; ++s) { float x = 0.3f * std::sin(0.05f * (float) (s + i * 512)); bb.setSample(0, s, x); bb.setSample(1, s, x); } r.processBlock(bb, mb); }
        for (int s = 0; s < 512; ++s) { float x = 0.3f * std::sin(0.05f * (float) (s + 79 * 512 - alm::LATENCY)); d = std::max(d, (double) std::fabs(bb.getSample(0, s) - x)); }
        ok(d < 1e-4, "dry/wet 0: output = input delayed by the reported latency (max diff " + juce::String(d, 6) + ")");
        // mono layouts
        AlmProcessor m1; m1.setPlayConfigDetails(1, 1, 48000, 256); m1.prepareToPlay(48000, 256); m1.applyPreset(10);
        juce::AudioBuffer<float> mono(1, 256); bool fin = true; for (int i = 0; i < 40; ++i) { for (int s = 0; s < 256; ++s) mono.setSample(0, s, 0.2f * std::sin(0.1f * (float) s)); m1.processBlock(mono, mb); for (int s = 0; s < 256; ++s) fin &= std::isfinite(mono.getSample(0, s)); }
        ok(fin, "mono in / mono out in Effect mode: finite");
        // a synth preset switches back to Synth mode
        ok(r.modeParam->getValue() > 0.5f && AlmProcessor().isEffectMode(), "the plugin loads in Effect mode by default");
    }
    // ---- pedals are never touched by Randomize / Mutate; PANIC turns the HM-2 off
    {
        AlmProcessor q; q.setPlayConfigDetails(2, 2, 48000, 512); q.prepareToPlay(48000, 512);
        q.param(q.indexOf("hm_mix"))->setValueNotifyingHost(0.0f);
        q.param(q.indexOf("eq_1k"))->setValueNotifyingHost(q.param(q.indexOf("eq_1k"))->convertTo0to1(5.0f));
        q.param(q.indexOf("hm_dist"))->setValueNotifyingHost(0.33f);
        auto before = snapshot(q); bool kept = true;
        for (int t = 0; t < 60; ++t)
        {
            q.randomize((G) (t % 4)); q.mutate();
            for (const char* id : { "hm_mix", "hm_dist", "hm_low", "hm_high", "hm_level", "bm_mix", "bm_sustain", "bm_tone", "bm_level", "ana_amt", "ana_sag", "ana_warm", "ana_soft", "ct_mix", "ct_cutoff", "ct_decim", "ct_gain", "ct_bits", "ct_level", "rt_mix", "rt_dist", "rt_filter", "rt_clip", "rt_level", "wl_mix", "wl_drive", "wl_low", "wl_high", "wl_split", "wl_level", "fw_mix", "fw_pedal", "fw_fuzz", "fw_tone", "fw_balance", "fw_level", "eq_31", "eq_1k", "eq_16k" })
                kept &= std::fabs(q.param(q.indexOf(id))->convertFrom0to1(q.param(q.indexOf(id))->getValue()) - before[(size_t) q.indexOf(id)]) < 1e-5f;
            kept &= q.eqModeParam->getValue() == 0.0f;
        }
        ok(kept, "Randomize (all groups) and Mutate never touch the HM-2, Big Muff, Fuzz wah or EQ (60 runs)");
        q.param(q.indexOf("hm_mix"))->setValueNotifyingHost(1.0f); q.param(q.indexOf("bm_mix"))->setValueNotifyingHost(1.0f); q.param(q.indexOf("fw_mix"))->setValueNotifyingHost(1.0f); q.param(q.indexOf("rt_mix"))->setValueNotifyingHost(1.0f); q.param(q.indexOf("wl_mix"))->setValueNotifyingHost(1.0f); q.param(q.indexOf("ana_amt"))->setValueNotifyingHost(1.0f); q.param(q.indexOf("ct_mix"))->setValueNotifyingHost(1.0f); q.panic();
        ok(q.param(q.indexOf("hm_mix"))->getValue() == 0.0f && q.param(q.indexOf("bm_mix"))->getValue() == 0.0f && q.param(q.indexOf("fw_mix"))->getValue() == 0.0f && q.param(q.indexOf("rt_mix"))->getValue() == 0.0f && q.param(q.indexOf("wl_mix"))->getValue() == 0.0f && q.param(q.indexOf("ana_amt"))->getValue() == 0.0f && q.param(q.indexOf("ct_mix"))->getValue() == 0.0f, "PANIC turns every pedal, Crusher and Analog off (incl. Turbo RAT and Wall)");
        AlmProcessor fwp; fwp.setPlayConfigDetails(2, 2, 48000, 512); fwp.prepareToPlay(48000, 512); fwp.applyPreset(12);
        ok(fwp.isEffectMode() && fwp.param(fwp.indexOf("fw_mix"))->getValue() > 0.5f && fwp.getProgramName(12) == "FX Fuzz wah", "preset FX Fuzz wah: Effect mode, Fuzz wah on");
        fwp.applyPreset(0); ok(fwp.param(fwp.indexOf("fw_mix"))->getValue() == 0.0f, "a normal preset switches the Fuzz wah off again");
        AlmProcessor bmp; bmp.setPlayConfigDetails(2, 2, 48000, 512); bmp.prepareToPlay(48000, 512); bmp.applyPreset(10);
        ok(bmp.isEffectMode() && bmp.param(bmp.indexOf("bm_mix"))->getValue() > 0.5f && bmp.getProgramName(10) == "FX Big Muff wall", "preset FX Big Muff wall: Effect mode, Big Muff on");
        bmp.applyPreset(0); ok(bmp.param(bmp.indexOf("bm_mix"))->getValue() == 0.0f, "a normal preset switches the Big Muff off again");
        AlmProcessor f; f.setPlayConfigDetails(2, 2, 48000, 512); f.prepareToPlay(48000, 512); f.applyPreset(7);
        ok(f.isEffectMode() && f.param(f.indexOf("hm_mix"))->getValue() > 0.5f && f.eqModeParam->getValue() > 0.4f, "preset FX HM-2 chainsaw: Effect mode, HM-2 on, EQ Post");
        { AlmProcessor jp; jp.applyPreset(14); ok(jp.isEffectMode() && jp.getProgramName(14) == "FX Turbo RAT" && jp.param(jp.indexOf("rt_mix"))->getValue() > 0.5f, "preset FX JP Turbo RAT: Effect mode, Turbo RAT on");
          jp.applyPreset(16); ok(jp.isEffectMode() && jp.getProgramName(16) == "FX Wall" && jp.param(jp.indexOf("wl_mix"))->getValue() > 0.5f, "preset FX Wall: Effect mode, Wall on");
          jp.applyPreset(0); ok(jp.param(jp.indexOf("rt_mix"))->getValue() == 0.0f && jp.param(jp.indexOf("wl_mix"))->getValue() == 0.0f, "a normal preset switches Turbo RAT and Wall off again"); }
        f.applyPreset(0); ok(f.param(f.indexOf("hm_mix"))->getValue() == 0.0f && f.eqModeParam->getValue() == 0.0f, "a normal preset switches HM-2 and EQ off again");
    }
    // ---- hostile host: sample rates, blocks larger than prepared, stereo/mono switching, garbage state
    {
        bool fin = true, ceil1 = true; juce::MidiBuffer mbh;
        for (double rate : { 8000.0, 22050.0, 44100.0, 96000.0, 192000.0 })
            for (int prepared : { 1, 64, 480 })
                for (int blk : { 1, 17, 480, 4096, 20000 })
                {
                    AlmProcessor h; h.setPlayConfigDetails(2, 2, rate, prepared); h.prepareToPlay(rate, prepared);
                    juce::Random rr(5); juce::AudioBuffer<float> hb(2, blk);
                    for (int it = 0; it < 6; ++it)
                    {
                        h.applyPreset(it % 2 ? 3 : 20);          // loud synth preset <-> FX preset
                        for (int c = 0; c < 2; ++c) for (int s = 0; s < blk; ++s) hb.setSample(c, s, rr.nextFloat() * 2.0f - 1.0f);
                        h.processBlock(hb, mbh);
                        for (int c = 0; c < 2; ++c) for (int s = 0; s < blk; ++s) { float v = hb.getSample(c, s); fin &= std::isfinite(v); ceil1 &= std::fabs(v) <= 1.0f; }
                    }
                }
        ok(fin && ceil1, "5 sample rates x 3 prepared sizes x 5 block sizes (1..20000), presets switching: finite and within +-1");
        // garbage state must not crash and must leave a working plugin
        AlmProcessor g; g.setPlayConfigDetails(2, 2, 48000, 512); g.prepareToPlay(48000, 512);
        const char junk[] = "this is not a state"; g.setStateInformation(junk, (int) sizeof junk);
        g.setStateInformation(nullptr, 0);
        juce::MemoryBlock good; p.getStateInformation(good);
        juce::MemoryBlock cut(good.getData(), good.getSize() / 2); g.setStateInformation(cut.getData(), (int) cut.getSize());
        g.setStateInformation(good.getData(), (int) good.getSize());
        juce::AudioBuffer<float> gb(2, 512); gb.clear(); g.processBlock(gb, mb);
        ok(true, "garbage / empty / truncated state data: no crash");
        // state round trip keeps Effect mode, In and Dry/Wet
        AlmProcessor a1; a1.setPlayConfigDetails(2, 2, 48000, 512); a1.prepareToPlay(48000, 512); a1.applyPreset(3);
        a1.fxInParam->setValueNotifyingHost(a1.fxInParam->convertTo0to1(9.0f)); a1.fxWetParam->setValueNotifyingHost(0.35f);
        juce::MemoryBlock st; a1.getStateInformation(st);
        AlmProcessor a2; a2.setPlayConfigDetails(2, 2, 48000, 512); a2.prepareToPlay(48000, 512); a2.setStateInformation(st.getData(), (int) st.getSize());
        ok(a2.isEffectMode() && std::fabs(a2.fxInParam->convertFrom0to1(a2.fxInParam->getValue()) - 9.0f) < 0.11f && std::fabs(a2.fxWetParam->getValue() - 0.35f) < 1e-3f,
           "state save/load keeps Effect mode, In (9 dB) and Dry/Wet (0.35)");
        ok(a2.getTailLengthSeconds() > 0.0 && p.getTailLengthSeconds() >= 0.0, "Effect mode reports a tail");
        // a saved state from before the Pedals existed (no hm_* / eq_* entries) loads cleanly: pedals stay off
        {
            AlmProcessor o1; o1.setPlayConfigDetails(2, 2, 48000, 512); o1.prepareToPlay(48000, 512);
            auto old = o1.apvts.copyState();
            for (int i = old.getNumChildren() - 1; i >= 0; --i) { auto id = old.getChild(i).getProperty("id").toString(); if (id.startsWith("hm_") || id.startsWith("eq_")) old.removeChild(i, nullptr); }
            AlmProcessor o2; o2.setPlayConfigDetails(2, 2, 48000, 512); o2.prepareToPlay(48000, 512);
            o2.apvts.replaceState(old);
            juce::AudioBuffer<float> ob(2, 512); bool fin2 = true; for (int i = 0; i < 20; ++i) { ob.clear(); o2.processBlock(ob, mb); for (int s2 = 0; s2 < 512; ++s2) fin2 &= std::isfinite(ob.getSample(0, s2)); }
            ok(fin2 && o2.param(o2.indexOf("hm_mix"))->getValue() == 0.0f && o2.eqModeParam->getValue() == 0.0f, "old saved state without pedal entries: loads, HM-2 and EQ stay off");
        }
        // Synth -> Effect with a loud synth tail: the effect must not carry the old synth sound (silent input -> silent output)
        AlmProcessor sw; sw.setPlayConfigDetails(2, 2, 48000, 512); sw.prepareToPlay(48000, 512); sw.applyPreset(20); sw.modeParam->setValueNotifyingHost(0.0f);
        juce::AudioBuffer<float> sb(2, 512); for (int i = 0; i < 100; ++i) { sb.clear(); sw.processBlock(sb, mb); }
        sw.applyPreset(10); double after = 0; for (int i = 0; i < 20; ++i) { sb.clear(); sw.processBlock(sb, mb); for (int s = 0; s < 512; ++s) after = std::max(after, (double) std::fabs(sb.getSample(0, s))); }
        ok(after < 1e-6, "Synth -> Effect switch with no input: silence at once (peak " + juce::String(after, 8) + ")");
    }
    // ---- editor builds and draws (offscreen)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
        ok(ed != nullptr && ed->getWidth() == 1160, "editor created 1160x" + juce::String(ed ? ed->getHeight() : 0));
        auto* e = dynamic_cast<AlmEditor*>(ed.get());
        p.applyPreset(3);                                    // show the editor in Effect mode (dimmed synth-only controls)
        e->syncMode();
        for (int tab = 0; tab < 5; ++tab)
        {
            e->showTab(tab);
            auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
            juce::File f(juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("alm_editor_" + juce::String(tab) + ".png"));
            juce::PNGImageFormat png; juce::FileOutputStream fo(f); fo.setPosition(0); fo.truncate(); png.writeImageToStream(img, fo);
        }
        std::printf("snapshots saved in the temp folder (alm_editor_0..4.png)\n");
    }
    std::printf("%s (%d failures)\n", fails ? "SOME FAILED" : "ALL PASSED", fails);
    return fails ? 1 : 0;
}
