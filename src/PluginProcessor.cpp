#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace thickr;

ThickrProcessor::ThickrProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "THICKR", params::createLayout())
{
    scopeIn.assign (kFifoSize, 0.0f);
    scopeOut.assign (kFifoSize, 0.0f);
    cacheParams();
}

void ThickrProcessor::cacheParams()
{
    auto r = [this] (const juce::String& id)
    {
        auto* ptr = apvts.getRawParameterValue (id);
        jassert (ptr != nullptr);
        return ptr;
    };
    p.voices = r ("voices");   p.detune = r ("detune");     p.curve = r ("curve");
    p.spread = r ("spread");   p.blend = r ("blend");       p.mix = r ("mix");
    p.drift = r ("drift");     p.driftRate = r ("driftRate"); p.window = r ("window");
    p.phaseMode = r ("phaseMode");
    p.width = r ("width");     p.panMode = r ("panMode");   p.source = r ("source");
    p.bassMono = r ("bassMono"); p.monoCheck = r ("monoCheck");
    p.lowX = r ("lowX");       p.highX = r ("highX");
    p.bandLow = r ("bandLow"); p.bandMid = r ("bandMid");   p.bandHigh = r ("bandHigh");
    p.filterOn = r ("filterOn"); p.filterType = r ("filterType");
    p.cutoff = r ("cutoff");   p.reso = r ("reso");         p.drive = r ("drive");
    p.tilt = r ("tilt");       p.levelShape = r ("levelShape"); p.output = r ("output");
    for (int i = 0; i < 16; ++i) p.lvl[i] = r (params::lvlId (i));
    for (int l = 0; l < 2; ++l)
    {
        p.lfoShape[l] = r (params::lfoId (l, "Shape"));
        p.lfoRate[l]  = r (params::lfoId (l, "Rate"));
        p.lfoSync[l]  = r (params::lfoId (l, "Sync"));
        p.lfoDiv[l]   = r (params::lfoId (l, "Div"));
    }
    p.envAtk = r ("envAtk"); p.envRel = r ("envRel"); p.envGain = r ("envGain");
    for (int m = 0; m < params::kNumRoutes; ++m)
    {
        p.modSrc[m] = r (params::modId (m, "Src"));
        p.modDst[m] = r (params::modId (m, "Dst"));
        p.modAmt[m] = r (params::modId (m, "Amt"));
    }
    for (int d = 1; d < 10; ++d)
        rangedParam[d] = apvts.getParameter (params::modDestIds[d]);
}

void ThickrProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    engine.prepare (sr);
    filter.prepare (sr);
    saturator.reset();
    tilt.prepare (sr);
    corrMeter.prepare (sr);
    envFollower.prepare (sr);
    lfo[0].reset(); lfo[1].reset();

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) kControlBlock, 2 };
    for (auto* f : { &lowSplit, &highSplit, &lowAllpass })
        f->prepare (spec);
    lowAllpass.setType (juce::dsp::LinkwitzRileyFilterType::allpass);

    mixRamp.snap (get (p.mix));
    outRamp.snap (juce::Decibels::decibelsToGain (get (p.output)));
    const bool needSplit = get (p.bassMono) > 0.5f || get (p.bandLow) < 0.5f || get (p.bandMid) < 0.5f || get (p.bandHigh) < 0.5f;
    splitRamp.snap (needSplit ? 1.0f : 0.0f);
    splitWasOff = ! needSplit;
    monoLowRamp.snap (get (p.bassMono));
    filterRamp.snap (get (p.filterOn));
    driveRamp.snap (get (p.drive));
    tiltRamp.snap (get (p.tilt));
    monoCheckRamp.snap (get (p.monoCheck));
    routeRamp[0].snap (get (p.bassMono) > 0.5f ? 0.0f : get (p.bandLow));
    routeRamp[1].snap (get (p.bandMid));
    routeRamp[2].snap (get (p.bandHigh));
    cutoffSmoothed = get (p.cutoff);

    loadMeasurer.reset (sr, samplesPerBlock);
}

bool ThickrProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo())
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

// Suma de modulación por destino, en espacio normalizado (0..1 del rango del parámetro)
void ThickrProcessor::computeModulation (float modSum[10], const float src[3]) const
{
    std::fill (modSum, modSum + 10, 0.0f);
    for (int m = 0; m < params::kNumRoutes; ++m)
    {
        const int s = (int) get (p.modSrc[m]);
        const int d = (int) get (p.modDst[m]);
        if (s <= 0 || d <= 0 || s > 3 || d > 9) continue;
        modSum[d] += src[s - 1] * get (p.modAmt[m]);
    }
}

float ThickrProcessor::applyMod (const char* id, float base, float normOffset) const
{
    if (normOffset == 0.0f) return base;
    for (int d = 1; d < 10; ++d)
        if (std::strcmp (params::modDestIds[d], id) == 0)
        {
            const auto& range = rangedParam[d]->getNormalisableRange();
            const float n = juce::jlimit (0.0f, 1.0f, range.convertTo0to1 (base) + normOffset);
            return range.convertFrom0to1 (n);
        }
    return base;
}

void ThickrProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    juce::AudioProcessLoadMeasurer::ScopedTimer timer (loadMeasurer, buffer.getNumSamples());

    const int numSamples = buffer.getNumSamples();
    if (getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
    else if (getTotalNumInputChannels() == 0)
        buffer.clear();

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    // Tempo del host para LFO sincronizados
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
            playing = pos->getIsPlaying();
        }

    const bool scope = editorOpen.load (std::memory_order_relaxed);
    envFollower.setTimes (get (p.envAtk), get (p.envRel));
    const float envGain = juce::Decibels::decibelsToGain (get (p.envGain));

    for (int start = 0; start < numSamples; start += kControlBlock)
    {
        const int n = juce::jmin (kControlBlock, numSamples - start);
        float* l = L + start;
        float* r = R + start;

        // ---- Fuentes de modulación (ritmo de control)
        float src[3];
        const double secs = (double) n / sr;
        const double blockPpq = ppq + (double) start / sr * bpm / 60.0;
        for (int k = 0; k < 2; ++k)
        {
            const auto shape = (Lfo::Shape) (int) get (p.lfoShape[k]);
            if (get (p.lfoSync[k]) > 0.5f)
            {
                const double beats = params::syncBeats[juce::jlimit (0, 9, (int) get (p.lfoDiv[k]))];
                const double rate = bpm / 60.0 / beats;
                src[k] = playing ? lfo[k].advance (shape, rate, secs, std::fmod (blockPpq / beats, 1.0))
                                 : lfo[k].advance (shape, rate, secs);
            }
            else
                src[k] = lfo[k].advance (shape, get (p.lfoRate[k]), secs);
        }
        for (int s = 0; s < n; ++s)
            envFollower.push (0.5f * (l[s] + r[s]));
        src[2] = envFollower.get (envGain);

        float mod[10];
        computeModulation (mod, src);

        // ---- Parámetros efectivos
        engineParams.voices      = (int) get (p.voices);
        engineParams.detuneCents = applyMod ("detune", get (p.detune), mod[1]);
        engineParams.curve       = get (p.curve);
        engineParams.spread      = (SpreadMode) (int) get (p.spread);
        engineParams.blend       = applyMod ("blend", get (p.blend), mod[2]);
        engineParams.width       = applyMod ("width", get (p.width), mod[3]);
        engineParams.panMode     = (PanMode) (int) get (p.panMode);
        engineParams.driftCents  = applyMod ("drift", get (p.drift), mod[5]);
        engineParams.driftRate   = get (p.driftRate);
        engineParams.windowMs    = get (p.window);
        engineParams.phaseMode   = (PhaseMode) (int) get (p.phaseMode);
        engineParams.source      = (SourceMode) (int) get (p.source);
        engineParams.levelShape  = (LevelShape) (int) get (p.levelShape);
        for (int i = 0; i < 16; ++i) engineParams.manualLevels[(size_t) i] = get (p.lvl[i]);
        engine.update (engineParams, n, &voiceSnapshot);

        const float mixT    = applyMod ("mix", get (p.mix), mod[4]);
        const float cutoffT = applyMod ("cutoff", get (p.cutoff), mod[6]);
        const float resoV   = applyMod ("reso", get (p.reso), mod[7]);
        const float driveT  = applyMod ("drive", get (p.drive), mod[8]);
        const float tiltT   = applyMod ("tilt", get (p.tilt), mod[9]);

        const bool bassMono = get (p.bassMono) > 0.5f;
        const bool needSplit = bassMono || get (p.bandLow) < 0.5f || get (p.bandMid) < 0.5f || get (p.bandHigh) < 0.5f;

        const float a = 1.0f - std::exp (-(float) n / (0.015f * (float) sr)); // ~15 ms
        mixRamp.setTarget (mixT, n, a);
        outRamp.setTarget (juce::Decibels::decibelsToGain (get (p.output)), n, a);
        splitRamp.setTarget (needSplit ? 1.0f : 0.0f, n, a);
        monoLowRamp.setTarget (bassMono ? 1.0f : 0.0f, n, a);
        filterRamp.setTarget (get (p.filterOn) > 0.5f ? 1.0f : 0.0f, n, a);
        driveRamp.setTarget (driveT, n, a);
        tiltRamp.setTarget (tiltT, n, a);
        monoCheckRamp.setTarget (get (p.monoCheck) > 0.5f ? 1.0f : 0.0f, n, a);
        routeRamp[0].setTarget (bassMono ? 0.0f : (get (p.bandLow) > 0.5f ? 1.0f : 0.0f), n, a);
        routeRamp[1].setTarget (get (p.bandMid) > 0.5f ? 1.0f : 0.0f, n, a);
        routeRamp[2].setTarget (get (p.bandHigh) > 0.5f ? 1.0f : 0.0f, n, a);

        // Cutoff suavizado en dominio logarítmico
        cutoffSmoothed = std::exp (std::log (cutoffSmoothed) + (std::log (juce::jmax (20.0f, cutoffT)) - std::log (cutoffSmoothed)) * 0.25f);
        filter.setParams ((VoiceFilter::Type) (int) get (p.filterType), cutoffSmoothed, resoV);

        const bool splitActive = splitRamp.current > 0.0f || splitRamp.target > 0.0f;
        if (splitActive)
        {
            if (splitWasOff) { lowSplit.reset(); highSplit.reset(); lowAllpass.reset(); }
            const float lx = get (p.lowX);
            const float hx = juce::jmax (get (p.highX), lx * 2.0f);
            lowSplit.setCutoffFrequency (lx);
            highSplit.setCutoffFrequency (hx);
            lowAllpass.setCutoffFrequency (hx);
        }
        splitWasOff = ! splitActive;

        // ---- 1) Crossover: entrada al motor y señal que pasa sin unison
        float engL[kControlBlock], engR[kControlBlock], passL[kControlBlock], passR[kControlBlock];
        for (int s = 0; s < n; ++s)
        {
            const float sm = splitRamp.next();
            const float r0 = routeRamp[0].next(), r1 = routeRamp[1].next(), r2 = routeRamp[2].next();
            const float ml = monoLowRamp.next();
            if (! splitActive)
            {
                engL[s] = l[s]; engR[s] = r[s];
                passL[s] = passR[s] = 0.0f;
                continue;
            }
            float band[3][2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = ch == 0 ? l[s] : r[s];
                float lo, rest, mid, hi;
                lowSplit.processSample (ch, x, lo, rest);
                highSplit.processSample (ch, rest, mid, hi);
                lo = lowAllpass.processSample (ch, lo);
                band[0][ch] = lo; band[1][ch] = mid; band[2][ch] = hi;
            }
            const float loM = 0.5f * (band[0][0] + band[0][1]);
            band[0][0] += (loM - band[0][0]) * ml;
            band[0][1] += (loM - band[0][1]) * ml;

            const float eL = band[0][0] * r0 + band[1][0] * r1 + band[2][0] * r2;
            const float eR = band[0][1] * r0 + band[1][1] * r1 + band[2][1] * r2;
            const float pL = band[0][0] + band[1][0] + band[2][0] - eL;
            const float pR = band[0][1] + band[1][1] + band[2][1] - eR;

            // fundido entre ruta directa y ruta con crossover
            engL[s]  = l[s] + (eL - l[s]) * sm;
            engR[s]  = r[s] + (eR - r[s]) * sm;
            passL[s] = pL * sm;
            passR[s] = pR * sm;
        }

        // ---- 2) Motor de unison
        float wetL[kControlBlock], wetR[kControlBlock];
        engine.process (engL, engR, wetL, wetR, n);

        // ---- 3) Cadena de las voces: drive -> tilt -> filtro
        const bool driveActive  = driveRamp.current > 0.0f || driveRamp.target > 0.0f;
        const bool tiltActive   = tiltRamp.current != 0.0f || tiltRamp.target != 0.0f;
        const bool filterActive = filterRamp.current > 0.0f || filterRamp.target > 0.0f;
        if (! tiltActive) tilt.reset();
        if (! filterActive) filter.reset();
        if (! driveActive) saturator.reset();

        for (int s = 0; s < n; ++s)
        {
            const float dr = driveRamp.next();
            const float tl = tiltRamp.next();
            const float fm = filterRamp.next();
            if (tiltActive) tilt.setTilt (tl);
            const float pre = driveActive ? juce::Decibels::decibelsToGain (dr * 24.0f) : 1.0f;
            const float post = 1.0f / std::sqrt (pre);
            const float driveMix = juce::jmin (1.0f, dr * 4.0f);
            for (int ch = 0; ch < 2; ++ch)
            {
                float x = ch == 0 ? wetL[s] : wetR[s];
                if (driveActive)
                {
                    const float y = saturator.processSample (ch, x * pre) * post;
                    x += (y - x) * driveMix;
                }
                if (tiltActive)   x = tilt.processSample (ch, x);
                if (filterActive) { const float f = filter.processSample (ch, x); x += (f - x) * fm; }
                (ch == 0 ? wetL[s] : wetR[s]) = x;
            }
        }

        // ---- 4) Mezcla, salida, mono check, medidores
        for (int s = 0; s < n; ++s)
        {
            const float mx = mixRamp.next();
            const float g  = outRamp.next();
            const float mc = monoCheckRamp.next();
            const float inMono = 0.5f * (l[s] + r[s]);
            float oL = (passL[s] + engL[s] + (wetL[s] - engL[s]) * mx) * g;
            float oR = (passR[s] + engR[s] + (wetR[s] - engR[s]) * mx) * g;
            corrMeter.push (oL, oR);
            const float m = 0.5f * (oL + oR);
            oL += (m - oL) * mc;
            oR += (m - oR) * mc;
            l[s] = oL;
            r[s] = oR;

            if (scope)
            {
                int s1, n1, s2, n2;
                scopeFifo.prepareToWrite (1, s1, n1, s2, n2);
                if (n1 > 0) { scopeIn[(size_t) s1] = inMono; scopeOut[(size_t) s1] = m; }
                scopeFifo.finishedWrite (n1);
            }
        }

        mixRamp.finish(); outRamp.finish(); splitRamp.finish(); monoLowRamp.finish();
        filterRamp.finish(); driveRamp.finish(); tiltRamp.finish(); monoCheckRamp.finish();
        for (auto& rr : routeRamp) rr.finish();

        modValues[0].store (src[0], std::memory_order_relaxed);
        modValues[1].store (src[1], std::memory_order_relaxed);
        modValues[2].store (src[2], std::memory_order_relaxed);
    }

    corrMeter.flushDenormals();
    envFollower.flushDenormals();
    lowSplit.snapToZero(); highSplit.snapToZero(); lowAllpass.snapToZero();
    correlation.store (corrMeter.get(), std::memory_order_relaxed);
    cpuLoad.store ((float) loadMeasurer.getLoadAsProportion(), std::memory_order_relaxed);
}

// ---------------------------------------------------------------- presets / estado
int ThickrProcessor::getNumPrograms() { return (int) params::factoryPresets().size(); }

const juce::String ThickrProcessor::getProgramName (int index)
{
    const auto& ps = params::factoryPresets();
    return juce::isPositiveAndBelow (index, (int) ps.size()) ? juce::String (ps[(size_t) index].name) : juce::String();
}

void ThickrProcessor::setCurrentProgram (int index)
{
    const auto& ps = params::factoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) ps.size())) return;
    currentProgram = index;

    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
            rp->setValueNotifyingHost (rp->getDefaultValue());

    for (const auto& [id, value] : ps[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
}

juce::ValueTree ThickrProcessor::captureState()
{
    // Se lee cada parámetro directamente (el árbol del APVTS puede ir un paso por detrás)
    auto state = apvts.copyState();
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            auto child = state.getChildWithProperty ("id", rp->getParameterID());
            if (child.isValid())
                child.setProperty ("value", rp->convertFrom0to1 (rp->getValue()), nullptr);
        }
    state.setProperty ("program", currentProgram, nullptr);
    return state;
}

void ThickrProcessor::restoreState (const juce::ValueTree& tree)
{
    if (! tree.hasType (apvts.state.getType())) return;
    currentProgram = tree.getProperty ("program", currentProgram);
    apvts.replaceState (tree.createCopy());
    // Forzar cada valor: replaceState omite parámetros cuyo valor desnormalizado no cambió
    for (auto* param : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            auto child = tree.getChildWithProperty ("id", rp->getParameterID());
            if (child.isValid() && child.hasProperty ("value"))
                rp->setValueNotifyingHost (rp->convertTo0to1 ((float) child.getProperty ("value")));
        }
}

void ThickrProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = captureState().createXml())
        copyXmlToBinary (*xml, destData);
}

void ThickrProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        restoreState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* ThickrProcessor::createEditor()
{
    return new ThickrEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ThickrProcessor();
}
