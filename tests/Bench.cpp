// Pruebas offline y benchmark: carga el Thickr.vst3 compilado como lo haría un DAW.
#include <JuceHeader.h>
#include <cmath>
#include <iostream>

using namespace juce;

static std::unique_ptr<AudioPluginInstance> loadPlugin (const String& path, double sr, int block)
{
    AudioPluginFormatManager fm;
    addDefaultFormatsToManager (fm);
    OwnedArray<PluginDescription> types;
    for (auto* f : fm.getFormats())
        if (f->getName() == "VST3")
            f->findAllTypesForFile (types, path);
    if (types.isEmpty()) return nullptr;
    String err;
    auto inst = fm.createPluginInstance (*types[0], sr, block, err);
    if (inst == nullptr) std::cerr << "Error: " << err << "\n";
    return inst;
}

struct Host
{
    AudioPluginInstance& p;
    std::map<String, RangedAudioParameter*> byId;

    explicit Host (AudioPluginInstance& inst) : p (inst)
    {
        for (auto* prm : p.getParameters())
            if (auto* hp = dynamic_cast<HostedAudioProcessorParameter*> (prm))
                byId[hp->getParameterID()] = nullptr, idx[hp->getParameterID()] = prm;
    }
    std::map<String, AudioProcessorParameter*> idx;

    // valor real -> normalizado a partir del texto del parámetro (búsqueda binaria sobre getValueForText no es fiable):
    void setNorm (const String& id, float norm)
    {
        // El wrapper VST3 de JUCE expone los IDs como hash (compatible con Studio One)
        auto it = idx.find (String ((uint32) id.hashCode() & 0x7fffffffu));
        if (it == idx.end()) { std::cerr << "Parametro desconocido: " << id << "\n"; std::exit (3); }
        it->second->setValueNotifyingHost (norm);
    }
    void reset() { for (auto& [id, a] : idx) a->setValueNotifyingHost (a->getDefaultValue()); }
    void preset (int i) { p.setCurrentProgram ((i + 1) % p.getNumPrograms()); p.setCurrentProgram (i); } // forzar recarga
};

// Conversión a normalizado para los rangos conocidos (coincide con Params.h)
static float skewNorm (float v, float lo, float hi, float centre)
{
    NormalisableRange<float> r (lo, hi); r.setSkewForCentre (centre); return r.convertTo0to1 (v);
}

static void render (AudioPluginInstance& p, AudioBuffer<float>& io, int block)
{
    MidiBuffer midi;
    AudioBuffer<float> tmp (2, block);
    for (int pos = 0; pos < io.getNumSamples(); pos += block)
    {
        const int n = jmin (block, io.getNumSamples() - pos);
        AudioBuffer<float> view (io.getArrayOfWritePointers(), 2, pos, n);
        p.processBlock (view, midi);
    }
}

static double rms (const float* x, int n) { double s = 0; for (int i = 0; i < n; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / jmax (1, n)); }

static void writeWav (const File& f, const AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    WavAudioFormat wav;
    if (auto os = f.createOutputStream())
        if (auto w = wav.createWriterFor (os.release(), sr, 2, 24, {}, 0))
        {
            std::unique_ptr<AudioFormatWriter> writer (w);
            writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
}

static AudioBuffer<float> makeSupersaw (double sr, double seconds, float f0)
{
    const int n = (int) (sr * seconds);
    AudioBuffer<float> b (2, n);
    b.clear();
    const float det[] { -0.11f, -0.06f, -0.02f, 0.0f, 0.02f, 0.06f, 0.11f };
    for (float d : det)
    {
        double ph = Random::getSystemRandom().nextDouble();
        const double inc = f0 * std::pow (2.0, d / 12.0) / sr;
        for (int i = 0; i < n; ++i)
        {
            // saw con PolyBLEP
            double t = ph; float v = (float) (2.0 * t - 1.0);
            auto blep = [&] (double tt) { if (tt < inc) { tt /= inc; return tt + tt - tt * tt - 1.0; } if (tt > 1.0 - inc) { tt = (tt - 1.0) / inc; return tt * tt + tt + tt + 1.0; } return 0.0; };
            v -= (float) blep (t);
            b.addSample (0, i, v * 0.08f);
            b.addSample (1, i, v * 0.08f);
            ph += inc; if (ph >= 1.0) ph -= 1.0;
        }
    }
    return b;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const String path = argc > 1 ? String (argv[1]) : String ("build/Thickr_artefacts/Release/VST3/Thickr.vst3");
    const File outDir = File::getCurrentWorkingDirectory().getChildFile ("renders");
    outDir.createDirectory();
    int failures = 0;
    auto check = [&] (bool ok, const String& what) { std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << "\n"; if (! ok) ++failures; };

    const double sr = 48000.0;
    const int block = 256;
    auto plug = loadPlugin (File::getCurrentWorkingDirectory().getChildFile (path).getFullPathName(), sr, block);
    if (! plug) { std::cerr << "No se pudo cargar el plugin\n"; return 2; }
    plug->setPlayConfigDetails (2, 2, sr, block);
    plug->prepareToPlay (sr, block);
    Host h (*plug);
    std::cout << "Plugin: " << plug->getName() << "  latencia=" << plug->getLatencySamples() << "  parametros=" << plug->getParameters().size() << "\n";

    // ---------------------------------------------------------------- 1. Precisión de afinación
    std::cout << "\n1) Precision del detune (seno 440 Hz, 2 voces, sin drift)\n";
    for (float cents : { 5.0f, 20.0f, 50.0f })
    {
        h.reset();
        h.setNorm ("voices", (2 - 1) / 15.0f);
        h.setNorm ("detune", skewNorm (cents, 0, 100, 20));
        h.setNorm ("drift", 0.0f);
        h.setNorm ("width", 0.0f);
        plug->reset();
        const int fftOrder = 19, N = 1 << fftOrder;
        AudioBuffer<float> b (2, N + (int) sr);
        for (int i = 0; i < b.getNumSamples(); ++i)
        { const float v = 0.5f * std::sin (MathConstants<double>::twoPi * 440.0 * i / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
        render (*plug, b, block);
        std::vector<float> data ((size_t) N * 2, 0.0f);
        for (int i = 0; i < N; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / (N - 1)); // Hann
            data[(size_t) i] = b.getSample (0, (int) sr + i) * (float) w;
        }
        dsp::FFT fft (fftOrder);
        fft.performFrequencyOnlyForwardTransform (data.data());
        auto peakNear = [&] (double fTarget)
        {
            const double binHz = sr / N;
            int c = (int) std::round (fTarget / binHz), best = c;
            const double sepBins = 440.0 * (std::pow (2.0, cents / 1200.0) - std::pow (2.0, -cents / 1200.0)) / binHz;
            const int range = jlimit (2, 40, (int) (sepBins / 3.0));
            for (int k = c - range; k <= c + range; ++k) if (data[(size_t) k] > data[(size_t) best]) best = k;
            const double a = std::log (data[(size_t) best - 1] + 1e-12), bb = std::log (data[(size_t) best] + 1e-12), cc = std::log (data[(size_t) best + 1] + 1e-12);
            const double d = 0.5 * (a - cc) / (a - 2 * bb + cc);
            return (best + d) * binHz;
        };
        const double up = peakNear (440.0 * std::pow (2.0, cents / 1200.0));
        const double dn = peakNear (440.0 * std::pow (2.0, -cents / 1200.0));
        const double eUp = 1200.0 * std::log2 (up / 440.0) - cents;
        const double eDn = 1200.0 * std::log2 (dn / 440.0) + cents;
        check (std::abs (eUp) < 0.5 && std::abs (eDn) < 0.5,
               "±" + String (cents, 0) + " ct -> medido " + String (up, 3) + " Hz / " + String (dn, 3) + " Hz (error " + String (eUp, 3) + " / " + String (eDn, 3) + " ct)");
    }

    // ---------------------------------------------------------------- 2. Compatibilidad mono
    std::cout << "\n2) Compatibilidad mono (ajustes por defecto)\n";
    {
        h.preset (0);
        plug->reset();
        { AudioBuffer<float> warm (2, block); warm.clear(); MidiBuffer mm; plug->processBlock (warm, mm); }
        for (auto* prm : plug->getParameters())
            if (StringArray { "Voices", "Width", "Source", "Blend", "Dry/Wet", "Detune" }.contains (prm->getName (32)))
                std::cout << "     " << prm->getName (32) << " = " << prm->getCurrentValueAsText() << "\n";
        const int n = (int) sr * 6;
        // ruido rosa (Paul Kellet)
        AudioBuffer<float> pink (2, n);
        float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
        Random rnd (1);
        for (int i = 0; i < n; ++i)
        {
            const float w = rnd.nextFloat() * 2 - 1;
            b0 = 0.99886f * b0 + w * 0.0555179f; b1 = 0.99332f * b1 + w * 0.0750759f; b2 = 0.96900f * b2 + w * 0.1538520f;
            b3 = 0.86650f * b3 + w * 0.3104856f; b4 = 0.55000f * b4 + w * 0.5329522f; b5 = -0.7616f * b5 - w * 0.0168980f;
            const float v = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f) * 0.05f; b6 = w * 0.115926f;
            pink.setSample (0, i, v); pink.setSample (1, i, v);
        }
        for (int which = 0; which < 2; ++which)
        {
            AudioBuffer<float> src = which == 0 ? pink : makeSupersaw (sr, 6.0, 110.0f);
            AudioBuffer<float> b (src);
            plug->reset();
            render (*plug, b, block);
            const int skip = (int) sr, len = n - skip;
            std::vector<float> monoIn ((size_t) len), monoOut ((size_t) len);
            double lr = 0, ll = 0, rr = 0;
            for (int i = 0; i < len; ++i)
            {
                monoIn[(size_t) i] = 0.5f * (src.getSample (0, skip + i) + src.getSample (1, skip + i));
                const float L = b.getSample (0, skip + i), R = b.getSample (1, skip + i);
                monoOut[(size_t) i] = 0.5f * (L + R);
                lr += L * R; ll += L * L; rr += R * R;
            }
            const double stereoRms = std::sqrt ((ll + rr) / (2.0 * len));
            const double lossVsInput = 20 * std::log10 (rms (monoOut.data(), len) / rms (monoIn.data(), len));
            const double lossVsStereo = 20 * std::log10 (rms (monoOut.data(), len) / stereoRms);
            const double corr = lr / std::sqrt (ll * rr);
            check (lossVsStereo > -3.0 && corr > 0.0,
                   String (which == 0 ? "Ruido rosa" : "Supersaw  ") + ": mono vs estereo " + String (lossVsStereo, 2) + " dB, mono vs entrada "
                       + String (lossVsInput, 2) + " dB, correlacion " + String (corr, 2));
        }
    }

    // ---------------------------------------------------------------- 3. Silencio y denormales
    std::cout << "\n3) Silencio, NaN y denormales\n";
    {
        h.preset (5); // 16 voces
        h.setNorm ("filterOn", 1.0f); h.setNorm ("drive", 0.5f);
        plug->reset();
        AudioBuffer<float> b (2, (int) sr * 10);
        b.clear();
        b.setSample (0, 0, 1.0f); b.setSample (1, 0, 1.0f);
        render (*plug, b, block);
        bool finite = true; float tailMax = 0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float v = b.getSample (ch, i);
                if (! std::isfinite (v)) finite = false;
                if (i > (int) sr * 9) tailMax = jmax (tailMax, std::abs (v));
            }
        check (finite, "Sin NaN/Inf tras impulso + 10 s de silencio");
        check (tailMax < 1.0e-6f, "La cola decae (max ultimo segundo = " + String (tailMax, 10) + ")");
    }

    // ---------------------------------------------------------------- 4. Saltos de parámetros (clics)
    std::cout << "\n4) Automatizacion brusca (deteccion de clics)\n";
    {
        auto runJumps = [&] (bool automate)
        {
            h.preset (0);
            plug->reset();
            const int n = (int) sr * 4;
            AudioBuffer<float> b (2, n);
            for (int i = 0; i < n; ++i) { const float v = 0.3f * std::sin (MathConstants<double>::twoPi * 220.0 * i / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
            Random rnd (7);
            MidiBuffer midi;
            float maxStep = 0;
            float prevL = 0;
            const char* ids[] { "voices", "detune", "blend", "width", "mix", "bassMono", "filterOn", "cutoff", "drive", "tilt", "bandMid", "monoCheck", "levelShape" };
            for (int pos = 0; pos < n; pos += block)
            {
                if (automate && (pos / block) % 8 == 0)
                    for (auto* id : ids) h.setNorm (id, rnd.nextFloat());
                AudioBuffer<float> view (b.getArrayOfWritePointers(), 2, pos, jmin (block, n - pos));
                plug->processBlock (view, midi);
            }
            int where = 0;
            prevL = b.getSample (0, (int) sr / 2 - 1);
            for (int i = (int) sr / 2; i < n; ++i) { const float v = b.getSample (0, i); if (std::abs (v - prevL) > maxStep) { maxStep = std::abs (v - prevL); where = i; } prevL = v; }
            if (! automate)
            {
                std::cout << "     max en muestra " << where << ":";
                for (int i = where - 4; i <= where + 4; ++i) std::cout << " " << String (b.getSample (0, i), 4);
                std::cout << "\n";
            }
            return maxStep;
        };
        const float stat = runJumps (false);
        const float jump = runJumps (true);
        check (jump < stat * 4.0f + 0.05f, "Paso maximo entre muestras: estatico " + String (stat, 4) + ", automatizado " + String (jump, 4));
    }

    // ---------------------------------------------------------------- 5. Estado
    std::cout << "\n5) Guardar / restaurar estado\n";
    {
        h.preset (6);
        MemoryBlock mb; plug->getStateInformation (mb);
        const float before = plug->getParameters()[1]->getValue();
        h.preset (0);
        plug->setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (plug->getParameters()[1]->getValue() - before) < 1e-6f, "Estado restaurado (" + String ((int) mb.getSize()) + " bytes)");
    }

    // ---------------------------------------------------------------- 6. CPU
    std::cout << "\n6) CPU por instancia (peor caso: 16 voces estereo + crossover + filtro + drive + tilt + 8 mods)\n";
    double worst = 0;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int bs : { 64, 256, 1024 })
        {
            plug->releaseResources();
            plug->setPlayConfigDetails (2, 2, rate, bs);
            plug->prepareToPlay (rate, bs);
            h.preset (5);
            h.setNorm ("source", 1.0f); h.setNorm ("filterOn", 1.0f); h.setNorm ("drive", 0.4f);
            h.setNorm ("bandHigh", 0.0f);
            for (int m = 1; m <= 8; ++m) { h.setNorm ("m" + String (m) + "Src", 0.34f); h.setNorm ("m" + String (m) + "Dst", (m % 9) / 9.0f); h.setNorm ("m" + String (m) + "Amt", 0.7f); }
            AudioBuffer<float> b = makeSupersaw (rate, 10.0, 110.0f);
            const auto t0 = Time::getHighResolutionTicks();
            render (*plug, b, bs);
            const double secs = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
            const double pct = 100.0 * secs / 10.0;
            worst = jmax (worst, pct);
            std::cout << "     " << String (rate / 1000.0, 1) << " kHz, buffer " << String (bs).paddedLeft (' ', 4) << ": " << String (pct, 2) << " % de un nucleo\n";
            if (rate == 48000.0 && bs == 256) check (pct <= 3.0, "Objetivo R7 (<= 3 % a 48 kHz / 256): " + String (pct, 2) + " %");
        }

    // ---------------------------------------------------------------- 7. Renders para escuchar
    std::cout << "\n7) Renders WAV en " << outDir.getFullPathName() << "\n";
    {
        plug->releaseResources();
        plug->setPlayConfigDetails (2, 2, sr, block);
        plug->prepareToPlay (sr, block);
        AudioBuffer<float> dry = makeSupersaw (sr, 6.0, 110.0f);
        // seco: una sola onda de sierra para que se note el efecto
        AudioBuffer<float> single (2, dry.getNumSamples());
        { double ph = 0; for (int i = 0; i < single.getNumSamples(); ++i) { const float v = (float) (2 * ph - 1) * 0.3f; single.setSample (0, i, v); single.setSample (1, i, v); ph += 110.0 / sr; if (ph >= 1) ph -= 1; } }
        writeWav (outDir.getChildFile ("00_dry_saw.wav"), single, sr);
        for (int pi = 0; pi < plug->getNumPrograms(); ++pi)
        {
            h.preset (pi);
            plug->reset();
            AudioBuffer<float> b (single);
            render (*plug, b, block);
            writeWav (outDir.getChildFile (String (pi + 1).paddedLeft ('0', 2) + "_" + plug->getProgramName (pi).replaceCharacter (' ', '_') + ".wav"), b, sr);
        }
        std::cout << "     " << plug->getNumPrograms() + 1 << " archivos\n";
    }

    plug->releaseResources();
    std::cout << "\nResultado: " << (failures == 0 ? "TODO OK" : String (failures) + " fallo(s)") << "\n";
    return failures == 0 ? 0 : 1;
}
