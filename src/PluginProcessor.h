#pragma once
#include <JuceHeader.h>
#include "Params.h"
#include "dsp/UnisonEngine.h"
#include "dsp/WetChain.h"
#include "dsp/Modulation.h"

class ThickrProcessor final : public juce::AudioProcessor
{
public:
    ThickrProcessor();
    ~ThickrProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    juce::ValueTree captureState();
    void restoreState (const juce::ValueTree&);

    // ---- Datos para la interfaz (lectura sin bloqueos)
    thickr::VoiceSnapshot voiceSnapshot;
    std::atomic<float> correlation { 1.0f };
    std::atomic<float> cpuLoad { 0.0f };
    std::atomic<float> modValues[3] {}; // LFO1, LFO2, Env
    std::atomic<bool>  editorOpen { false };

    static constexpr int kFifoSize = 8192;
    juce::AbstractFifo scopeFifo { kFifoSize };
    std::vector<float> scopeIn, scopeOut;

private:
    static constexpr int kControlBlock = 32;

    struct Ramp
    {
        float current = 0.0f, target = 0.0f, step = 0.0f;
        void snap (float v) { current = target = v; step = 0.0f; }
        /** Objetivo suavizado exponencialmente (alpha) y rampa lineal dentro del bloque. */
        void setTarget (float v, int n, float alpha)
        {
            target = current + (v - current) * alpha;
            if (std::abs (target - v) < 1.0e-4f) target = v;
            step = (target - current) / (float) n;
        }
        inline float next() noexcept { current += step; return current; }
        void finish() { current = target; step = 0.0f; }
    };

    using AP = std::atomic<float>*;
    struct ParamRefs
    {
        AP voices, detune, curve, spread, blend, mix, drift, driftRate, window, phaseMode;
        AP width, panMode, source, bassMono, monoCheck, lowX, highX, bandLow, bandMid, bandHigh;
        AP filterOn, filterType, cutoff, reso, drive, tilt, levelShape, output;
        AP lvl[16];
        AP lfoShape[2], lfoRate[2], lfoSync[2], lfoDiv[2];
        AP envAtk, envRel, envGain;
        AP modSrc[thickr::params::kNumRoutes], modDst[thickr::params::kNumRoutes], modAmt[thickr::params::kNumRoutes];
    } p {};

    static float get (AP a) noexcept { return a->load (std::memory_order_relaxed); }
    void cacheParams();
    void computeModulation (float modSum[10], const float src[3]) const;
    float applyMod (const char* id, float base, float normOffset) const;
    juce::RangedAudioParameter* rangedParam[10] {};

    double sr = 48000.0;
    thickr::UnisonEngine engine;
    thickr::EngineParams engineParams;
    thickr::VoiceFilter filter;
    thickr::AdaaSaturator saturator;
    thickr::TiltEq tilt;
    thickr::CorrelationMeter corrMeter;
    thickr::Lfo lfo[2];
    thickr::EnvelopeFollower envFollower;

    juce::dsp::LinkwitzRileyFilter<float> lowSplit, highSplit, lowAllpass;

    Ramp mixRamp, outRamp, splitRamp, monoLowRamp, filterRamp, driveRamp, tiltRamp, monoCheckRamp;
    Ramp routeRamp[3];
    float cutoffSmoothed = 1000.0f;
    bool  splitWasOff = true;

    juce::AudioProcessLoadMeasurer loadMeasurer;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThickrProcessor)
};
