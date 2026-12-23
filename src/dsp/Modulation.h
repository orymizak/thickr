#pragma once
#include <JuceHeader.h>
#include <cmath>

namespace thickr
{
/** LFO bipolar (-1..1) evaluado a ritmo de control. */
class Lfo
{
public:
    enum Shape { Sine = 0, Triangle, Saw, Square, SampleHold };

    void reset() { phase = 0.0; held = 0.0f; prevPhase = 0.0; }

    /** Avanza 'seconds'. Si syncPhase >= 0 se usa esa fase (sincronía con la posición del host). */
    float advance (Shape shape, double rateHz, double seconds, double syncPhase = -1.0)
    {
        if (syncPhase >= 0.0)
            phase = syncPhase;
        else
            phase = std::fmod (phase + rateHz * seconds, 1.0);

        if (phase < prevPhase || shape != lastShape) // nuevo ciclo
            held = rng.nextFloat() * 2.0f - 1.0f;
        prevPhase = phase;
        lastShape = shape;

        const float p = (float) phase;
        switch (shape)
        {
            case Triangle:   return 1.0f - 4.0f * std::abs (p - 0.5f);
            case Saw:        return 2.0f * p - 1.0f;
            case Square:     return p < 0.5f ? 1.0f : -1.0f;
            case SampleHold: return held;
            case Sine:
            default:         return std::sin (juce::MathConstants<float>::twoPi * p);
        }
    }

private:
    double phase = 0.0, prevPhase = 0.0;
    float held = 0.0f;
    Shape lastShape = Sine;
    juce::Random rng { 0x1F0 };
};

/** Seguidor de envolvente (0..1) con ataque y relajación. */
class EnvelopeFollower
{
public:
    void prepare (double sr) { sampleRate = sr; env = 0.0f; }
    void setTimes (float attackMs, float releaseMs)
    {
        att = std::exp (-1.0f / (juce::jmax (0.1f, attackMs)  * 0.001f * (float) sampleRate));
        rel = std::exp (-1.0f / (juce::jmax (1.0f, releaseMs) * 0.001f * (float) sampleRate));
    }
    inline void push (float x) noexcept
    {
        const float a = std::abs (x);
        env = a > env ? att * env + (1.0f - att) * a : rel * env + (1.0f - rel) * a;
    }
    float get (float gain) const noexcept { return juce::jlimit (0.0f, 1.0f, env * gain); }
    void flushDenormals() noexcept { if (env < 1.0e-12f) env = 0.0f; }

private:
    double sampleRate = 48000.0;
    float env = 0.0f, att = 0.9f, rel = 0.999f;
};
} // namespace thickr
