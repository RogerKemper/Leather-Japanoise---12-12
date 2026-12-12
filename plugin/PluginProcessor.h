#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "alm_engine.hpp"
#include "alm_meta.hpp"
#include "alm_presets.hpp"

// Leather Sound Module: plugin wrapper around the dependency-free engine (src/alm_engine.hpp).
// Audio in (optional) = contact mic / line, mono out copied to every output channel.
// The host owns the audio devices: there is no device selection in the plugin.
class AlmProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
#define ALM_COUNT(id, lo, hi, df, lg) +1
    static constexpr int kN = 0 ALM_PARAMS(ALM_COUNT);  // number of engine parameters (see ALM_PARAMS)
#undef ALM_COUNT
    enum Group { All = 0, Voice, Chaos, Harsh };

    AlmProcessor();
    ~AlmProcessor() override;

    // ---- AudioProcessor
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Leather Sound Module"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return isEffectMode() ? 1.0 : 0.0; }   // Effect mode: harsh/feedback tail
    int getNumPrograms() override { return alm::kNumFactoryPresets; }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // ---- actions (message thread)
    void randomize(Group g);
    void mutate();
    void addFatigue();
    void panic();
    void setAutorandom(bool on);
    bool autorandom() const { return autoOn.load(); }
    void applyPreset(int index);
    bool isLocked(int i) const { return locked[(size_t) i].load(); }
    void setLocked(int i, bool v) { locked[(size_t) i].store(v); }
    std::atomic<float> mutateAmount { 0.08f };

    // ---- parameter access
    juce::AudioProcessorValueTreeState apvts;
    static const char* paramId(int i);
    static const char* paramName(int i);
    static const char* paramTab(int i);
    static const char* paramCard(int i);
    static const char* paramTip(int i);
    juce::RangedAudioParameter* param(int i) const { return params[(size_t) i]; }
    juce::RangedAudioParameter* masterParam = nullptr;
    juce::RangedAudioParameter* noiseParam = nullptr;
    juce::RangedAudioParameter* oversampleParam = nullptr;
    juce::RangedAudioParameter* modeParam = nullptr;      // Synth / Effect
    juce::RangedAudioParameter* fxInParam = nullptr;      // effect input gain (dB)
    juce::RangedAudioParameter* fxWetParam = nullptr;     // effect dry/wet
    juce::RangedAudioParameter* outGainParam = nullptr;   // output gain (dB)
    juce::RangedAudioParameter* eqModeParam = nullptr;    // 10-band EQ: Off / Pre / Post
    bool isEffectMode() const { return rawMode != nullptr && rawMode->load() > 0.5f; }
    int indexOf(const char* id) const;

    // ---- views for the editor (audio thread writes, GUI reads)
    static constexpr int kScope = 1024;
    std::array<std::atomic<float>, kScope> scope;
    std::atomic<int> scopePos { 0 };
    std::atomic<float> meterOut { 0.0f }, meterIn { 0.0f };
    // book ch. 7 / 21: meters with RMS and peak, a clip counter, and a ring of recent output samples for the FFT view (GUI thread does the FFT)
    static constexpr int kFftRing = 8192;
    std::array<std::atomic<float>, kFftRing> fftRing;
    std::atomic<int> fftPos { 0 };
    std::atomic<float> rmsOut { 0.0f }, rmsIn { 0.0f }, peakOut { 0.0f }, peakIn { 0.0f };
    std::atomic<int> clipCount { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void setNorm(int i, float norm);
    float gauss();

    std::array<juce::RangedAudioParameter*, kN> params {};
    std::array<std::atomic<float>*, kN> raw {};
    std::atomic<float>* rawMaster = nullptr;
    std::atomic<float>* rawNoise = nullptr;
    std::atomic<float>* rawOs = nullptr;
    std::atomic<float>* rawMode = nullptr;
    std::atomic<float>* rawFxIn = nullptr;
    std::atomic<float>* rawFxWet = nullptr;
    std::atomic<float>* rawEq = nullptr;
    std::atomic<float>* rawOut = nullptr;
    std::array<std::atomic<bool>, kN> locked;
    std::atomic<bool> autoOn { false };
    double nextAutoTime = 0.0;
    int currentProgram = 0;
    juce::Random rnd;

    alm::Engine engine, engine2;                        // engine2 = right channel in Effect mode
    std::vector<float> monoIn, monoOut, monoIn2, monoOut2;
    bool prepared = false;
    bool wasFx = false, wasTwo = false;                 // audio thread only
    float lastMeterOut = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AlmProcessor)
};
