#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <cstring>

namespace
{
#define ALM_X(id, lo, hi, df, lg) #id,
const char* const kIds[] = { ALM_PARAMS(ALM_X) };
#undef ALM_X
#define ALM_X(id, lo, hi, df, lg) (float) lo,
const float kLo[] = { ALM_PARAMS(ALM_X) };
#undef ALM_X
#define ALM_X(id, lo, hi, df, lg) (float) hi,
const float kHi[] = { ALM_PARAMS(ALM_X) };
#undef ALM_X
#define ALM_X(id, lo, hi, df, lg) (float) df,
const float kDef[] = { ALM_PARAMS(ALM_X) };
#undef ALM_X
#define ALM_X(id, lo, hi, df, lg) lg != 0,
const bool kLog[] = { ALM_PARAMS(ALM_X) };
#undef ALM_X
#define ALM_X(id, name, tab, card, tip) name,
const char* const kNames[] = { ALM_META(ALM_X) };
#undef ALM_X
#define ALM_X(id, name, tab, card, tip) tab,
const char* const kTabs[] = { ALM_META(ALM_X) };
#undef ALM_X
#define ALM_X(id, name, tab, card, tip) card,
const char* const kCards[] = { ALM_META(ALM_X) };
#undef ALM_X
#define ALM_X(id, name, tab, card, tip) tip,
const char* const kTips[] = { ALM_META(ALM_X) };
#undef ALM_X

const char* unitFor(const juce::String& id)
{
    static const char* hz[] = { "sub_freq", "fm_freq", "fm_mod", "gen_freq", "gen_clock", "scr_cut", "scr_pitch",
                                "hsh_tone", "hsh_crate", "clk_rate", "hsh_rate" };
    for (auto* h : hz) if (id == h) return " Hz";
    if (id == "clk_attack" || id == "clk_release") return " s";
    if (id == "noise_slope") return " dB";
    return "";
}

juce::String fmt(float v)
{
    const float a = std::fabs(v);
    return a >= 100.0f ? juce::String(v, 0) : (a >= 10.0f ? juce::String(v, 1) : juce::String(v, 3));
}

// ---- randomizer rules (same ranges as the Python randomizer)
struct Rule { const char* id; int group; float lo, hi; bool log; bool zero50; };
const Rule kRules[] = {
    // Voice
    { "sub_freq", 1, 20, 80, 0, 0 }, { "fm_freq", 1, 100, 2000, 0, 0 }, { "fm_mod", 1, 20, 1200, 0, 0 },
    { "noise_mix", 1, .1f, .8f, 0, 0 }, { "feedback", 1, .1f, .7f, 0, 0 }, { "filter_cut", 1, .01f, .35f, 0, 0 },
    { "texture_wave", 1, .05f, 1.2f, 0, 0 }, { "cavity_size", 1, 0, 1, 0, 0 }, { "asymmetry", 1, 0, 1, 0, 0 },
    { "creep", 1, 0, 1, 0, 0 }, { "friction", 1, 0, 1, 0, 0 }, { "tension", 1, 0, 1, 0, 0 }, { "elasticity", 1, 0, 1, 0, 0 },
    // Chaos
    { "gen_level", 2, 0, .7f, 0, 0 }, { "gen_freq", 2, 30, 1500, 1, 0 }, { "gen_clock", 2, 5, 600, 1, 0 },
    { "gen_inst", 2, -.6f, .9f, 0, 0 }, { "gen_fb", 2, 0, .8f, 0, 0 }, { "clk_rate", 2, .2f, 8, 1, 0 },
    { "clk_random", 2, 0, 1, 0, 0 }, { "clk_attack", 2, .01f, 1, 1, 0 }, { "clk_release", 2, .1f, 3, 1, 0 },
    { "clk_env", 2, .1f, .7f, 0, 1 }, { "clk_cut", 2, 0, .8f, 0, 0 }, { "scr_mix", 2, 0, 1, 0, 0 },
    { "scr_fb", 2, 0, .95f, 0, 0 }, { "scr_cut", 2, 300, 8000, 1, 0 }, { "scr_pitch", 2, 60, 900, 1, 0 },
    { "tape_wobble", 2, 0, .5f, 0, 0 }, { "tape_sat", 2, 0, .8f, 0, 0 }, { "tape_hiss", 2, 0, .5f, 0, 0 },
    { "rm_mix", 2, .2f, .8f, 0, 1 }, { "rm_freq", 2, 30, 3000, 1, 0 }, { "rm_shape", 2, 0, 1, 0, 0 },
    // Harsh (hsh_mix and hsh_gate are never touched)
    { "hsh_gain", 3, .3f, 1, 0, 0 }, { "hsh_clip", 3, .3f, 1, 0, 0 }, { "hsh_fold", 3, 0, .7f, 0, 0 },
    { "hsh_fb", 3, 0, .8f, 0, 0 }, { "hsh_tone", 3, 120, 4000, 1, 0 }, { "hsh_crush", 3, 0, .5f, 0, 1 },
    { "hsh_loud", 3, .3f, 1, 0, 0 }, { "hsh_bite", 3, .2f, .9f, 0, 0 }, { "hsh_rate", 3, .5f, 15, 1, 0 },
    { "hsh_duty", 3, .3f, .9f, 0, 0 }, { "hsh_split", 3, .2f, .9f, 0, 1 }, { "hsh_bass", 3, .2f, .9f, 0, 1 },
    { "hsh_lofi", 3, .2f, .9f, 0, 1 }, { "hsh_crumb", 3, .2f, .8f, 0, 1 }, { "hsh_crate", 3, 20, 1500, 1, 0 },
    // Contact metal: only "Randomize ALL"
    { "metal_level", 4, .2f, .7f, 0, 1 }, { "metal_size", 4, 0, 1, 0, 0 }, { "metal_damp", 4, 0, 1, 0, 0 },
    { "metal_scrape", 4, 0, 1, 0, 0 }, { "metal_hit", 4, 0, 1, 0, 0 },
};

bool mutateSkips(const char* id)
{
    static const char* skip[] = { "hsh_mix", "hsh_gate", "in_level", "tension", "stress", "fatigue", "mood", "elasticity" };
    for (auto* s : skip) if (std::strcmp(id, s) == 0) return true;
    static const char* pedalPrefixes[] = { "hm_", "eq_", "bm_", "fw_", "rt_", "wl_", "ana_", "ct_" };   // pedals: never nudged by Mutate (add "bm_" etc. for a new pedal)
    for (auto* pre : pedalPrefixes) if (std::strncmp(id, pre, std::strlen(pre)) == 0) return true;
    return false;
}
} // namespace

const char* AlmProcessor::paramId(int i)   { return kIds[i]; }
const char* AlmProcessor::paramName(int i) { return kNames[i]; }
const char* AlmProcessor::paramTab(int i)  { return kTabs[i]; }
const char* AlmProcessor::paramCard(int i) { return kCards[i]; }
const char* AlmProcessor::paramTip(int i)  { return kTips[i]; }

int AlmProcessor::indexOf(const char* id) const
{
    for (int i = 0; i < kN; ++i) if (std::strcmp(kIds[i], id) == 0) return i;
    return -1;
}

juce::AudioProcessorValueTreeState::ParameterLayout AlmProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < kN; ++i)
    {
        const float lo = kLo[i], hi = kHi[i];
        juce::NormalisableRange<float> range(lo, hi);
        if (kLog[i])
            range = juce::NormalisableRange<float>(
                lo, hi,
                [](float a, float b, float x) { return a * std::pow(b / a, x); },
                [](float a, float b, float v) { return std::log(juce::jlimit(a, b, v) / a) / std::log(b / a); },
                [](float a, float b, float v) { return juce::jlimit(a, b, v); });
        const juce::String id(kIds[i]);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { id, 1 }, kNames[i], range, kDef[i],
            juce::AudioParameterFloatAttributes()
                .withLabel(unitFor(id))
                .withStringFromValueFunction([](float v, int) { return fmt(v); })));
    }
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "master", 1 }, "Master", juce::NormalisableRange<float>(0.0f, 1.0f), 0.8f));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "noise_mode", 1 }, "Noise Colour",
        juce::StringArray { "brown", "pink", "white", "blue", "violet", "grey" }, 0));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { "oversample", 1 }, "2x Oversampling", true));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "mode", 1 }, "Mode", juce::StringArray { "Synth", "Effect" }, 1));   // loads as an effect
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "fx_in", 1 }, "Effect Input Gain", juce::NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel(" dB")));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "fx_wet", 1 }, "Effect Dry/Wet", juce::NormalisableRange<float>(0.0f, 1.0f), 1.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "out_gain", 1 }, "Output Gain", juce::NormalisableRange<float>(0.0f, 24.0f, 0.1f), 6.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "eq_mode", 1 }, "EQ", juce::StringArray { "Off", "Pre", "Post" }, 0));
    return layout;
}

AlmProcessor::AlmProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "ALM", createLayout())
{
    for (auto& v : scope) v.store(0.0f);          // std::atomic is not zero-initialised before C++20: the views must never read garbage
    for (auto& v : fftRing) v.store(0.0f);
    for (int i = 0; i < kN; ++i)
    {
        params[(size_t) i] = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(kIds[i]));
        raw[(size_t) i] = apvts.getRawParameterValue(kIds[i]);
        locked[(size_t) i].store(false);
    }
    masterParam = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter("master"));
    noiseParam = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter("noise_mode"));
    oversampleParam = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter("oversample"));
    rawMaster = apvts.getRawParameterValue("master");
    rawNoise = apvts.getRawParameterValue("noise_mode");
    rawOs = apvts.getRawParameterValue("oversample");
    modeParam = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter("mode"));
    fxInParam = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter("fx_in"));
    fxWetParam = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter("fx_wet"));
    rawMode = apvts.getRawParameterValue("mode");
    rawFxIn = apvts.getRawParameterValue("fx_in");
    rawFxWet = apvts.getRawParameterValue("fx_wet");
    outGainParam = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter("out_gain"));
    rawOut = apvts.getRawParameterValue("out_gain");
    eqModeParam = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter("eq_mode"));
    rawEq = apvts.getRawParameterValue("eq_mode");
    setLatencySamples(alm::LATENCY);                    // fixed, so the host can compensate in Effect mode
    for (auto& s : scope) s.store(0.0f);
    rnd.setSeedRandomly();
}

AlmProcessor::~AlmProcessor() { stopTimer(); }

bool AlmProcessor::isBusesLayoutSupported(const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    const auto in = l.getMainInputChannelSet();
    return in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void AlmProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    const int cap = juce::jmax(512, samplesPerBlock);
    monoIn.assign((size_t) cap, 0.0f);
    monoOut.assign((size_t) cap, 0.0f);
    monoIn2.assign((size_t) cap, 0.0f);
    monoOut2.assign((size_t) cap, 0.0f);
    const auto seed = (uint64_t) juce::Time::currentTimeMillis();
    engine.prepare(sampleRate, seed);
    engine2.prepare(sampleRate, seed);                  // same seed: left and right behave identically (stereo image kept)
    prepared = true;
}

void AlmProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nOut = getTotalNumOutputChannels();
    const int nIn = getTotalNumInputChannels();
    if (nOut == 0 || n == 0) return;
    if (!prepared) { buffer.clear(); return; }

    // parameters -> engines (plain loads, no locks)
    {
        int i = 0;
#define ALM_X(id, lo, hi, df, lg) engine.p.id = (double) raw[(size_t) i++]->load();
        ALM_PARAMS(ALM_X)
#undef ALM_X
        engine.p.master = (double) rawMaster->load();
        engine.p.noise_mode = (int) rawNoise->load();
        engine.p.oversample = rawOs->load() > 0.5f;
        engine.p.mode = rawMode->load() > 0.5f ? 1 : 0;
        engine.p.fx_in = std::pow(10.0, (double) rawFxIn->load() / 20.0);
        engine.p.fx_wet = (double) rawFxWet->load();
        engine.p.out_db = (double) rawOut->load();
        engine.p.eq_mode = (int) (rawEq->load() + 0.5f);
        engine2.p = engine.p;
    }
    const bool fx = engine.p.mode == 1;
    const bool twoCh = fx && nIn >= 2;                    // Effect mode keeps the stereo image: left and right run separately
    // Switching Synth <-> Effect (or mono -> stereo input) starts from clean states, so no old synth tail or stale
    // feedback from the second engine leaks into the effect.
    if (fx != wasFx) { engine.requestReset(); engine2.requestReset(); wasFx = fx; wasTwo = false; }
    if (twoCh && !wasTwo) engine2.requestReset();
    wasTwo = twoCh;

    const int cap = (int) monoIn.size();
    float inPk = 0.0f, outPk = 0.0f;
    double sqOut = 0.0, sqIn = 0.0;
    int pos = scopePos.load(std::memory_order_relaxed), fpos = fftPos.load(std::memory_order_relaxed);
    for (int start = 0; start < n; start += cap)
    {
        const int m = juce::jmin(cap, n - start);
        if (fx)
        {
            if (nIn > 0)
            {
                const float* l = buffer.getReadPointer(0);
                const float* r = buffer.getReadPointer(nIn >= 2 ? 1 : 0);
                for (int i = 0; i < m; ++i)
                {
                    monoIn[(size_t) i] = std::isfinite(l[start + i]) ? l[start + i] : 0.0f;
                    monoIn2[(size_t) i] = std::isfinite(r[start + i]) ? r[start + i] : 0.0f;
                    inPk = juce::jmax(inPk, std::fabs(monoIn[(size_t) i]), std::fabs(monoIn2[(size_t) i]));
                }
            }
            engine.process(nIn > 0 ? monoIn.data() : nullptr, monoOut.data(), m);
            if (twoCh) engine2.process(monoIn2.data(), monoOut2.data(), m);
        }
        else
        {
            const bool haveIn = nIn > 0;
            if (haveIn)
            {
                const float inv = 1.0f / (float) nIn;
                for (int i = 0; i < m; ++i)
                {
                    float s = 0.0f;
                    for (int c = 0; c < nIn; ++c) s += buffer.getReadPointer(c)[start + i];
                    s *= inv;
                    monoIn[(size_t) i] = std::isfinite(s) ? s : 0.0f;
                    inPk = juce::jmax(inPk, std::fabs(monoIn[(size_t) i]));
                }
            }
            engine.process(haveIn ? monoIn.data() : nullptr, monoOut.data(), m);
        }
        for (int i = 0; i < m; ++i)
        {
            auto sane = [](float v) { return std::isfinite(v) ? juce::jlimit(-1.0f, 1.0f, v) : 0.0f; };   // hard ceiling
            const float a = sane(monoOut[(size_t) i]);
            const float b = twoCh ? sane(monoOut2[(size_t) i]) : a;
            outPk = juce::jmax(outPk, std::fabs(a), std::fabs(b));
            sqOut += 0.5 * ((double) a * a + (double) b * b);
            if (nIn > 0) sqIn += (double) monoIn[(size_t) i] * monoIn[(size_t) i];
            fftRing[(size_t) fpos].store(a, std::memory_order_relaxed); fpos = (fpos + 1) % kFftRing;
            for (int c = 0; c < nOut; ++c)
                buffer.getWritePointer(c)[start + i] = (nOut == 1 && twoCh) ? 0.5f * (a + b) : (c == 1 ? b : a);
            if ((i & 7) == 0) { scope[(size_t) pos].store(a, std::memory_order_relaxed); pos = (pos + 1) % kScope; }
        }
    }
    scopePos.store(pos, std::memory_order_relaxed);
    fftPos.store(fpos, std::memory_order_relaxed);
    if (n > 0) { rmsOut.store((float) std::sqrt(sqOut / n), std::memory_order_relaxed); rmsIn.store((float) std::sqrt(sqIn / n), std::memory_order_relaxed); }
    peakOut.store(outPk, std::memory_order_relaxed); peakIn.store(inPk, std::memory_order_relaxed);
    if (outPk >= 0.999f) clipCount.fetch_add(1, std::memory_order_relaxed);
    lastMeterOut = juce::jmax(outPk, lastMeterOut * 0.9f);
    meterOut.store(lastMeterOut, std::memory_order_relaxed);
    meterIn.store(inPk, std::memory_order_relaxed);
}

// ------------------------------------------------------------------ state
void AlmProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    juce::String locks;
    for (int i = 0; i < kN; ++i) locks << (locked[(size_t) i].load() ? '1' : '0');
    state.setProperty("locks", locks, nullptr);
    state.setProperty("program", currentProgram, nullptr);
    state.setProperty("mutate", (double) mutateAmount.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, dest);
}

void AlmProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType()))
        {
            auto vt = juce::ValueTree::fromXml(*xml);
            const juce::String locks = vt.getProperty("locks", "").toString();
            for (int i = 0; i < kN; ++i)
                locked[(size_t) i].store(i < locks.length() && locks[i] == '1');
            currentProgram = juce::jlimit(0, alm::kNumFactoryPresets - 1, (int) vt.getProperty("program", 0));
            mutateAmount.store(juce::jlimit(0.0f, 0.5f, (float) (double) vt.getProperty("mutate", 0.08)));
            apvts.replaceState(vt);
        }
}

// ------------------------------------------------------------------ presets
const juce::String AlmProcessor::getProgramName(int index)
{
    return juce::isPositiveAndBelow(index, alm::kNumFactoryPresets) ? juce::String(alm::kFactoryPresets[index].name) : juce::String();
}

void AlmProcessor::setNorm(int i, float norm)
{
    if (auto* p = params[(size_t) i])
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
        p->endChangeGesture();
    }
}

void AlmProcessor::applyPreset(int index)
{
    if (!juce::isPositiveAndBelow(index, alm::kNumFactoryPresets)) return;
    const auto& pr = alm::kFactoryPresets[index];
    for (int i = 0; i < kN; ++i)
        if (!locked[(size_t) i].load())
            if (auto* p = params[(size_t) i]) p->setValueNotifyingHost(p->convertTo0to1((float) pr.v[(size_t) i]));
    if (noiseParam) noiseParam->setValueNotifyingHost(noiseParam->convertTo0to1((float) pr.noise));
    if (modeParam) modeParam->setValueNotifyingHost(modeParam->convertTo0to1((float) pr.mode));
    if (fxInParam) fxInParam->setValueNotifyingHost(fxInParam->convertTo0to1((float) pr.fxIn));
    if (fxWetParam) fxWetParam->setValueNotifyingHost(fxWetParam->convertTo0to1((float) pr.fxWet));
    if (outGainParam) outGainParam->setValueNotifyingHost(outGainParam->convertTo0to1((float) pr.outGain));
    if (eqModeParam) eqModeParam->setValueNotifyingHost(eqModeParam->convertTo0to1((float) pr.eqMode));
    currentProgram = index;
}

void AlmProcessor::setCurrentProgram(int index) { applyPreset(index); }

// ------------------------------------------------------------------ actions
float AlmProcessor::gauss()
{
    const float u1 = juce::jmax(1.0e-7f, rnd.nextFloat()), u2 = rnd.nextFloat();
    return std::sqrt(-2.0f * std::log(u1)) * std::cos(juce::MathConstants<float>::twoPi * u2);
}

void AlmProcessor::randomize(Group g)
{
    for (const auto& r : kRules)
    {
        const bool inGroup = (g == All) ? true : (r.group == (int) g);
        if (!inGroup) continue;
        const int i = indexOf(r.id);
        if (i < 0 || locked[(size_t) i].load()) continue;
        float v;
        if (r.zero50 && rnd.nextBool()) v = 0.0f;
        else if (r.log) v = r.lo * std::pow(r.hi / r.lo, rnd.nextFloat());
        else v = r.lo + (r.hi - r.lo) * rnd.nextFloat();
        v = juce::jlimit(kLo[i], kHi[i], v);
        setNorm(i, params[(size_t) i]->convertTo0to1(v));
    }
}

void AlmProcessor::mutate()
{
    const float amt = mutateAmount.load();
    for (int i = 0; i < kN; ++i)
    {
        if (mutateSkips(kIds[i]) || locked[(size_t) i].load()) continue;
        const float cur = params[(size_t) i]->getValue();
        setNorm(i, cur + gauss() * amt);
    }
}

void AlmProcessor::addFatigue()
{
    const int i = indexOf("fatigue");
    if (i < 0 || locked[(size_t) i].load()) return;
    const float cur = params[(size_t) i]->convertFrom0to1(params[(size_t) i]->getValue());
    setNorm(i, params[(size_t) i]->convertTo0to1(juce::jmin(1.0f, cur + 0.05f + 0.10f * rnd.nextFloat())));
}

void AlmProcessor::panic()
{
    for (const char* id : { "hsh_mix", "hsh_gate", "in_level", "hm_mix", "bm_mix", "fw_mix", "rt_mix", "wl_mix", "ana_amt", "ct_mix" })
        if (const int i = indexOf(id); i >= 0) setNorm(i, 0.0f);
    engine.requestReset();                    // clears every filter / feedback state at the next block
    engine2.requestReset();
    setAutorandom(false);
}

void AlmProcessor::setAutorandom(bool on)
{
    autoOn.store(on);
    if (on)
    {
        nextAutoTime = juce::Time::getMillisecondCounterHiRes() / 1000.0 + 60.0 + 180.0 * rnd.nextDouble();
        startTimer(1000);
    }
    else stopTimer();
}

void AlmProcessor::timerCallback()
{
    if (!autoOn.load()) return;
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
    if (now >= nextAutoTime)
    {
        randomize(All);
        nextAutoTime = now + 60.0 + 180.0 * rnd.nextDouble();
    }
}

juce::AudioProcessorEditor* AlmProcessor::createEditor() { return new AlmEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AlmProcessor(); }
