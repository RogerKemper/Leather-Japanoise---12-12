#include "PluginEditor.h"
#include <cstring>
#include <algorithm>

namespace
{
const juce::Colour kBg(0xff141418), kPanel(0xff1d1d24), kLine(0xff33333d), kText(0xffe6e6ec), kMuted(0xff8c8c99),
    kAccent(0xffd9822b), kRed(0xffc0392b);
bool isSynthOnly(const char* id)        // controls that only shape the built-in sound sources (dimmed in Effect mode)
{
    static const char* ids[] = { "sub_freq", "fm_freq", "fm_mod", "noise_mix", "noise_slope", "friction", "elasticity",
                                 "gen_level", "gen_freq", "gen_clock", "gen_inst", "gen_fb", "metal_level", "metal_size",
                                 "metal_damp", "metal_scrape", "metal_hit", "in_level" };
    for (auto* s : ids) if (std::strcmp(s, id) == 0) return true;
    return false;
}
constexpr int kRowH = 26;
constexpr int kCardHead = 26;
const char* const kTabNames[] = { "Voice", "Chaos", "Harsh", "Sources", "Pedals" };
}

// ------------------------------------------------------------------ rows / cards / pages
ParamRow::ParamRow(AlmProcessor& p, int i) : index(i), proc(p)
{
    label.setText(AlmProcessor::paramName(i), juce::dontSendNotification);
    label.setColour(juce::Label::textColourId, kText);
    label.setFont(juce::FontOptions(13.0f));
    label.setTooltip(AlmProcessor::paramTip(i));
    addAndMakeVisible(label);

    slider.setSliderStyle(juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 78, 20);
    slider.setColour(juce::Slider::trackColourId, kAccent);
    slider.setColour(juce::Slider::thumbColourId, kText);
    slider.setColour(juce::Slider::backgroundColourId, kLine);
    slider.setColour(juce::Slider::textBoxTextColourId, kText);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setTooltip(AlmProcessor::paramTip(i));
    addAndMakeVisible(slider);
    attach = std::make_unique<juce::SliderParameterAttachment>(*proc.param(i), slider, nullptr);

    lock.setButtonText("L");
    lock.setTooltip("Lock: Randomize, Mutate and presets leave this control alone.");
    lock.setToggleState(proc.isLocked(i), juce::dontSendNotification);
    lock.onClick = [this] { proc.setLocked(index, lock.getToggleState()); };
    addAndMakeVisible(lock);
}

void ParamRow::resized()
{
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(112));
    lock.setBounds(r.removeFromRight(34));
    slider.setBounds(r);
}

CardPanel::CardPanel(AlmProcessor& p, const juce::String& t, const std::vector<int>& idx) : proc(p), title(t)
{
    static const char* ledIds[] = { "hsh_mix", "hm_mix", "bm_mix", "fw_mix", "rt_mix", "wl_mix", "ct_mix", "ana_amt" };
    for (int i : idx)
    {
        rows.add(new ParamRow(p, i)); addAndMakeVisible(rows.getLast());
        for (auto* id : ledIds) if (std::strcmp(id, AlmProcessor::paramId(i)) == 0) onIndex = i;
    }
    if (onIndex >= 0) { ledOn = proc.param(onIndex)->getValue() > 0.001f; startTimerHz(10); }
}
void CardPanel::timerCallback()
{
    const bool on = proc.param(onIndex)->getValue() > 0.001f;
    if (on != ledOn) { ledOn = on; repaint(); }
}
void CardPanel::mouseDown(const juce::MouseEvent& e)
{
    if (onIndex < 0 || ! ledBounds().expanded(6.0f).contains(e.position)) return;
    auto* prm = proc.param(onIndex);
    const float v = prm->getValue();
    if (v > 0.001f) lastOn = v;
    prm->beginChangeGesture();
    prm->setValueNotifyingHost(v > 0.001f ? 0.0f : (lastOn > 0.001f ? lastOn : 1.0f));
    prm->endChangeGesture();
    timerCallback();
}
void CardPanel::setEffectMode(bool fx) { for (auto* r : rows) r->setDimmed(fx && isSynthOnly(AlmProcessor::paramId(r->index))); }
int CardPanel::heightNeeded() const { return kCardHead + rows.size() * kRowH + 10; }
void CardPanel::paint(juce::Graphics& g)
{
    g.setColour(kPanel);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    g.setColour(onIndex >= 0 && ledOn ? kAccent.withAlpha(0.7f) : kLine);
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 6.0f, 1.0f);
    g.setColour(kAccent);
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    g.drawText(title, 12, 4, getWidth() - 48, 20, juce::Justification::centredLeft);
    g.setColour(kLine);
    g.drawHorizontalLine(kCardHead - 2, 10.0f, (float) getWidth() - 10.0f);
    if (onIndex >= 0)                                      // pedal LED: lit = this stage is on (click to switch)
    {
        auto l = ledBounds();
        if (ledOn)
        {
            g.setColour(kAccent.withAlpha(0.25f)); g.fillEllipse(l.expanded(4.0f));
            g.setColour(kAccent.withAlpha(0.45f)); g.fillEllipse(l.expanded(2.0f));
            g.setColour(juce::Colour(0xffffb25a)); g.fillEllipse(l);
            g.setColour(juce::Colours::white.withAlpha(0.7f)); g.fillEllipse(l.reduced(4.0f).translated(-1.0f, -1.5f));
        }
        else { g.setColour(juce::Colour(0xff2a2a33)); g.fillEllipse(l); g.setColour(kMuted); g.drawEllipse(l, 1.0f); }
        g.setColour(kMuted); g.setFont(juce::FontOptions(10.0f));
        g.drawText(ledOn ? "ON" : "OFF", (int) l.getX() - 30, 6, 24, 14, juce::Justification::centredRight);
    }
}
void CardPanel::resized()
{
    int y = kCardHead;
    for (auto* r : rows) { r->setBounds(10, y, getWidth() - 20, kRowH); y += kRowH; }
}

TabPage::TabPage(AlmProcessor& p, const juce::String& tab)
{
    std::vector<juce::String> order;                       // cards in spec order
    for (int i = 0; i < AlmProcessor::kN; ++i)
        if (tab == AlmProcessor::paramTab(i))
        {
            juce::String c(AlmProcessor::paramCard(i));
            if (std::find(order.begin(), order.end(), c) == order.end()) order.push_back(c);
        }
    for (const auto& c : order)
    {
        std::vector<int> idx;
        for (int i = 0; i < AlmProcessor::kN; ++i)
            if (tab == AlmProcessor::paramTab(i) && c == AlmProcessor::paramCard(i)) idx.push_back(i);
        cards.add(new CardPanel(p, c == "MASTER" ? juce::String("DRIVE & SLOPE") : c == "HARSH2" ? juce::String("HARSH: FEEDBACK, GATE, LEVEL") : c == "DBL" ? juce::String("LO-FI CRUMBLE") : c, idx));
        addAndMakeVisible(cards.getLast());
    }
}
void TabPage::setEffectMode(bool fx) { for (auto* c : cards) c->setEffectMode(fx); }
int TabPage::heightFor(int width) const
{
    int colH[2] = { 0, 0 };
    (void) width;
    for (auto* c : cards) { const int k = colH[0] <= colH[1] ? 0 : 1; colH[k] += c->heightNeeded() + 10; }
    return juce::jmax(colH[0], colH[1]) + 10;
}
void TabPage::resized()
{
    const int colW = (getWidth() - 30) / 2;
    int colY[2] = { 10, 10 };
    for (auto* c : cards)
    {
        const int k = colY[0] <= colY[1] ? 0 : 1;
        c->setBounds(10 + k * (colW + 10), colY[k], colW, c->heightNeeded());
        colY[k] += c->heightNeeded() + 10;
    }
}

// ------------------------------------------------------------------ scope
namespace
{
void panelFrame(juce::Graphics& g, juce::Rectangle<float> b, const juce::String& name)
{
    g.setColour(juce::Colour(0xff101015)); g.fillRoundedRectangle(b, 5.0f);
    g.setColour(kLine); g.drawRoundedRectangle(b.reduced(0.5f), 5.0f, 1.0f);
    g.setColour(kMuted); g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.drawText(name, b.getX() + 8, b.getY() + 3, 120, 12, juce::Justification::centredLeft);
}
juce::Colour meterColour(float db) { return db > -3.0f ? kRed : db > -12.0f ? juce::Colour(0xffe8b030) : juce::Colour(0xff58b868); }
}

void ScopeView::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    panelFrame(g, b, "WAVEFORM");
    auto r = b.reduced(6.0f, 16.0f);
    g.setColour(kLine.withAlpha(0.6f));                                         // graticule: centre line, +-0.5 and +-1
    for (float v : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
        g.drawHorizontalLine((int) (r.getCentreY() - v * 0.5f * r.getHeight()), r.getX(), r.getRight());
    g.setColour(kMuted); g.setFont(juce::FontOptions(9.0f));
    g.drawText("+1", (int) r.getX() + 2, (int) r.getY() - 1, 20, 10, juce::Justification::left);
    g.drawText("-1", (int) r.getX() + 2, (int) r.getBottom() - 9, 20, 10, juce::Justification::left);
    const int start = proc.scopePos.load(std::memory_order_relaxed), W = juce::jmax(1, (int) r.getWidth());
    juce::Path fill;
    for (int x = 0; x < W; ++x)                                                  // min / max per pixel column
    {
        const int i0 = x * AlmProcessor::kScope / W, i1 = juce::jmax(i0 + 1, (x + 1) * AlmProcessor::kScope / W);
        float lo = 1.0f, hi = -1.0f;
        for (int i = i0; i < i1; ++i)
        {
            float v = proc.scope[(size_t) ((start + i) % AlmProcessor::kScope)].load(std::memory_order_relaxed);
            v = std::isfinite(v) ? juce::jlimit(-1.0f, 1.0f, v) : 0.0f;
            lo = juce::jmin(lo, v); hi = juce::jmax(hi, v);
        }
        const float yT = r.getCentreY() - hi * 0.5f * r.getHeight(), yB = r.getCentreY() - lo * 0.5f * r.getHeight();
        fill.addRectangle(r.getX() + (float) x, yT, 1.0f, juce::jmax(1.0f, yB - yT));
    }
    g.setColour(kAccent); g.fillPath(fill);
}

SpectrumView::SpectrumView(AlmProcessor& p) : proc(p), win(N), re(N), im(N), shown(N / 2, -120.0f), hold(N / 2, -120.0f), holdAge(N / 2, 0)
{
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos(2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);   // Hann
    startTimerHz(30);
}
void SpectrumView::fft()
{
    const int n = N;
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap(re[(size_t) i], re[(size_t) j]); std::swap(im[(size_t) i], im[(size_t) j]); }
    }
    for (int len = 2; len <= n; len <<= 1)
    {
        const float ang = -2.0f * juce::MathConstants<float>::pi / (float) len;
        const float wr = std::cos(ang), wi = std::sin(ang);
        for (int i = 0; i < n; i += len)
        {
            float cr = 1.0f, ci = 0.0f;
            for (int k = 0; k < len / 2; ++k)
            {
                const size_t a = (size_t) (i + k), b = (size_t) (i + k + len / 2);
                const float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
                const float nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
            }
        }
    }
}
void SpectrumView::timerCallback()
{
    sr = juce::jmax(8000.0, proc.getSampleRate());
    const int end = proc.fftPos.load(std::memory_order_relaxed);
    for (int i = 0; i < N; ++i)
    {
        float v = proc.fftRing[(size_t) ((end - N + i + AlmProcessor::kFftRing * 2) % AlmProcessor::kFftRing)].load(std::memory_order_relaxed);
        re[(size_t) i] = (std::isfinite(v) ? v : 0.0f) * win[(size_t) i]; im[(size_t) i] = 0.0f;
    }
    fft();
    const float norm = 2.0f / (0.5f * (float) N);                                // a full-scale sine reads 0 dB
    for (int k = 0; k < N / 2; ++k)
    {
        const float m = std::sqrt(re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]) * norm;
        const float db = 20.0f * std::log10(juce::jmax(m, 1.0e-6f));
        shown[(size_t) k] = db > shown[(size_t) k] ? 0.55f * db + 0.45f * shown[(size_t) k] : 0.15f * db + 0.85f * shown[(size_t) k];   // fast attack, slow release
        if (shown[(size_t) k] >= hold[(size_t) k]) { hold[(size_t) k] = shown[(size_t) k]; holdAge[(size_t) k] = 0; }
        else if (++holdAge[(size_t) k] > 45) hold[(size_t) k] -= 0.6f;
    }
    repaint();
}
void SpectrumView::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    panelFrame(g, b, "SPECTRUM");
    auto r = b.reduced(30.0f, 16.0f); r.removeFromBottom(10.0f);
    const float dbTop = 0.0f, dbBot = -90.0f, fLo = 20.0f, fHi = 20000.0f;
    auto xOf = [&](float f) { return r.getX() + r.getWidth() * std::log(f / fLo) / std::log(fHi / fLo); };
    auto yOf = [&](float db) { return r.getY() + r.getHeight() * (dbTop - juce::jlimit(dbBot, dbTop, db)) / (dbTop - dbBot); };
    g.setFont(juce::FontOptions(9.0f));
    for (int db = 0; db >= -90; db -= 15)                                         // graticule: dB lines with labels
    {
        g.setColour(kLine.withAlpha(db == 0 ? 0.9f : 0.5f)); g.drawHorizontalLine((int) yOf((float) db), r.getX(), r.getRight());
        g.setColour(kMuted); g.drawText(juce::String(db), (int) b.getX() + 2, (int) yOf((float) db) - 5, 24, 10, juce::Justification::right);
    }
    for (float f : { 20.f, 30.f, 40.f, 50.f, 60.f, 80.f, 100.f, 200.f, 300.f, 400.f, 500.f, 600.f, 800.f, 1000.f, 2000.f, 3000.f, 4000.f, 5000.f, 6000.f, 8000.f, 10000.f, 20000.f })
    {
        const bool major = f == 100.f || f == 1000.f || f == 10000.f;
        g.setColour(kLine.withAlpha(major ? 0.9f : 0.35f)); g.drawVerticalLine((int) xOf(f), r.getY(), r.getBottom());
        if (major || f == 20.f || f == 20000.f || f == 500.f || f == 5000.f)
        {
            g.setColour(kMuted);
            g.drawText(f >= 1000.f ? juce::String((int) (f / 1000.f)) + "k" : juce::String((int) f), (int) xOf(f) - 16, (int) r.getBottom() + 1, 32, 10, juce::Justification::centred);
        }
    }
    const float nyq = (float) sr * 0.5f, binHz = (float) sr / (float) N;
    const int W = juce::jmax(1, (int) r.getWidth());
    auto levelAt = [&](const std::vector<float>& v, int x) {                      // max over the bins under this pixel column (log axis)
        const float f0 = fLo * std::pow(fHi / fLo, (float) x / (float) W), f1 = fLo * std::pow(fHi / fLo, (float) (x + 1) / (float) W);
        if (f0 >= nyq) return -120.0f;
        const float p0 = f0 / binHz, p1 = juce::jmin(f1, nyq) / binHz;
        if (p1 - p0 < 1.0f)                                                       // narrower than a bin: interpolate
        {
            const int i = juce::jlimit(0, N / 2 - 2, (int) p0); const float fr = p0 - (float) i;
            return v[(size_t) i] * (1.0f - fr) + v[(size_t) i + 1] * fr;
        }
        float m = -120.0f;
        for (int i = (int) p0; i <= juce::jmin(N / 2 - 1, (int) p1); ++i) m = juce::jmax(m, v[(size_t) i]);
        return m;
    };
    juce::Path line, area;
    for (int x = 0; x < W; ++x)
    {
        const float y = yOf(levelAt(shown, x)), px = r.getX() + (float) x;
        if (x == 0) { line.startNewSubPath(px, y); area.startNewSubPath(px, r.getBottom()); area.lineTo(px, y); }
        else { line.lineTo(px, y); area.lineTo(px, y); }
    }
    area.lineTo(r.getX() + (float) W - 1.0f, r.getBottom()); area.closeSubPath();
    g.setGradientFill(juce::ColourGradient(kAccent.withAlpha(0.55f), 0.0f, r.getY(), kAccent.withAlpha(0.03f), 0.0f, r.getBottom(), false));
    g.fillPath(area);
    juce::Path hp;
    for (int x = 0; x < W; ++x) { const float y = yOf(levelAt(hold, x)), px = r.getX() + (float) x; if (x == 0) hp.startNewSubPath(px, y); else hp.lineTo(px, y); }
    g.setColour(kMuted.withAlpha(0.7f)); g.strokePath(hp, juce::PathStrokeType(1.0f));
    g.setColour(juce::Colour(0xffffb25a)); g.strokePath(line, juce::PathStrokeType(1.4f));
}

void LevelMeters::timerCallback()
{
    auto toDb = [](float x) { return 20.0f * std::log10(juce::jmax(x, 1.0e-4f)); };
    const float nr[2] = { toDb(proc.rmsOut.load()), toDb(proc.rmsIn.load()) }, np[2] = { toDb(proc.peakOut.load()), toDb(proc.peakIn.load()) };
    for (int c = 0; c < 2; ++c)
    {
        rms[c] = nr[c] > rms[c] ? rms[c] + (nr[c] - rms[c]) * 0.6f : rms[c] - 1.2f;          // RMS ballistics: fast attack, slow release
        rms[c] = juce::jmax(rms[c], -80.0f);
        pk[c] = np[c] > pk[c] ? np[c] : pk[c] - 2.5f; pk[c] = juce::jmax(pk[c], -80.0f);
        if (np[c] >= hold[c]) { hold[c] = np[c]; holdAge[c] = 0; }
        else if (++holdAge[c] > 45) hold[c] -= 1.0f;
    }
    if (proc.clipCount.load() != seenClip) clipShown = true;
    repaint();
}
void LevelMeters::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    panelFrame(g, b, "LEVEL");
    auto r = b.reduced(6.0f, 18.0f); r.removeFromBottom(14.0f);
    const float dbTop = 0.0f, dbBot = -60.0f;
    auto yOf = [&](float db) { return r.getY() + r.getHeight() * (dbTop - juce::jlimit(dbBot, dbTop, db)) / (dbTop - dbBot); };
    const float barW = 18.0f, gap = (r.getWidth() - 2.0f * barW - 22.0f) / 2.0f;
    const float x0 = r.getX() + gap * 0.5f, x1 = x0 + barW + 22.0f + gap * 0.5f;       // the dB scale sits between the two bars
    g.setFont(juce::FontOptions(9.0f));
    for (int db : { 0, -6, -12, -24, -36, -48, -60 })
    {
        g.setColour(kMuted); g.drawText(juce::String(db), (int) (x0 + barW), (int) yOf((float) db) - 5, 22, 10, juce::Justification::centred);
    }
    for (int c = 0; c < 2; ++c)
    {
        const float x = c == 0 ? x0 : x1;
        const float alpha = (c == 1 && !proc.isEffectMode()) ? 0.35f : 1.0f;
        const float segH = 3.0f;
        for (float y = r.getBottom() - segH; y >= r.getY(); y -= segH + 1.0f)             // LED-style segments
        {
            const float db = dbTop - (y - r.getY()) / r.getHeight() * (dbTop - dbBot);
            const bool lit = db <= rms[c];
            g.setColour((lit ? meterColour(db) : juce::Colour(0xff23232b)).withAlpha(alpha));
            g.fillRect(x, y, barW, segH);
        }
        g.setColour(meterColour(pk[c]).brighter(0.4f).withAlpha(alpha)); g.fillRect(x - 1.0f, yOf(pk[c]), barW + 2.0f, 2.0f);   // peak marker
        g.setColour(juce::Colours::white.withAlpha(0.8f * alpha)); g.fillRect(x - 1.0f, yOf(hold[c]), barW + 2.0f, 1.0f);       // peak hold
        g.setColour(kMuted.withAlpha(alpha)); g.drawText(c == 0 ? "OUT" : "IN", (int) x - 4, (int) r.getBottom() + 2, (int) barW + 8, 12, juce::Justification::centred);
    }
    auto lamp = juce::Rectangle<float>(b.getRight() - 20.0f, b.getY() + 4.0f, 10.0f, 10.0f);   // clip lamp: latches, click the meter to clear
    g.setColour(clipShown ? kRed : juce::Colour(0xff3a2323)); g.fillEllipse(lamp);
    g.setColour(kMuted); g.setFont(juce::FontOptions(9.0f)); g.drawText("CLIP", (int) lamp.getX() - 28, (int) lamp.getY() - 1, 26, 12, juce::Justification::centredRight);
}

// ------------------------------------------------------------------ editor
AlmEditor::AlmEditor(AlmProcessor& p) : AudioProcessorEditor(&p), proc(p), scopeView(p), spectrumView(p), levelMeters(p)
{
    laf.setColour(juce::ResizableWindow::backgroundColourId, kBg);
    laf.setColour(juce::TextButton::buttonColourId, kPanel);
    laf.setColour(juce::TextButton::textColourOffId, kText);
    laf.setColour(juce::ComboBox::backgroundColourId, kPanel);
    laf.setColour(juce::ComboBox::textColourId, kText);
    laf.setColour(juce::PopupMenu::backgroundColourId, kPanel);
    laf.setColour(juce::PopupMenu::textColourId, kText);
    laf.setColour(juce::ToggleButton::textColourId, kText);
    laf.setColour(juce::ToggleButton::tickColourId, kAccent);
    laf.setColour(juce::TooltipWindow::backgroundColourId, kPanel);
    laf.setColour(juce::TooltipWindow::textColourId, kText);
    setLookAndFeel(&laf);

    title.setText("LEATHER SOUND MODULE", juce::dontSendNotification);
    title.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, kAccent);
    addAndMakeVisible(title);

    for (auto* l : { &presetLbl, &noiseLbl, &masterLbl, &mutLbl, &modeLbl, &inLbl, &wetLbl, &eqLbl, &outLbl })
    {
        l->setColour(juce::Label::textColourId, kMuted);
        l->setFont(juce::FontOptions(12.0f));
        addAndMakeVisible(l);
    }
    presetLbl.setText("Preset", juce::dontSendNotification);
    noiseLbl.setText("Noise", juce::dontSendNotification);
    masterLbl.setText("Master", juce::dontSendNotification);
    mutLbl.setText("Mutate amount", juce::dontSendNotification);
    modeLbl.setText("Mode", juce::dontSendNotification);
    inLbl.setText("In", juce::dontSendNotification);
    wetLbl.setText("Dry/Wet", juce::dontSendNotification);
    eqLbl.setText("EQ", juce::dontSendNotification);
    outLbl.setText("Out", juce::dontSendNotification);
    outGain.setSliderStyle(juce::Slider::LinearHorizontal);
    outGain.setTextBoxStyle(juce::Slider::TextBoxRight, false, 54, 20);
    outGain.setTextValueSuffix(" dB");
    outGain.setTooltip("Output gain (0 to +24 dB) before Master. Makes quiet sounds louder; a soft ceiling keeps it inside full scale. In Effect mode it only affects the processed sound.");
    addAndMakeVisible(outGain);
    outAtt = std::make_unique<juce::SliderParameterAttachment>(*proc.outGainParam, outGain, nullptr);
    eqBox.addItemList(juce::StringArray { "Off", "Pre", "Post" }, 1);
    eqBox.setTooltip("10-band EQ (Pedals tab). Pre = before the HM-2 distortion, Post = at the end of the chain. Off = bypassed.");
    addAndMakeVisible(eqBox);
    eqAtt = std::make_unique<juce::ComboBoxParameterAttachment>(*proc.eqModeParam, eqBox, nullptr);

    modeBox.addItemList(juce::StringArray { "Synth", "Effect" }, 1);
    modeBox.setTooltip("Synth: makes its own sound. Effect: makes no sound, it processes the audio that the DAW sends in (a track, an instrument before it, a loop).");
    addAndMakeVisible(modeBox);
    modeAtt = std::make_unique<juce::ComboBoxParameterAttachment>(*proc.modeParam, modeBox, nullptr);
    for (auto* s : { &fxIn, &fxWet })
    {
        s->setSliderStyle(juce::Slider::LinearHorizontal);
        s->setColour(juce::Slider::trackColourId, kAccent);
        addAndMakeVisible(s);
    }
    fxIn.setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 20);
    fxWet.setTextBoxStyle(juce::Slider::TextBoxRight, false, 52, 20);
    fxIn.setTooltip("Effect mode: gain of the incoming audio before the effect. Raise it for more distortion.");
    fxWet.setTooltip("Effect mode: 0 = only the original audio, 1 = only the processed sound.");
    fxInAtt = std::make_unique<juce::SliderParameterAttachment>(*proc.fxInParam, fxIn, nullptr);
    fxWetAtt = std::make_unique<juce::SliderParameterAttachment>(*proc.fxWetParam, fxWet, nullptr);

    for (int i = 0; i < alm::kNumFactoryPresets; ++i) presetBox.addItem(alm::kFactoryPresets[i].name, i + 1);
    presetBox.onChange = [this] { proc.applyPreset(presetBox.getSelectedId() - 1); };
    presetBox.setTooltip("Factory presets (controls you locked are kept).");
    addAndMakeVisible(presetBox);

    noiseBox.addItemList(juce::StringArray { "brown", "pink", "white", "blue", "violet", "grey" }, 1);
    addAndMakeVisible(noiseBox);
    noiseAtt = std::make_unique<juce::ComboBoxParameterAttachment>(
        *dynamic_cast<juce::RangedAudioParameter*>(proc.noiseParam), noiseBox, nullptr);

    master.setSliderStyle(juce::Slider::LinearHorizontal);
    master.setTextBoxStyle(juce::Slider::TextBoxRight, false, 60, 20);
    master.setColour(juce::Slider::trackColourId, kAccent);
    master.setTooltip("Master: the output never goes above this level.");
    addAndMakeVisible(master);
    masterAtt = std::make_unique<juce::SliderParameterAttachment>(*proc.masterParam, master, nullptr);

    addAndMakeVisible(osToggle);
    osAtt = std::make_unique<juce::ButtonParameterAttachment>(*proc.oversampleParam, osToggle, nullptr);

    mutateAmt.setSliderStyle(juce::Slider::LinearHorizontal);
    mutateAmt.setRange(0.0, 0.4, 0.005);
    mutateAmt.setValue(proc.mutateAmount.load(), juce::dontSendNotification);
    mutateAmt.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 20);
    mutateAmt.setColour(juce::Slider::trackColourId, kMuted);
    mutateAmt.onValueChange = [this] { proc.mutateAmount.store((float) mutateAmt.getValue()); };
    addAndMakeVisible(mutateAmt);

    for (int t = 0; t < 5; ++t)
    {
        auto* b = tabButtons.add(new juce::TextButton(kTabNames[t]));
        b->setClickingTogglesState(false);
        b->onClick = [this, t] { showTab(t); };
        addAndMakeVisible(b);
        pages.add(new TabPage(proc, kTabNames[t]));
    }
    viewport.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport);
    viewport.setViewedComponent(pages[0], false);
    addAndMakeVisible(scopeView);
    addAndMakeVisible(spectrumView);
    addAndMakeVisible(levelMeters);

    bAll.onClick = [this] { proc.randomize(AlmProcessor::All); };
    bVoice.onClick = [this] { proc.randomize(AlmProcessor::Voice); };
    bChaos.onClick = [this] { proc.randomize(AlmProcessor::Chaos); };
    bHarsh.onClick = [this] { proc.randomize(AlmProcessor::Harsh); };
    bMutate.onClick = [this] { proc.mutate(); };
    bFatigue.onClick = [this] { proc.addFatigue(); };
    bPanic.onClick = [this] { proc.panic(); bAuto.setToggleState(false, juce::dontSendNotification); };
    bAuto.onClick = [this] { proc.setAutorandom(bAuto.getToggleState()); };
    bAll.setTooltip("Randomize every control except the Harsh switch, the burst gate and the input level.");
    bVoice.setTooltip("Randomize only the Voice tab controls.");
    bChaos.setTooltip("Randomize only the Chaos tab controls.");
    bHarsh.setTooltip("Randomize only the Harsh tab controls. It never switches Harsh on.");
    bMutate.setTooltip("Nudge every unlocked control a little (amount set by the slider).");
    bFatigue.setTooltip("Add a bit of fatigue (darker, more worn sound).");
    bAuto.setTooltip("Randomize everything every 1 to 4 minutes (respects locks).");
    bPanic.setTooltip("Harsh off, gate off, input off, all filters and feedback cleared, autorandom off.");
    bPanic.setColour(juce::TextButton::buttonColourId, kRed);
    bPanic.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    for (auto* b : { &bAll, &bVoice, &bChaos, &bHarsh, &bMutate, &bFatigue, &bPanic }) addAndMakeVisible(b);
    addAndMakeVisible(bAuto);
    bAuto.setToggleState(proc.autorandom(), juce::dontSendNotification);

    master.textFromValueFunction = [](double v) { return juce::String(v, 2); };
    fxWet.textFromValueFunction = [](double v) { return juce::String(v, 2); };
    master.updateText(); fxWet.updateText();
    setSize(1160, 900);
    showTab(0);
    startTimerHz(20);
}

AlmEditor::~AlmEditor()
{
    stopTimer();
    viewport.setViewedComponent(nullptr, false);
    setLookAndFeel(nullptr);
}

void AlmEditor::showTab(int t)
{
    currentTab = t;
    viewport.setViewedComponent(pages[t], false);
    for (int i = 0; i < tabButtons.size(); ++i)
        tabButtons[i]->setColour(juce::TextButton::buttonColourId, i == t ? kAccent : kPanel);
    for (int i = 0; i < tabButtons.size(); ++i)
        tabButtons[i]->setColour(juce::TextButton::textColourOffId, i == t ? juce::Colours::black : kText);
    resized();
    repaint();
}

void AlmEditor::syncMode()
{
    if (proc.isEffectMode() != shownFx)
    {
        shownFx = proc.isEffectMode();
        for (auto* p : pages) p->setEffectMode(shownFx);
        fxIn.setEnabled(shownFx); fxWet.setEnabled(shownFx);
        fxIn.setAlpha(shownFx ? 1.0f : 0.4f); fxWet.setAlpha(shownFx ? 1.0f : 0.4f);
        inLbl.setAlpha(shownFx ? 1.0f : 0.4f); wetLbl.setAlpha(shownFx ? 1.0f : 0.4f);
    }
}

void AlmEditor::timerCallback()
{
    if (lastProgram != proc.getCurrentProgram())
    {
        lastProgram = proc.getCurrentProgram();
        presetBox.setSelectedId(lastProgram + 1, juce::dontSendNotification);
    }
    syncMode();
    if (bAuto.getToggleState() != proc.autorandom()) bAuto.setToggleState(proc.autorandom(), juce::dontSendNotification);
}

void AlmEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBg);
}

void AlmEditor::resized()
{
    auto r = getLocalBounds().reduced(12, 8);
    auto top = r.removeFromTop(48);
    title.setBounds(top.removeFromLeft(250).withHeight(30));
    auto row = top.withTrimmedTop(0);
    presetLbl.setBounds(row.removeFromLeft(44).withHeight(24));
    presetBox.setBounds(row.removeFromLeft(150).withHeight(24));
    row.removeFromLeft(14);
    noiseLbl.setBounds(row.removeFromLeft(40).withHeight(24));
    noiseBox.setBounds(row.removeFromLeft(90).withHeight(24));
    row.removeFromLeft(14);
    modeLbl.setBounds(row.removeFromLeft(36).withHeight(24));
    modeBox.setBounds(row.removeFromLeft(90).withHeight(24));

    auto line2 = r.removeFromTop(34);
    masterLbl.setBounds(line2.removeFromLeft(48).withHeight(26));
    master.setBounds(line2.removeFromLeft(190).withHeight(26));
    line2.removeFromLeft(16);
    osToggle.setBounds(line2.removeFromLeft(150).withHeight(26));
    line2.removeFromLeft(10);
    inLbl.setBounds(line2.removeFromLeft(20).withHeight(26));
    fxIn.setBounds(line2.removeFromLeft(122).withHeight(26));
    line2.removeFromLeft(8);
    wetLbl.setBounds(line2.removeFromLeft(52).withHeight(26));
    fxWet.setBounds(line2.removeFromLeft(112).withHeight(26));
    line2.removeFromLeft(14);
    eqLbl.setBounds(line2.removeFromLeft(22).withHeight(26));
    eqBox.setBounds(line2.removeFromLeft(80).withHeight(24));
    line2.removeFromLeft(14);
    outLbl.setBounds(line2.removeFromLeft(26).withHeight(26));
    outGain.setBounds(line2.removeFromLeft(112).withHeight(26));
    auto line3 = r.removeFromTop(34);
    for (int i = 0; i < tabButtons.size(); ++i)
    {
        tabButtons[i]->setBounds(line3.removeFromLeft(96).withHeight(26));
        line3.removeFromLeft(6);
    }

    auto bottom = r.removeFromBottom(40);
    auto strip = r.removeFromBottom(176).withTrimmedTop(6);                       // analyzer strip: spectrum | waveform | meters
    levelMeters.setBounds(strip.removeFromRight(120)); strip.removeFromRight(8);
    scopeView.setBounds(strip.removeFromRight(260)); strip.removeFromRight(8);
    spectrumView.setBounds(strip);
    int x = bottom.getX();
    const int h = 30, y = bottom.getY() + 5;
    auto place = [&](juce::Component& c, int w) { c.setBounds(x, y, w, h); x += w + 6; };
    place(bAll, 118); place(bVoice, 62); place(bChaos, 62); place(bHarsh, 62);
    x += 10;
    place(bMutate, 70);
    mutLbl.setBounds(x, y, 90, h); x += 90;
    mutateAmt.setBounds(x, y, 130, h); x += 140;
    place(bFatigue, 80);
    bAuto.setBounds(x, y, 110, h); x += 116;
    bPanic.setBounds(getWidth() - 12 - 90, y, 90, h);

    viewport.setBounds(r.reduced(0, 4));
    auto* page = pages[currentTab];
    const int w = viewport.getWidth() - viewport.getScrollBarThickness();
    page->setSize(w, page->heightFor(w));
}
