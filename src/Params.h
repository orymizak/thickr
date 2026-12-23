#pragma once
#include <JuceHeader.h>
#include <utility>
#include <vector>

namespace thickr::params
{
inline const juce::StringArray spreadModes { "Even", "Random" };
inline const juce::StringArray panModes    { "Linked", "Alternate" };
inline const juce::StringArray phaseModes  { "Random", "Spread" };
inline const juce::StringArray sourceModes { "Mono Sum", "Stereo" };
inline const juce::StringArray filterTypes { "Low Pass", "High Pass", "Band Pass", "Notch" };
inline const juce::StringArray levelShapes { "Flat", "Bell", "V", "Ramp Up", "Ramp Down", "Manual" };
inline const juce::StringArray lfoShapes   { "Sine", "Triangle", "Saw", "Square", "S&H" };
inline const juce::StringArray syncDivs    { "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/4T", "1/8T", "1/4D" };
inline const double            syncBeats[] { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3.0, 1.0 / 3.0, 1.5 };
inline const juce::StringArray modSources  { "Off", "LFO 1", "LFO 2", "Envelope" };
inline const juce::StringArray modDests    { "Off", "Detune", "Blend", "Width", "Mix", "Drift", "Cutoff", "Resonance", "Drive", "Tilt" };
inline const char* const       modDestIds[] { "", "detune", "blend", "width", "mix", "drift", "cutoff", "reso", "drive", "tilt" };

constexpr int kNumRoutes = 8;

inline juce::String lvlId (int i)               { return "lvl" + juce::String (i + 1); }
inline juce::String lfoId (int l, const char* s) { return "lfo" + juce::String (l + 1) + s; }
inline juce::String modId (int r, const char* s) { return "m" + juce::String (r + 1) + s; }

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    using F = AudioParameterFloat;
    using C = AudioParameterChoice;
    using B = AudioParameterBool;
    using I = AudioParameterInt;
    AudioProcessorValueTreeState::ParameterLayout L;

    auto pct = AudioParameterFloatAttributes().withLabel ("%")
                   .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; });
    auto hz  = AudioParameterFloatAttributes().withLabel ("Hz")
                   .withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (roundToInt (v)) + " Hz"; });
    auto ct  = AudioParameterFloatAttributes().withLabel ("ct")
                   .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ct"; });
    auto ms  = AudioParameterFloatAttributes().withLabel ("ms")
                   .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ms"; });
    auto db  = AudioParameterFloatAttributes().withLabel ("dB")
                   .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; });

    auto skewed = [] (float lo, float hi, float centre) { NormalisableRange<float> r (lo, hi); r.setSkewForCentre (centre); return r; };

    // --- Voces / detune
    L.add (std::make_unique<I> (ParameterID { "voices", 1 }, "Voices", 1, 16, 7));
    L.add (std::make_unique<F> (ParameterID { "detune", 1 }, "Detune", skewed (0.0f, 100.0f, 20.0f), 18.0f, ct));
    L.add (std::make_unique<F> (ParameterID { "curve", 1 }, "Detune Curve", skewed (0.25f, 4.0f, 1.0f), 1.0f));
    L.add (std::make_unique<C> (ParameterID { "spread", 1 }, "Spread Mode", spreadModes, 0));
    L.add (std::make_unique<F> (ParameterID { "blend", 1 }, "Blend", NormalisableRange<float> (0.0f, 1.0f), 0.5f, pct));
    L.add (std::make_unique<F> (ParameterID { "mix", 1 }, "Dry/Wet", NormalisableRange<float> (0.0f, 1.0f), 1.0f, pct));
    L.add (std::make_unique<F> (ParameterID { "drift", 1 }, "Drift", skewed (0.0f, 20.0f, 3.0f), 1.5f, ct));
    L.add (std::make_unique<F> (ParameterID { "driftRate", 1 }, "Drift Rate", skewed (0.05f, 2.0f, 0.4f), 0.3f, hz));
    L.add (std::make_unique<F> (ParameterID { "window", 1 }, "Window", NormalisableRange<float> (10.0f, 60.0f), 25.0f, ms));
    L.add (std::make_unique<C> (ParameterID { "phaseMode", 1 }, "Phase Mode", phaseModes, 0));

    // --- Estéreo / fase
    L.add (std::make_unique<F> (ParameterID { "width", 1 }, "Width", NormalisableRange<float> (0.0f, 1.0f), 1.0f, pct));
    L.add (std::make_unique<C> (ParameterID { "panMode", 1 }, "Pan Mode", panModes, 1));
    L.add (std::make_unique<C> (ParameterID { "source", 1 }, "Source", sourceModes, 0));
    L.add (std::make_unique<B> (ParameterID { "bassMono", 1 }, "Bass Mono", true));
    L.add (std::make_unique<B> (ParameterID { "monoCheck", 1 }, "Mono Check", false));

    // --- Crossover
    L.add (std::make_unique<F> (ParameterID { "lowX", 1 }, "Low Crossover", skewed (40.0f, 500.0f, 150.0f), 150.0f, hz));
    L.add (std::make_unique<F> (ParameterID { "highX", 1 }, "High Crossover", skewed (1000.0f, 16000.0f, 5000.0f), 8000.0f, hz));
    L.add (std::make_unique<B> (ParameterID { "bandLow", 1 }, "Unison Low", false));
    L.add (std::make_unique<B> (ParameterID { "bandMid", 1 }, "Unison Mid", true));
    L.add (std::make_unique<B> (ParameterID { "bandHigh", 1 }, "Unison High", true));

    // --- Filtro / color de voces
    L.add (std::make_unique<B> (ParameterID { "filterOn", 1 }, "Filter On", false));
    L.add (std::make_unique<C> (ParameterID { "filterType", 1 }, "Filter Type", filterTypes, 1));
    L.add (std::make_unique<F> (ParameterID { "cutoff", 1 }, "Cutoff", skewed (20.0f, 20000.0f, 1000.0f), 300.0f, hz));
    L.add (std::make_unique<F> (ParameterID { "reso", 1 }, "Resonance", NormalisableRange<float> (0.0f, 1.0f), 0.1f, pct));
    L.add (std::make_unique<F> (ParameterID { "drive", 1 }, "Drive", NormalisableRange<float> (0.0f, 1.0f), 0.0f, pct));
    L.add (std::make_unique<F> (ParameterID { "tilt", 1 }, "Tilt", NormalisableRange<float> (-12.0f, 12.0f), 0.0f, db));

    // --- Volumen por voz
    L.add (std::make_unique<C> (ParameterID { "levelShape", 1 }, "Level Shape", levelShapes, 0));
    for (int i = 0; i < 16; ++i)
        L.add (std::make_unique<F> (ParameterID { lvlId (i), 1 }, "Level " + String (i + 1), NormalisableRange<float> (0.0f, 1.0f), 1.0f, pct));

    // --- Modulación
    for (int l = 0; l < 2; ++l)
    {
        const String n = "LFO " + String (l + 1) + " ";
        L.add (std::make_unique<C> (ParameterID { lfoId (l, "Shape"), 1 }, n + "Shape", lfoShapes, 0));
        L.add (std::make_unique<F> (ParameterID { lfoId (l, "Rate"), 1 }, n + "Rate", skewed (0.01f, 20.0f, 1.0f), l == 0 ? 0.2f : 0.5f, hz));
        L.add (std::make_unique<B> (ParameterID { lfoId (l, "Sync"), 1 }, n + "Sync", false));
        L.add (std::make_unique<C> (ParameterID { lfoId (l, "Div"), 1 }, n + "Division", syncDivs, 4));
    }
    L.add (std::make_unique<F> (ParameterID { "envAtk", 1 }, "Env Attack", skewed (0.5f, 200.0f, 20.0f), 10.0f, ms));
    L.add (std::make_unique<F> (ParameterID { "envRel", 1 }, "Env Release", skewed (10.0f, 1000.0f, 200.0f), 150.0f, ms));
    L.add (std::make_unique<F> (ParameterID { "envGain", 1 }, "Env Gain", NormalisableRange<float> (0.0f, 24.0f), 6.0f, db));

    for (int r = 0; r < kNumRoutes; ++r)
    {
        const String n = "Mod " + String (r + 1) + " ";
        L.add (std::make_unique<C> (ParameterID { modId (r, "Src"), 1 }, n + "Source", modSources, 0));
        L.add (std::make_unique<C> (ParameterID { modId (r, "Dst"), 1 }, n + "Destination", modDests, 0));
        L.add (std::make_unique<F> (ParameterID { modId (r, "Amt"), 1 }, n + "Amount", NormalisableRange<float> (-1.0f, 1.0f), 0.0f, pct));
    }

    L.add (std::make_unique<F> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f), 0.0f, db));
    return L;
}

// ---------------------------------------------------------------- presets de fábrica
struct Preset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values; // valores reales (no normalizados); el resto, por defecto
};

inline const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets {
        { "Init", {} },
        { "Subtle Double",   { { "voices", 3 }, { "detune", 8 }, { "blend", 0.4f }, { "width", 0.6f }, { "drift", 1.0f } } },
        { "Supersaw Wall",   { { "voices", 9 }, { "detune", 35 }, { "curve", 0.8f }, { "blend", 0.6f }, { "drift", 2.0f } } },
        { "Wide Vocal",      { { "voices", 4 }, { "detune", 12 }, { "window", 18 }, { "mix", 0.5f }, { "filterOn", 1 },
                               { "filterType", 1 }, { "cutoff", 250 } } },
        { "Mono-Safe Thick", { { "voices", 7 }, { "detune", 15 }, { "width", 0.6f }, { "blend", 0.45f }, { "phaseMode", 1 },
                               { "lowX", 200 }, { "highX", 6000 }, { "bandHigh", 0 } } },
        { "16-Voice Monster",{ { "voices", 16 }, { "detune", 50 }, { "curve", 1.3f }, { "blend", 0.7f }, { "drift", 3.0f },
                               { "tilt", -2.0f }, { "spread", 1 } } },
        { "Lush Pad Motion", { { "voices", 8 }, { "detune", 20 }, { "levelShape", 1 },
                               { "m1Src", 1 }, { "m1Dst", 1 }, { "m1Amt", 0.3f },
                               { "lfo2Shape", 1 }, { "lfo2Rate", 0.1f }, { "m2Src", 2 }, { "m2Dst", 3 }, { "m2Amt", -0.2f } } },
        { "Transient Width", { { "voices", 6 }, { "detune", 22 }, { "m1Src", 3 }, { "m1Dst", 3 }, { "m1Amt", -0.6f },
                               { "envGain", 12 } } },
        { "Dark Thickener",  { { "voices", 5 }, { "detune", 14 }, { "drive", 0.35f }, { "tilt", -4.0f }, { "filterOn", 1 },
                               { "filterType", 0 }, { "cutoff", 4000 } } },
    };
    return presets;
}
} // namespace thickr::params
