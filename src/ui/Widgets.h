#pragma once
#include <JuceHeader.h>
#include "LookAndFeel.h"
#include "../dsp/UnisonEngine.h"
#include "../Params.h"

namespace thickr::ui
{
using APVTS = juce::AudioProcessorValueTreeState;

inline void drawCaption (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, juce::Colour c = colours::dim)
{
    g.setColour (c);
    g.setFont (uiFont (11.0f));
    g.drawFittedText (text, r, juce::Justification::centred, 1);
}

// ---------------------------------------------------------------- Knob
struct Knob : juce::Component
{
    Knob (APVTS& s, const juce::String& id, const juce::String& caption, juce::Component* popupParent)
        : name (caption)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setPopupDisplayEnabled (true, true, popupParent, 1200);
        slider.setMouseDragSensitivity (220);
        addAndMakeVisible (slider);
        att = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
        if (auto* p = s.getParameter (id))
        {
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
            slider.setTooltip (p->getName (64) + "  (doble clic: valor por defecto)");
        }
    }
    void resized() override { auto r = getLocalBounds(); r.removeFromBottom (15); slider.setBounds (r); }
    void paint (juce::Graphics& g) override { drawCaption (g, getLocalBounds().removeFromBottom (15), name, colours::text.withAlpha (0.8f)); }

    juce::String name;
    juce::Slider slider;
    std::unique_ptr<APVTS::SliderAttachment> att;
};

// ---------------------------------------------------------------- Choice
struct Choice : juce::Component
{
    Choice (APVTS& s, const juce::String& id, const juce::String& caption) : name (caption)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id)))
            box.addItemList (c->choices, 1);
        addAndMakeVisible (box);
        att = std::make_unique<APVTS::ComboBoxAttachment> (s, id, box);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        if (name.isNotEmpty()) r.removeFromTop (14);
        box.setBounds (r.withSizeKeepingCentre (r.getWidth(), juce::jmin (22, r.getHeight())));
    }
    void paint (juce::Graphics& g) override
    {
        if (name.isNotEmpty())
        {
            g.setColour (colours::dim);
            g.setFont (uiFont (10.5f));
            g.drawText (name, getLocalBounds().removeFromTop (14), juce::Justification::centredLeft);
        }
    }
    juce::String name;
    juce::ComboBox box;
    std::unique_ptr<APVTS::ComboBoxAttachment> att;
};

// ---------------------------------------------------------------- Toggle
struct Toggle : juce::Component
{
    Toggle (APVTS& s, const juce::String& id, const juce::String& caption)
    {
        button.setButtonText (caption);
        button.setClickingTogglesState (true);
        addAndMakeVisible (button);
        att = std::make_unique<APVTS::ButtonAttachment> (s, id, button);
        if (auto* p = s.getParameter (id)) button.setTooltip (p->getName (64));
    }
    void resized() override { button.setBounds (getLocalBounds()); }
    juce::TextButton button;
    std::unique_ptr<APVTS::ButtonAttachment> att;
};

// ---------------------------------------------------------------- Fila de la matriz de modulación
struct ModRow : juce::Component
{
    ModRow (APVTS& s, int index)
        : src (s, params::modId (index, "Src"), {}), dst (s, params::modId (index, "Dst"), {})
    {
        number = juce::String (index + 1);
        amount.setSliderStyle (juce::Slider::LinearHorizontal);
        amount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        amount.setPopupDisplayEnabled (true, true, nullptr, 1200);
        amount.setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (src);
        addAndMakeVisible (dst);
        addAndMakeVisible (amount);
        att = std::make_unique<APVTS::SliderAttachment> (s, params::modId (index, "Amt"), amount);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromLeft (14);
        src.setBounds (r.removeFromLeft (66).reduced (1, 0));
        dst.setBounds (r.removeFromLeft (82).reduced (1, 0));
        amount.setBounds (r.reduced (3, 0));
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::dim);
        g.setFont (uiFont (10.0f));
        g.drawText (number, getLocalBounds().removeFromLeft (14), juce::Justification::centred);
    }
    juce::String number;
    Choice src, dst;
    juce::Slider amount;
    std::unique_ptr<APVTS::SliderAttachment> att;
};

// ---------------------------------------------------------------- Visor de voces
struct VoiceDisplay : juce::Component
{
    VoiceDisplay (const VoiceSnapshot& s, APVTS& st) : snap (s), state (st) {}

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::header);
        g.fillRoundedRectangle (r, 5.0f);

        const int n = snap.numVoices.load();
        float maxC = 5.0f;
        for (int i = 0; i < n; ++i) maxC = jmax (maxC, std::abs (snap.cents[(size_t) i].load()));
        range += (jmax (10.0f, maxC * 1.25f) - range) * 0.15f;

        auto plot = r.reduced (34.0f, 10.0f);
        plot.removeFromBottom (14.0f);
        const float cx = plot.getCentreX();

        // rejilla
        g.setFont (uiFont (10.0f, false));
        for (float c : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
        {
            const float x = cx + c * plot.getWidth() * 0.5f;
            g.setColour (colours::panelEdge.withAlpha (c == 0.0f ? 0.9f : 0.45f));
            g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
            g.setColour (colours::dim);
            g.drawText ((c > 0 ? "+" : "") + String (roundToInt (c * range)) + " ct", Rectangle<float> (x - 30, plot.getBottom() + 1, 60, 13), Justification::centred);
        }

        float maxL = 0.0001f;
        for (int i = 0; i < n; ++i) maxL = jmax (maxL, snap.level[(size_t) i].load());

        for (int i = 0; i < n; ++i)
        {
            const float c = snap.cents[(size_t) i].load();
            const float p = snap.pan[(size_t) i].load();
            const float l = snap.level[(size_t) i].load() / maxL;
            const float x = cx + jlimit (-1.0f, 1.0f, c / range) * plot.getWidth() * 0.5f;
            const float h = jmax (2.0f, l * plot.getHeight());
            const auto col = p < -0.05f ? colours::accent : (p > 0.05f ? colours::accent2 : Colours::white);
            g.setColour (col.withAlpha (0.25f));
            g.fillRect (Rectangle<float> (x - 4.0f, plot.getBottom() - h, 8.0f, h));
            g.setColour (col);
            g.fillRect (Rectangle<float> (x - 1.0f, plot.getBottom() - h, 2.5f, h));
            g.fillEllipse (Rectangle<float> (6.0f, 6.0f).withCentre ({ x, plot.getBottom() - h }));
        }

        g.setColour (colours::text);
        g.setFont (uiFont (22.0f));
        g.drawText (String (n), r.reduced (12, 6).removeFromTop (24), Justification::topLeft);
        g.setColour (colours::dim);
        g.setFont (uiFont (10.0f));
        g.drawText (n == 1 ? "VOICE" : "VOICES", r.reduced (12, 6).withTrimmedTop (24).removeFromTop (12), Justification::topLeft);
        g.drawText ("L", r.reduced (12, 6).removeFromTop (14), Justification::topRight);
        g.setColour (colours::accent);
        g.fillEllipse (r.getRight() - 40, r.getY() + 10, 6, 6);
        g.setColour (colours::accent2);
        g.fillEllipse (r.getRight() - 40, r.getY() + 24, 6, 6);
        g.setColour (colours::dim);
        g.drawText ("R", r.reduced (12, 6).withTrimmedTop (14).removeFromTop (14), Justification::topRight);
    }

    const VoiceSnapshot& snap;
    APVTS& state;
    float range = 30.0f;
};

// ---------------------------------------------------------------- Volumen por voz (16 barras editables)
struct LevelBars : juce::Component, juce::SettableTooltipClient
{
    explicit LevelBars (APVTS& s) : state (s) { setTooltip ("Dibuja el volumen de cada voz (cambia la forma a Manual)"); }

    static float shapeValue (int shape, int i, int n)
    {
        const float x = n == 1 ? 0.0f : -1.0f + 2.0f * (float) i / (float) (n - 1);
        const float u = n == 1 ? 0.5f : (float) i / (float) (n - 1);
        switch (shape)
        {
            case 1: return 1.0f - 0.75f * x * x;
            case 2: return 0.25f + 0.75f * std::abs (x);
            case 3: return 0.25f + 0.75f * u;
            case 4: return 1.0f - 0.75f * u;
            default: return 1.0f;
        }
    }

    int voices() const { return (int) state.getRawParameterValue ("voices")->load(); }
    int shape() const  { return (int) state.getRawParameterValue ("levelShape")->load(); }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::header);
        g.fillRoundedRectangle (r, 5.0f);
        const int n = voices(), sh = shape();
        auto area = r.reduced (6.0f);
        const float bw = area.getWidth() / 16.0f;
        for (int i = 0; i < 16; ++i)
        {
            const bool active = i < n;
            const float v = sh == 5 ? state.getRawParameterValue (params::lvlId (i))->load() : (active ? shapeValue (sh, i, n) : 0.0f);
            auto bar = Rectangle<float> (area.getX() + (float) i * bw + 1.5f, area.getY(), bw - 3.0f, area.getHeight());
            g.setColour (colours::panel);
            g.fillRect (bar);
            const float h = v * bar.getHeight();
            g.setColour ((active ? (sh == 5 ? colours::accent : colours::accent.withAlpha (0.55f)) : colours::dim.withAlpha (0.35f)));
            g.fillRect (bar.withTop (bar.getBottom() - h));
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (shape() != 5)
        {
            const int n = voices(), sh = shape();
            for (int i = 0; i < 16; ++i)
                setParam (params::lvlId (i), i < n ? shapeValue (sh, i, n) : 1.0f);
            if (auto* p = state.getParameter ("levelShape"))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 (5.0f));
                p->endChangeGesture();
            }
        }
        lastIndex = -1;
        mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto area = getLocalBounds().toFloat().reduced (6.0f);
        const int i = juce::jlimit (0, 15, (int) ((e.position.x - area.getX()) / (area.getWidth() / 16.0f)));
        const float v = juce::jlimit (0.0f, 1.0f, (area.getBottom() - e.position.y) / area.getHeight());
        if (lastIndex >= 0 && lastIndex != i) // rellenar las barras intermedias al arrastrar rápido
            for (int k = juce::jmin (lastIndex, i) + 1; k < juce::jmax (lastIndex, i); ++k)
                setParam (params::lvlId (k), v);
        setParam (params::lvlId (i), v);
        lastIndex = i;
        repaint();
    }

    void setParam (const juce::String& id, float v)
    {
        if (auto* p = state.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (v));
            p->endChangeGesture();
        }
    }

    APVTS& state;
    int lastIndex = -1;
};

// ---------------------------------------------------------------- Espectro entrada / salida
struct SpectrumView : juce::Component
{
    static constexpr int kOrder = 11, kSize = 1 << kOrder;

    SpectrumView() : fft (kOrder), window ((size_t) kSize, juce::dsp::WindowingFunction<float>::hann)
    {
        ringIn.assign ((size_t) kSize, 0.0f);
        ringOut.assign ((size_t) kSize, 0.0f);
        magIn.assign (kSize / 2, -100.0f);
        magOut.assign (kSize / 2, -100.0f);
    }

    void pull (juce::AbstractFifo& fifo, const std::vector<float>& in, const std::vector<float>& out, double sampleRate)
    {
        sr = sampleRate;
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        auto push = [this, &in, &out] (int start, int count)
        {
            for (int i = 0; i < count; ++i)
            {
                ringIn[(size_t) pos]  = in[(size_t) (start + i)];
                ringOut[(size_t) pos] = out[(size_t) (start + i)];
                pos = (pos + 1) % kSize;
            }
        };
        push (s1, n1);
        push (s2, n2);
        fifo.finishedRead (n1 + n2);
        analyse (ringIn, magIn);
        analyse (ringOut, magOut);
        repaint();
    }

    void analyse (const std::vector<float>& ring, std::vector<float>& mag)
    {
        std::vector<float> buf ((size_t) kSize * 2, 0.0f);
        for (int i = 0; i < kSize; ++i) buf[(size_t) i] = ring[(size_t) ((pos + i) % kSize)];
        window.multiplyWithWindowingTable (buf.data(), (size_t) kSize);
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int i = 0; i < kSize / 2; ++i)
        {
            const float db = juce::Decibels::gainToDecibels (buf[(size_t) i] / (float) kSize * 4.0f, -100.0f);
            mag[(size_t) i] = db > mag[(size_t) i] ? db : mag[(size_t) i] * 0.85f + db * 0.15f;
        }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::header);
        g.fillRoundedRectangle (r, 5.0f);
        auto plot = r.reduced (4.0f);
        auto pathFor = [&] (const std::vector<float>& mag)
        {
            Path p;
            bool started = false;
            for (int px = 0; px < (int) plot.getWidth(); px += 2)
            {
                const float f = 20.0f * std::pow (1000.0f, (float) px / plot.getWidth()); // 20 Hz .. 20 kHz
                const int bin = jlimit (1, kSize / 2 - 1, (int) (f / (float) sr * (float) kSize));
                const float y = jmap (jlimit (-90.0f, 0.0f, mag[(size_t) bin]), -90.0f, 0.0f, plot.getBottom(), plot.getY());
                if (! started) { p.startNewSubPath (plot.getX() + (float) px, y); started = true; }
                else p.lineTo (plot.getX() + (float) px, y);
            }
            return p;
        };
        g.setColour (colours::panelEdge);
        for (float f : { 100.0f, 1000.0f, 10000.0f })
        {
            const float x = plot.getX() + plot.getWidth() * std::log (f / 20.0f) / std::log (1000.0f);
            g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        }
        g.setColour (colours::dim.withAlpha (0.8f));
        g.strokePath (pathFor (magIn), PathStrokeType (1.0f));
        g.setColour (colours::accent);
        g.strokePath (pathFor (magOut), PathStrokeType (1.5f));
        g.setFont (uiFont (9.5f));
        g.setColour (colours::dim);
        g.drawText ("IN", plot.removeFromTop (12).removeFromLeft (40), Justification::left);
        g.setColour (colours::accent);
        g.drawText ("OUT", plot.removeFromTop (12).removeFromLeft (40), Justification::left);
    }

    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::vector<float> ringIn, ringOut, magIn, magOut;
    int pos = 0;
    double sr = 48000.0;
};

// ---------------------------------------------------------------- Medidor de correlación
struct CorrelationBar : juce::Component
{
    void setValue (float v) { value += (v - value) * 0.3f; repaint(); }
    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat();
        auto label = r.removeFromTop (13.0f);
        g.setFont (uiFont (10.0f));
        g.setColour (colours::dim);
        g.drawText ("-1", label, Justification::left);
        g.drawText ("CORRELATION " + String (value, 2), label, Justification::centred);
        g.drawText ("+1", label, Justification::right);
        g.setColour (colours::header);
        g.fillRoundedRectangle (r, 3.0f);
        const float cx = r.getCentreX();
        const float x = cx + value * r.getWidth() * 0.5f;
        g.setColour (value < 0.0f ? colours::warn : (value < 0.3f ? Colours::orange : colours::accent2));
        g.fillRoundedRectangle (Rectangle<float> (jmin (cx, x), r.getY() + 2, std::abs (x - cx), r.getHeight() - 4), 2.0f);
        g.setColour (colours::dim);
        g.drawVerticalLine ((int) cx, r.getY(), r.getBottom());
    }
    float value = 1.0f;
};

// ---------------------------------------------------------------- Indicador de modulación
struct ModLed : juce::Component
{
    void setValue (float v, bool bipolar) { value = v; bip = bipolar; repaint(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::header);
        g.fillRoundedRectangle (r, 2.0f);
        const float norm = bip ? (value + 1.0f) * 0.5f : value;
        g.setColour (colours::accent2);
        g.fillRoundedRectangle (r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, norm)), 2.0f);
    }
    float value = 0.0f;
    bool bip = true;
};
} // namespace thickr::ui
