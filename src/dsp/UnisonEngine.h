#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <vector>

namespace thickr
{
constexpr int kMaxVoices = 16;

enum class SpreadMode { Even = 0, Random };
enum class PanMode    { Linked = 0, Alternate };
enum class PhaseMode  { Random = 0, Spread };
enum class SourceMode { MonoSum = 0, Stereo };
enum class LevelShape { Flat = 0, Bell, V, RampUp, RampDown, Manual };

struct EngineParams
{
    int        voices      = 7;
    float      detuneCents = 18.0f;  // desafinado máximo (±) de las voces exteriores
    float      curve       = 1.0f;   // exponente de reparto
    SpreadMode spread      = SpreadMode::Even;
    float      blend       = 0.5f;   // 0 = solo voz central, 0.5 = iguales, 1 = solo laterales
    float      width       = 1.0f;
    PanMode    panMode     = PanMode::Alternate;
    float      driftCents  = 1.5f;
    float      driftRate   = 0.3f;   // Hz
    float      windowMs    = 25.0f;
    PhaseMode  phaseMode   = PhaseMode::Random;
    SourceMode source      = SourceMode::MonoSum;
    LevelShape levelShape  = LevelShape::Flat;
    std::array<float, kMaxVoices> manualLevels {};
};

/** Información por voz para la interfaz (se escribe desde el hilo de audio). */
struct VoiceSnapshot
{
    std::array<std::atomic<float>, kMaxVoices> cents {};
    std::array<std::atomic<float>, kMaxVoices> pan {};
    std::array<std::atomic<float>, kMaxVoices> level {};
    std::atomic<int> numVoices { 1 };
};

/**
 * Motor de unison para audio arbitrario.
 *
 * Todas las voces leen de un único historial de entrada compartido (una sola escritura por muestra).
 * Cada voz desafinada es un "pitch shifter" de retardo variable: su retardo cambia a ritmo constante
 * (1 - ratio) por muestra, lo que produce un cambio de tono exacto de ratio = 2^(cents/1200).
 * Cuando el retardo llega al borde de la ventana, la lectura salta ("empalme") a otro punto de la
 * ventana elegido por correlación cruzada (estilo WSOLA): el salto cae en un múltiplo del periodo
 * de la señal, así el fundido corto no produce cancelaciones de fase ni batidos.
 * La voz central (número impar de voces) es la señal original sin retardo: coherente en fase con el seco.
 */
class UnisonEngine
{
public:
    UnisonEngine()
    {
        for (int i = 0; i <= kTable; ++i)
        {
            const double s = std::sin (juce::MathConstants<double>::pi * (double) i / kTable);
            fadeTable[(size_t) i] = (float) (s * s);
        }
        juce::Random r (0x7417C4);
        for (auto& j : jitter) j = r.nextFloat() * 2.0f - 1.0f;
    }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        const int needed = (int) std::ceil (0.080 * sampleRate) + 16; // ventana máx 60 ms + margen
        int size = 1;
        while (size < needed) size <<= 1;
        histL.assign ((size_t) size, 0.0f);
        histR.assign ((size_t) size, 0.0f);
        histM.assign ((size_t) size, 0.0f);
        mask = size - 1;
        reset();
    }

    void reset()
    {
        std::fill (histL.begin(), histL.end(), 0.0f);
        std::fill (histR.begin(), histR.end(), 0.0f);
        std::fill (histM.begin(), histM.end(), 0.0f);
        writePos = 0;
        juce::Random r (0x51DE);
        for (int i = 0; i < kNumSlots; ++i)
        {
            auto& v = voices[(size_t) i];
            v = Voice{};
            v.phase = lastPhaseMode == PhaseMode::Spread ? ((float) i + 0.5f) / kMaxVoices : r.nextFloat();
            v.driftTimer = r.nextFloat();
            v.needsInit = true;
        }
        windowSamples = -1.0f;
        firstUpdate = true;
    }

    /** Llamar una vez por bloque de control (antes de process) con el número de muestras que seguirá. */
    void update (const EngineParams& p, int numSamples, VoiceSnapshot* snap)
    {
        const int n = juce::jlimit (1, kMaxVoices, p.voices);
        const float dt = (float) numSamples / (float) sampleRate;

        if (p.phaseMode != lastPhaseMode)
        {
            lastPhaseMode = p.phaseMode;
            juce::Random r (0x51DE);
            for (int i = 0; i < kMaxVoices; ++i)
            {
                auto& v = voices[(size_t) i];
                v.phase = p.phaseMode == PhaseMode::Spread ? ((float) i + 0.5f) / kMaxVoices : r.nextFloat();
                if (v.gL == 0.0f && v.gR == 0.0f) v.needsInit = true; // solo voces en silencio (sin saltos audibles)
            }
        }

        const float targetW = juce::jlimit (5.0f, 60.0f, p.windowMs) * 0.001f * (float) sampleRate;
        windowSamples = windowSamples < 0.0f ? targetW : windowSamples + (targetW - windowSamples) * 0.05f;
        xfLen   = juce::jmax (64, (int) (0.3f * windowSamples));
        corrLen = juce::jmax (64, (int) (0.006 * sampleRate));
        maxDelay = (float) (mask - corrLen - 16);

        const bool odd = (n % 2) == 1;
        const int  centreA = odd ? n / 2 : n / 2 - 1;
        const int  centreB = n / 2;
        const int centrePos = odd ? centreA : -1; // posición de la voz central (señal original)
        // Ranura física de cada posición: la central usa una ranura propia, así al cambiar el número de voces
        // ninguna ranura pasa de "original" a "desafinada" de golpe (evita saltos de forma de onda).
        auto slotOf = [centrePos] (int i) { return i == centrePos ? kCentreSlot : (centrePos >= 0 && i > centrePos ? i - 1 : i); };

        const float centreGain = juce::jmin (1.0f, 2.0f * (1.0f - p.blend));
        const float sideGain   = juce::jmin (1.0f, 2.0f * p.blend);

        std::array<float, kMaxVoices> amp {}, pan {}, cents {};
        float power = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float x = n == 1 ? 0.0f : -1.0f + 2.0f * (float) i / (float) (n - 1);
            if (p.spread == SpreadMode::Random && n > 2 && i != centrePos)
                x = juce::jlimit (-1.0f, 1.0f, x + jitter[(size_t) i] * 0.45f * 2.0f / (float) (n - 1));

            const float warped = std::copysign (std::pow (std::abs (x), juce::jmax (0.05f, p.curve)), x);

            auto& v = voices[(size_t) slotOf (i)];
            // Drift: ruido aleatorio lento y suavizado
            v.driftTimer -= dt * p.driftRate;
            if (v.driftTimer <= 0.0f)
            {
                v.driftTarget = rng.nextFloat() * 2.0f - 1.0f;
                v.driftTimer  = 0.7f + 0.6f * rng.nextFloat();
            }
            v.drift += (v.driftTarget - v.drift) * (1.0f - std::exp (-dt * p.driftRate * 3.0f));

            const bool isCentre = (i == centrePos);
            cents[(size_t) i] = isCentre ? 0.0f : warped * p.detuneCents + v.drift * p.driftCents;

            float lvl = shapeLevel (p, i, n, x);
            const bool centreGroup = (n <= 2) || i == centreA || i == centreB;
            lvl *= centreGroup ? centreGain : sideGain;
            amp[(size_t) i] = lvl;
            power += lvl * lvl;

            const float panPos = p.panMode == PanMode::Alternate
                                   ? ((i % 2 == 0) ? 1.0f : -1.0f) * std::abs (x)
                                   : x;
            pan[(size_t) i] = isCentre ? 0.0f : panPos * p.width;
        }

        const float norm = 1.0f / std::sqrt (juce::jmax (power, 1.0e-6f));
        monoSource = p.source == SourceMode::MonoSum;

        const float alpha = 1.0f - std::exp (-dt / 0.015f); // suavizado de ganancias ~15 ms
        std::array<float, kNumSlots> tL {}, tR {};
        for (int i = 0; i < n; ++i)
        {
            const int slot = slotOf (i);
            auto& v = voices[(size_t) slot];
            {
                const float a = amp[(size_t) i] * norm;
                float gl, gr;
                if (monoSource)
                {
                    const float ang = (pan[(size_t) i] + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                    gl = std::cos (ang) * juce::MathConstants<float>::sqrt2;
                    gr = std::sin (ang) * juce::MathConstants<float>::sqrt2;
                }
                else
                {
                    const float pp = pan[(size_t) i];
                    gl = pp <= 0.0f ? 1.0f : 1.0f - pp;
                    gr = pp >= 0.0f ? 1.0f : 1.0f + pp;
                }
                tL[(size_t) slot] = a * gl;
                tR[(size_t) slot] = a * gr;
                const double ratio = std::pow (2.0, (double) cents[(size_t) i] / 1200.0);
                v.dd = (float) (1.0 - ratio); // cambio de retardo por muestra
            }
        }
        for (int slot = 0; slot < kNumSlots; ++slot)
        {
            auto& v = voices[(size_t) slot];
            if (firstUpdate) { v.tgL = tL[(size_t) slot]; v.tgR = tR[(size_t) slot]; v.gL = v.tgL; v.gR = v.tgR; continue; }
            v.tgL = v.gL + (tL[(size_t) slot] - v.gL) * alpha;
            v.tgR = v.gR + (tR[(size_t) slot] - v.gR) * alpha;
            if (tL[(size_t) slot] == 0.0f && tR[(size_t) slot] == 0.0f && std::abs (v.tgL) + std::abs (v.tgR) < 1.0e-5f)
                v.tgL = v.tgR = 0.0f; // apagar del todo: deja de consumir CPU
        }
        firstUpdate = false;

        if (snap != nullptr)
        {
            snap->numVoices.store (n, std::memory_order_relaxed);
            for (int i = 0; i < kMaxVoices; ++i)
            {
                snap->cents[(size_t) i].store (cents[(size_t) i], std::memory_order_relaxed);
                snap->pan[(size_t) i].store (pan[(size_t) i], std::memory_order_relaxed);
                snap->level[(size_t) i].store (i < n ? amp[(size_t) i] : 0.0f, std::memory_order_relaxed);
            }
        }
    }

    /** Solo voces (wet), normalizadas en potencia. out se sobrescribe. */
    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples) noexcept
    {
        // 1) Escribir historial
        int w = writePos;
        for (int s = 0; s < numSamples; ++s)
        {
            const int idx = (w + s) & mask;
            histL[(size_t) idx] = inL[s];
            histR[(size_t) idx] = inR[s];
            histM[(size_t) idx] = 0.5f * (inL[s] + inR[s]);
        }

        std::fill (outL, outL + numSamples, 0.0f);
        std::fill (outR, outR + numSamples, 0.0f);

        const float W = windowSamples;
        const float invN = 1.0f / (float) numSamples;

        for (int i = 0; i < kNumSlots; ++i)
        {
            auto& v = voices[(size_t) i];
            if (v.gL == 0.0f && v.gR == 0.0f && v.tgL == 0.0f && v.tgR == 0.0f)
                continue; // voz apagada: no consume CPU

            const float dL = (v.tgL - v.gL) * invN;
            const float dR = (v.tgR - v.gR) * invN;
            float gL = v.gL, gR = v.gR;

            if (i == kCentreSlot)
            {
                // Voz central: señal original sin retardo
                for (int s = 0; s < numSamples; ++s)
                {
                    gL += dL; gR += dR;
                    if (monoSource)
                    {
                        const float m = 0.5f * (inL[s] + inR[s]);
                        outL[s] += m * gL;
                        outR[s] += m * gR;
                    }
                    else
                    {
                        outL[s] += inL[s] * gL;
                        outR[s] += inR[s] * gR;
                    }
                }
            }
            else
            {
                if (v.needsInit)
                {
                    v.d = kMinDelay + 8.0f + v.phase * (W - 16.0f);
                    v.xfPos = -1;
                    v.needsInit = false;
                }
                const float dd    = v.dd;
                const float guard = (float) xfLen * std::abs (dd) + 4.0f;
                const float dLo   = kMinDelay + guard;
                const float dHi   = juce::jmin (kMinDelay + W - guard, maxDelay);
                float d = v.d, dn = v.dNew;
                int xf = v.xfPos;
                const float invXf = 1.0f / (float) xfLen;

                for (int s = 0; s < numSamples; ++s)
                {
                    gL += dL; gR += dR;
                    const int base = w + s;
                    d += dd;

                    float yM = 0.0f, yL = 0.0f, yR = 0.0f;
                    if (xf >= 0)
                    {
                        dn += dd;
                        const float wn = fade (0.5f * (float) xf * invXf); // sin²(π/2·p)
                        const float wo = 1.0f - wn;
                        if (monoSource) yM = wo * read (histM, base, d) + wn * read (histM, base, dn);
                        else
                        {
                            yL = wo * read (histL, base, d) + wn * read (histL, base, dn);
                            yR = wo * read (histR, base, d) + wn * read (histR, base, dn);
                        }
                        if (++xf >= xfLen) { d = dn; xf = -1; }
                    }
                    else
                    {
                        if (monoSource) yM = read (histM, base, d);
                        else { yL = read (histL, base, d); yR = read (histR, base, d); }

                        const bool hitTop    = dd > 0.0f && d >= dHi;
                        const bool hitBottom = dd < 0.0f && d <= dLo;
                        if (hitTop || hitBottom || d > maxDelay || d < kMinDelay)
                        {
                            const int jLo = juce::jmax (1, (int) (0.5f * W));
                            const int jHi = juce::jmax (jLo + 1, (int) (W - 2.0f * guard));
                            const bool towardNewer = d > 0.5f * (dLo + dHi); // saltar a un retardo menor
                            const int  j = findSplice (base, d, towardNewer, jLo, jHi);
                            dn = towardNewer ? d - (float) j : d + (float) j;
                            dn = juce::jlimit (kMinDelay, maxDelay, dn);
                            xf = 0;
                        }
                    }

                    if (monoSource) { outL[s] += yM * gL; outR[s] += yM * gR; }
                    else            { outL[s] += yL * gL; outR[s] += yR * gR; }
                }
                v.d = d; v.dNew = dn; v.xfPos = xf;
            }
            v.gL = v.tgL; v.gR = v.tgR;
        }

        writePos = (w + numSamples) & mask;
    }

private:
    static constexpr int   kTable    = 2048;
    static constexpr int   kCentreSlot = kMaxVoices;
    static constexpr int   kNumSlots   = kMaxVoices + 1;
    static constexpr float kMinDelay = 4.0f;

    struct Voice
    {
        float phase = 0.0f;               // posición inicial en la ventana (0..1)
        float dd = 0.0f;                  // cambio de retardo por muestra = 1 - ratio
        float d = 0.0f, dNew = 0.0f;      // retardo activo y retardo entrante (empalme)
        int   xfPos = -1;                 // progreso del fundido; -1 = sin empalme
        bool  needsInit = true;
        float gL = 0.0f, gR = 0.0f, tgL = 0.0f, tgR = 0.0f;
        float drift = 0.0f, driftTarget = 0.0f, driftTimer = 0.0f;
    };

    static float shapeLevel (const EngineParams& p, int i, int n, float x) noexcept
    {
        const float u = n == 1 ? 0.5f : (float) i / (float) (n - 1);
        const float ax = std::abs (x);
        switch (p.levelShape)
        {
            case LevelShape::Bell:     return 1.0f - 0.75f * ax * ax;
            case LevelShape::V:        return 0.25f + 0.75f * ax;
            case LevelShape::RampUp:   return 0.25f + 0.75f * u;
            case LevelShape::RampDown: return 1.0f - 0.75f * u;
            case LevelShape::Manual:   return juce::jlimit (0.0f, 1.0f, p.manualLevels[(size_t) i]);
            case LevelShape::Flat:
            default:                   return 1.0f;
        }
    }

    inline float fade (float ph) const noexcept
    {
        const float f = ph * (float) kTable;
        const int   i = (int) f;
        const float t = f - (float) i;
        return fadeTable[(size_t) i] + t * (fadeTable[(size_t) i + 1] - fadeTable[(size_t) i]);
    }

    // Interpolación Hermite de 4 puntos. Lee 'delay' muestras (fraccionario, >= 3) antes de 'base'.
    inline float read (const std::vector<float>& h, int base, float delay) const noexcept
    {
        const int   di = (int) delay;
        const int   i  = base - di - 1;
        const float t  = 1.0f - (delay - (float) di);
        const float ym1 = h[(size_t) ((i - 1) & mask)];
        const float y0  = h[(size_t) (i & mask)];
        const float y1  = h[(size_t) ((i + 1) & mask)];
        const float y2  = h[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }

    /** Busca el salto j (muestras) que mejor continúa la forma de onda (correlación normalizada máxima).
        Búsqueda gruesa decimada x4 y refinado fino: ~25 k multiplicaciones por empalme (los empalmes son raros). */
    int findSplice (int base, float d, bool towardNewer, int jLo, int jHi) const noexcept
    {
        const int a = base - (int) d;
        const auto& h = histM;
        auto score = [&] (int j, int stride)
        {
            const int b = towardNewer ? a + j : a - j;
            float dot = 0.0f, ea = 0.0f, eb = 0.0f;
            for (int k = 0; k < corrLen; k += stride)
            {
                const float x = h[(size_t) ((a - k) & mask)];
                const float y = h[(size_t) ((b - k) & mask)];
                dot += x * y; ea += x * x; eb += y * y;
            }
            return ea < 1.0e-10f ? -2.0f : dot / std::sqrt (ea * eb + 1.0e-20f);
        };

        int best = (jLo + jHi) / 2;
        float bestScore = -3.0f;
        for (int j = jLo; j <= jHi; j += 4)
        {
            const float sc = score (j, 4);
            if (sc > bestScore) { bestScore = sc; best = j; }
        }
        if (bestScore <= -2.0f) return (jLo + jHi) / 2; // silencio: cualquier salto vale
        const int c = best;
        bestScore = -3.0f;
        for (int j = juce::jmax (jLo, c - 3); j <= juce::jmin (jHi, c + 3); ++j)
        {
            const float sc = score (j, 1);
            if (sc > bestScore) { bestScore = sc; best = j; }
        }
        return best;
    }

    double sampleRate = 48000.0;
    int xfLen = 256, corrLen = 288;
    float maxDelay = 1000.0f;
    std::vector<float> histL, histR, histM;
    int mask = 0, writePos = 0;
    float windowSamples = -1.0f;
    bool monoSource = true, firstUpdate = true;
    PhaseMode lastPhaseMode = PhaseMode::Random;
    std::array<Voice, kNumSlots> voices {};
    std::array<float, kTable + 1> fadeTable {};
    std::array<float, kMaxVoices> jitter {};
    juce::Random rng { 0xD21F7 };
};
} // namespace thickr
