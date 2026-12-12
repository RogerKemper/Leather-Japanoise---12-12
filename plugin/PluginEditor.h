#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <vector>
#include "PluginProcessor.h"

// One parameter row: name, slider (bound to the parameter), lock toggle.
class ParamRow : public juce::Component
{
public:
    ParamRow(AlmProcessor& p, int index);
    void resized() override;
    void setDimmed(bool d) { setAlpha(d ? 0.35f : 1.0f); }
    int index;
private:
    AlmProcessor& proc;
    juce::Label label;
    juce::Slider slider;
    juce::ToggleButton lock;
    std::unique_ptr<juce::SliderParameterAttachment> attach;
};

class CardPanel : public juce::Component, private juce::Timer
{
public:
    CardPanel(AlmProcessor& p, const juce::String& title, const std::vector<int>& indices);
    ~CardPanel() override { stopTimer(); }
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    int heightNeeded() const;
    void setEffectMode(bool fx);
private:
    void timerCallback() override;
    juce::Rectangle<float> ledBounds() const { return { (float) getWidth() - 30.0f, 7.0f, 12.0f, 12.0f }; }
    AlmProcessor& proc;
    juce::String title;
    juce::OwnedArray<ParamRow> rows;
    int onIndex = -1;                 // the Amount parameter of a pedal card (its LED shows / toggles it)
    bool ledOn = false;
    float lastOn = 1.0f;
};

class TabPage : public juce::Component
{
public:
    TabPage(AlmProcessor& p, const juce::String& tab);
    void resized() override;
    int heightFor(int width) const;
    void setEffectMode(bool fx);
private:
    juce::OwnedArray<CardPanel> cards;
};

// Waveform view (min/max per pixel column, like the book's histogram viewer) with a graticule.
class ScopeView : public juce::Component, private juce::Timer
{
public:
    explicit ScopeView(AlmProcessor& p) : proc(p) { startTimerHz(30); }
    ~ScopeView() override { stopTimer(); }
    void paint(juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    AlmProcessor& proc;
};

// Spectrum analyzer (book ch. 21): Hann-windowed 2048-point FFT done on the GUI thread from a ring written by the audio
// thread, log frequency axis, dB graticule with labels, fast-attack / slow-release smoothing and a peak-hold line.
class SpectrumView : public juce::Component, private juce::Timer
{
public:
    explicit SpectrumView(AlmProcessor& p);
    ~SpectrumView() override { stopTimer(); }
    void paint(juce::Graphics&) override;
private:
    void timerCallback() override;
    static constexpr int N = 2048;
    AlmProcessor& proc;
    std::vector<float> win, re, im, shown, hold;
    std::vector<int> holdAge;
    double sr = 48000.0;
    void fft();
};

// Level meter pair (output / input): RMS bar and peak marker with hold on a calibrated dB scale (-60..0), clip lamp.
class LevelMeters : public juce::Component, private juce::Timer
{
public:
    explicit LevelMeters(AlmProcessor& p) : proc(p) { startTimerHz(30); }
    ~LevelMeters() override { stopTimer(); }
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override { clipShown = false; seenClip = proc.clipCount.load(); }
private:
    void timerCallback() override;
    AlmProcessor& proc;
    float rms[2] { 0, 0 }, pk[2] { 0, 0 }, hold[2] { 0, 0 };   // dB
    int holdAge[2] { 0, 0 };
    bool clipShown = false;
    int seenClip = 0;
};

class AlmEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AlmEditor(AlmProcessor&);
    ~AlmEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void showTab(int);
    void syncMode();                      // dims synth-only controls in Effect mode (also called by the timer)
private:
    void timerCallback() override;

    AlmProcessor& proc;
    juce::LookAndFeel_V4 laf;
    juce::TooltipWindow tooltips { this, 600 };

    juce::Label title;
    juce::ComboBox presetBox, noiseBox, modeBox, eqBox;
    juce::Label presetLbl, noiseLbl, masterLbl, mutLbl, modeLbl, inLbl, wetLbl, eqLbl, outLbl;
    juce::Slider master, mutateAmt, fxIn, fxWet, outGain;
    std::unique_ptr<juce::SliderParameterAttachment> fxInAtt, fxWetAtt, outAtt;
    std::unique_ptr<juce::ComboBoxParameterAttachment> modeAtt, eqAtt;
    bool shownFx = false;
    juce::ToggleButton osToggle { "2x oversampling" };
    std::unique_ptr<juce::SliderParameterAttachment> masterAtt;
    std::unique_ptr<juce::ComboBoxParameterAttachment> noiseAtt;
    std::unique_ptr<juce::ButtonParameterAttachment> osAtt;

    juce::OwnedArray<juce::TextButton> tabButtons;
    juce::OwnedArray<TabPage> pages;
    juce::Viewport viewport;
    int currentTab = 0;

    juce::TextButton bAll { "Randomize ALL" }, bVoice { "Voice" }, bChaos { "Chaos" }, bHarsh { "Harsh" },
        bMutate { "Mutate" }, bFatigue { "+ Fatigue" }, bPanic { "PANIC" };
    juce::ToggleButton bAuto { "Autorandom" };
    ScopeView scopeView;
    SpectrumView spectrumView;
    LevelMeters levelMeters;
    int lastProgram = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AlmEditor)
};
