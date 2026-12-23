#pragma once
#include <JuceHeader.h>
#include <cmath>

namespace thickr
{
/** Filtro de variable de estado TPT (Zavalishin), estéreo. Estable con modulación rápida. */
class VoiceFilter
{
public:
    enum Type { LowPass = 0, HighPass, BandPass, Notch };

    void prepare (double sr) { sampleRate = sr; reset(); }
    void reset() { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.0f; }

    void setParams (Type t, float cutoffHz, float resonance) noexcept
    {
        type = t;
        const float fc = juce::jlimit (20.0f, (float) (sampleRate * 0.45), cutoffHz);
        g = std::tan (juce::MathConstants<float>::pi * fc / (float) sampleRate);
        const float q = 0.707f * std::pow (16.0f, juce::jlimit (0.0f, 1.0f, resonance));
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    inline float processSample (int ch, float x) noexcept
    {
        const float v3 = x - ic2[ch];
        const float v1 = a1 * ic1[ch] + a2 * v3;
        const float v2 = ic2[ch] + a2 * ic1[ch] + a3 * v3;
        ic1[ch] = 2.0f * v1 - ic1[ch];
        ic2[ch] = 2.0f * v2 - ic2[ch];
        switch (type)
        {
            case HighPass: return x - k * v1 - v2;
            case BandPass: return v1;
            case Notch:    return x - k * v1;
            case LowPass:
            default:       return v2;
        }
    }

private:
    double sampleRate = 48000.0;
    Type type = LowPass;
    float g = 0.1f, k = 1.4f, a1 = 0, a2 = 0, a3 = 0;
    float ic1[2] {}, ic2[2] {};
};

/** Saturación tanh con antialiasing por antiderivada (ADAA de 1.er orden): sin sobremuestreo ni latencia. */
class AdaaSaturator
{
public:
    void reset() { xPrev[0] = xPrev[1] = 0.0f; fPrev[0] = fPrev[1] = 0.0f; }

    inline float processSample (int ch, float x) noexcept
    {
        const float f = logCosh (x);
        const float dx = x - xPrev[ch];
        float y;
        if (std::abs (dx) < 1.0e-4f)
            y = std::tanh (0.5f * (x + xPrev[ch]));
        else
            y = (f - fPrev[ch]) / dx;
        xPrev[ch] = x;
        fPrev[ch] = f;
        return y;
    }

private:
    static inline float logCosh (float x) noexcept
    {
        const float ax = std::abs (x);
        return ax + std::log1p (std::exp (-2.0f * ax)) - 0.69314718f;
    }
    float xPrev[2] {}, fPrev[2] {};
};

/** Tilt EQ: separación de 1 polo a 800 Hz; inclina graves/agudos ±dB. */
class TiltEq
{
public:
    void prepare (double sr)
    {
        coeff = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 800.0f / (float) sr);
        reset();
    }
    void reset() { lp[0] = lp[1] = 0.0f; }

    void setTilt (float db) noexcept
    {
        gLow  = juce::Decibels::decibelsToGain (-0.5f * db);
        gHigh = juce::Decibels::decibelsToGain ( 0.5f * db);
    }

    inline float processSample (int ch, float x) noexcept
    {
        lp[ch] += coeff * (x - lp[ch]);
        return lp[ch] * gLow + (x - lp[ch]) * gHigh;
    }

private:
    float coeff = 0.1f, gLow = 1.0f, gHigh = 1.0f;
    float lp[2] {};
};

/** Medidor de correlación estéreo (+1 mono, 0 sin relación, -1 fase invertida). */
class CorrelationMeter
{
public:
    void prepare (double sr) { decay = std::exp (-1.0f / (0.3f * (float) sr)); lr = ll = rr = 0.0f; }

    inline void push (float l, float r) noexcept
    {
        lr = decay * lr + (1.0f - decay) * l * r;
        ll = decay * ll + (1.0f - decay) * l * l;
        rr = decay * rr + (1.0f - decay) * r * r;
    }

    float get() const noexcept
    {
        const float den = std::sqrt (ll * rr);
        return den > 1.0e-9f ? juce::jlimit (-1.0f, 1.0f, lr / den) : 1.0f;
    }

    void flushDenormals() noexcept
    {
        if (ll < 1.0e-20f) { lr = ll = rr = 0.0f; }
    }

private:
    float decay = 0.999f, lr = 0, ll = 0, rr = 0;
};
} // namespace thickr
