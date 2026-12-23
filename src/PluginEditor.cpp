#include "PluginEditor.h"

using namespace thickr;
using namespace thickr::ui;

namespace
{
juce::File userPresetDir()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Thickr").getChildFile ("Presets");
}
constexpr int kUserIdBase = 1000;
}

ThickrEditor::ThickrEditor (ThickrProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      voiceDisplay (p.voiceSnapshot, p.apvts), levelBars (p.apvts)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.setSize (kBaseW, kBaseH);

    // ---- Cabecera
    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &prevBtn, &nextBtn, &saveBtn, &cpuLabel })
        content.addAndMakeVisible (c);
    presetBox.setTextWhenNothingSelected ("Preset");
    presetBox.onChange = [this] { loadPresetFromCombo(); };
    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (+1); };
    saveBtn.onClick = [this] { savePreset(); };
    saveBtn.setTooltip ("Guardar preset de usuario");
    cpuLabel.setFont (uiFont (11.0f));
    cpuLabel.setColour (juce::Label::textColourId, colours::dim);
    cpuLabel.setJustificationType (juce::Justification::centredRight);
    refreshPresetList();

    // ---- Controles
    knob ("voices", "VOICES");  knob ("blend", "BLEND");  knob ("mix", "DRY/WET");
    choice ("spread", "SPREAD"); choice ("phaseMode", "PHASE");
    knob ("detune", "DETUNE");  knob ("curve", "CURVE");  knob ("window", "WINDOW");
    knob ("drift", "DRIFT");    knob ("driftRate", "DRIFT RATE");
    knob ("width", "WIDTH");    choice ("panMode", "PAN MODE"); choice ("source", "SOURCE");
    toggle ("bassMono", "BASS MONO"); toggle ("monoCheck", "MONO CHECK");
    toggle ("filterOn", "ON");  choice ("filterType", {});
    knob ("cutoff", "CUTOFF");  knob ("reso", "RES");     knob ("drive", "DRIVE"); knob ("tilt", "TILT");
    choice ("levelShape", {});
    knob ("lowX", "LOW X");     knob ("highX", "HIGH X");
    toggle ("bandLow", "LOW");  toggle ("bandMid", "MID");  toggle ("bandHigh", "HIGH");
    for (int l = 0; l < 2; ++l)
    {
        choice (params::lfoId (l, "Shape"), {});
        knob (params::lfoId (l, "Rate"), "RATE");
        toggle (params::lfoId (l, "Sync"), "SYNC");
        choice (params::lfoId (l, "Div"), {});
        content.addAndMakeVisible (lfoLed[l]);
    }
    knob ("envAtk", "ATTACK"); knob ("envRel", "RELEASE"); knob ("envGain", "GAIN");
    content.addAndMakeVisible (envLed);
    knob ("output", "OUTPUT");
    const char* subNames[] { "LFO 1", "LFO 2", "ENVELOPE" };
    for (int i = 0; i < 3; ++i)
    {
        subLabels[i].setText (subNames[i], juce::dontSendNotification);
        subLabels[i].setFont (uiFont (11.0f));
        subLabels[i].setColour (juce::Label::textColourId, colours::accent2);
        subLabels[i].setBorderSize ({});
        content.addAndMakeVisible (subLabels[i]);
    }

    for (int r = 0; r < params::kNumRoutes; ++r)
    {
        modRows.push_back (std::make_unique<ModRow> (proc.apvts, r));
        content.addAndMakeVisible (*modRows.back());
    }

    content.addAndMakeVisible (voiceDisplay);
    content.addAndMakeVisible (levelBars);
    content.addAndMakeVisible (spectrum);
    content.addAndMakeVisible (corrBar);

    // Colores secundarios
    for (auto id : { "drift", "driftRate" })
        static_cast<Knob*> (byId[id])->slider.setColour (juce::Slider::rotarySliderFillColourId, colours::accent2);
    for (auto id : { "lfo1Rate", "lfo2Rate", "envAtk", "envRel", "envGain" })
        static_cast<Knob*> (byId[id])->slider.setColour (juce::Slider::rotarySliderFillColourId, colours::accent2);

    layoutContent();

    // Escalable 70 %–200 % manteniendo proporción
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) kBaseW / kBaseH);
    setResizeLimits (kBaseW * 7 / 10, kBaseH * 7 / 10, kBaseW * 2, kBaseH * 2);
    setSize (kBaseW, kBaseH);

    proc.editorOpen.store (true);
    startTimerHz (30);
}

ThickrEditor::~ThickrEditor()
{
    proc.editorOpen.store (false);
    stopTimer();
    setLookAndFeel (nullptr);
}

Knob* ThickrEditor::knob (const juce::String& id, const juce::String& label)
{
    knobs.push_back (std::make_unique<Knob> (proc.apvts, id, label, this));
    content.addAndMakeVisible (*knobs.back());
    byId[id] = knobs.back().get();
    return knobs.back().get();
}

Choice* ThickrEditor::choice (const juce::String& id, const juce::String& label)
{
    choices.push_back (std::make_unique<Choice> (proc.apvts, id, label));
    content.addAndMakeVisible (*choices.back());
    byId[id] = choices.back().get();
    return choices.back().get();
}

Toggle* ThickrEditor::toggle (const juce::String& id, const juce::String& label)
{
    toggles.push_back (std::make_unique<Toggle> (proc.apvts, id, label));
    content.addAndMakeVisible (*toggles.back());
    byId[id] = toggles.back().get();
    return toggles.back().get();
}

void ThickrEditor::paint (juce::Graphics& g) { g.fillAll (colours::bg); }

void ThickrEditor::resized()
{
    const float scale = (float) getWidth() / (float) kBaseW;
    content.setTransform (juce::AffineTransform::scale (scale));
    content.setBounds (0, 0, kBaseW, kBaseH);
}

void ThickrEditor::Content::paint (juce::Graphics& g)
{
    using namespace juce;
    g.fillAll (colours::bg);

    auto head = getLocalBounds().removeFromTop (48);
    g.setColour (colours::header);
    g.fillRect (head);
    g.setColour (colours::text);
    g.setFont (uiFont (26.0f));
    g.drawText ("THICKR", head.withTrimmedLeft (16).removeFromLeft (130), Justification::centredLeft);
    g.setColour (colours::accent);
    g.setFont (uiFont (10.0f));
    g.drawText ("UNISON ENGINE", head.withTrimmedLeft (136).removeFromLeft (100), Justification::centredLeft);

    for (const auto& [title, r] : sections)
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (r.toFloat(), 6.0f);
        g.setColour (colours::panelEdge);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.0f);
        g.setColour (colours::accent);
        g.fillRect (r.getX() + 10, r.getY() + 9, 3, 11);
        g.setColour (colours::text);
        g.setFont (uiFont (12.0f));
        g.drawText (title, r.getX() + 18, r.getY() + 5, r.getWidth() - 24, 18, Justification::centredLeft);
    }
}

void ThickrEditor::layoutContent()
{
    using R = juce::Rectangle<int>;
    auto& S = content.sections;
    S.clear();
    auto place = [this] (const juce::String& id, R r) { if (auto* c = byId[id]) c->setBounds (r); };
    auto knobRow = [&] (std::initializer_list<const char*> ids, R area)
    {
        const int w = area.getWidth() / (int) ids.size();
        for (auto* id : ids) place (id, area.removeFromLeft (w).reduced (3, 0));
    };
    auto section = [&] (const juce::String& title, R r) { S.push_back ({ title, r }); return r.withTrimmedTop (26).reduced (8, 4); };

    // ---- Cabecera
    prevBtn.setBounds (300, 12, 26, 24);
    presetBox.setBounds (330, 12, 260, 24);
    nextBtn.setBounds (594, 12, 26, 24);
    saveBtn.setBounds (628, 12, 56, 24);
    cpuLabel.setBounds (760, 12, 150, 24);
    place ("output", R (920, 2, 64, 46));
    if (auto* k = static_cast<Knob*> (byId["output"])) k->name = "OUT";

    // ---- Fila 1
    {
        auto a = section ("VOICES", R (10, 56, 236, 178));
        knobRow ({ "voices", "blend", "mix" }, a.removeFromTop (84));
        a.removeFromTop (8);
        place ("spread", a.removeFromLeft (a.getWidth() / 2).reduced (4, 0).withHeight (38));
        place ("phaseMode", a.reduced (4, 0).withHeight (38));
    }
    {
        auto a = section ("DETUNE", R (254, 56, 236, 178));
        knobRow ({ "detune", "curve", "window" }, a.removeFromTop (84));
        knobRow ({ "drift", "driftRate" }, a.removeFromTop (60).reduced (30, 0));
    }
    {
        auto a = section ("STEREO", R (498, 56, 236, 178));
        auto top = a.removeFromTop (96);
        place ("width", top.removeFromLeft (80).reduced (2, 6));
        place ("panMode", top.removeFromTop (44).reduced (4, 2));
        place ("source", top.removeFromTop (44).reduced (4, 2));
        a.removeFromTop (8);
        place ("bassMono", a.removeFromLeft (a.getWidth() / 2).reduced (4, 4).withHeight (28));
        place ("monoCheck", a.reduced (4, 4).withHeight (28));
    }
    {
        auto a = section ("VOICE FILTER", R (742, 56, 248, 178));
        auto top = a.removeFromTop (30);
        place ("filterOn", top.removeFromLeft (50).reduced (2));
        place ("filterType", top.reduced (4, 2));
        a.removeFromTop (14);
        knobRow ({ "cutoff", "reso", "drive", "tilt" }, a.removeFromTop (80));
    }

    // ---- Fila 2
    {
        auto a = section ("VOICE MAP  |  DETUNE / PAN / LEVEL", R (10, 242, 480, 200));
        voiceDisplay.setBounds (a.withTrimmedTop (2));
    }
    {
        auto a = section ("VOICE LEVELS", R (498, 242, 236, 200));
        place ("levelShape", a.removeFromTop (24));
        a.removeFromTop (6);
        levelBars.setBounds (a);
    }
    {
        auto a = section ("CROSSOVER  |  UNISON BANDS", R (742, 242, 248, 200));
        knobRow ({ "lowX", "highX" }, a.removeFromTop (86).reduced (20, 0));
        a.removeFromTop (10);
        const int w = a.getWidth() / 3;
        place ("bandLow",  a.removeFromLeft (w).reduced (4, 0).withHeight (28));
        place ("bandMid",  a.removeFromLeft (w).reduced (4, 0).withHeight (28));
        place ("bandHigh", a.reduced (4, 0).withHeight (28));
    }

    // ---- Fila 3
    {
        auto a = section ("MOD SOURCES", R (10, 450, 430, 240));
        for (int l = 0; l < 2; ++l)
        {
            auto col = a.removeFromLeft (148).reduced (4, 0);
            subLabels[l].setBounds (col.removeFromTop (14));
            lfoLed[l].setBounds (col.removeFromTop (6));
            col.removeFromTop (4);
            place (params::lfoId (l, "Shape"), col.removeFromTop (24));
            col.removeFromTop (4);
            place (params::lfoId (l, "Rate"), col.removeFromTop (84).reduced (24, 0));
            col.removeFromTop (6);
            place (params::lfoId (l, "Sync"), col.removeFromLeft (52).withHeight (24));
            place (params::lfoId (l, "Div"), col.withTrimmedLeft (6).withHeight (24));
        }
        auto col = a.reduced (4, 0);
        subLabels[2].setBounds (col.removeFromTop (14));
        envLed.setBounds (col.removeFromTop (6));
        col.removeFromTop (4);
        place ("envGain", col.removeFromTop (70));
        knobRow ({ "envAtk", "envRel" }, col.removeFromTop (70));
    }
    {
        auto a = section ("MOD MATRIX", R (448, 450, 300, 240));
        for (auto& row : modRows)
            row->setBounds (a.removeFromTop (24).reduced (0, 1));
    }
    {
        auto a = section ("ANALYZER", R (756, 450, 234, 240));
        spectrum.setBounds (a.removeFromTop (150));
        a.removeFromTop (10);
        corrBar.setBounds (a.removeFromTop (34));
    }
    content.repaint();
}

void ThickrEditor::timerCallback()
{
    voiceDisplay.repaint();
    levelBars.repaint();
    if (proc.editorOpen.load())
        spectrum.pull (proc.scopeFifo, proc.scopeIn, proc.scopeOut, proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0);
    corrBar.setValue (proc.correlation.load());
    lfoLed[0].setValue (proc.modValues[0].load(), true);
    lfoLed[1].setValue (proc.modValues[1].load(), true);
    envLed.setValue (proc.modValues[2].load(), false);
    // Solo desarrollo: THICKR_SNAPSHOT=/ruta.png guarda una captura de la interfaz
    if (! snapshotDone && ++snapshotTicks == 45)
    {
        snapshotDone = true;
        const auto path = juce::SystemStats::getEnvironmentVariable ("THICKR_SNAPSHOT", {});
        if (path.isNotEmpty())
        {
            juce::File f (path);
            f.deleteFile();
            juce::PNGImageFormat png;
            if (auto os = f.createOutputStream())
                png.writeImageToStream (content.createComponentSnapshot (content.getLocalBounds(), true, 1.5f), *os);
        }
    }
    // Atenuar controles inactivos
    const bool filterOn = proc.apvts.getRawParameterValue ("filterOn")->load() > 0.5f;
    for (auto id : { "filterType", "cutoff", "reso" })
        if (auto* c = byId[id]) c->setAlpha (filterOn ? 1.0f : 0.4f);
    const bool bassMono = proc.apvts.getRawParameterValue ("bassMono")->load() > 0.5f;
    if (auto* c = static_cast<Toggle*> (byId["bandLow"])) { c->setAlpha (bassMono ? 0.35f : 1.0f); c->button.setTooltip (bassMono ? "Desactivado: Bass Mono deja los graves sin unison" : "Unison en la banda grave"); }
    for (int l = 0; l < 2; ++l)
    {
        const bool sync = proc.apvts.getRawParameterValue (params::lfoId (l, "Sync"))->load() > 0.5f;
        if (auto* c = byId[params::lfoId (l, "Rate")]) c->setAlpha (sync ? 0.4f : 1.0f);
        if (auto* c = byId[params::lfoId (l, "Div")])  c->setAlpha (sync ? 1.0f : 0.4f);
    }
    cpuLabel.setText ("CPU " + juce::String (proc.cpuLoad.load() * 100.0f, 1) + " %", juce::dontSendNotification);

    if (proc.getCurrentProgram() != lastProgram)
    {
        lastProgram = proc.getCurrentProgram();
        presetBox.setSelectedId (lastProgram + 1, juce::dontSendNotification);
    }
}

// ---------------------------------------------------------------- presets
void ThickrEditor::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);
    presetBox.addSectionHeading ("Factory");
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);

    userPresets = userPresetDir().findChildFiles (juce::File::findFiles, false, "*.thickr");
    userPresets.sort();
    if (! userPresets.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("User (" + userPresetDir().getFullPathName() + ")");
        for (int i = 0; i < userPresets.size(); ++i)
            presetBox.addItem (userPresets[i].getFileNameWithoutExtension(), kUserIdBase + i);
    }
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
}

void ThickrEditor::loadPresetFromCombo()
{
    const int id = presetBox.getSelectedId();
    if (id <= 0) return;
    if (id < kUserIdBase)
    {
        proc.setCurrentProgram (id - 1);
        lastProgram = id - 1;
        return;
    }
    const auto file = userPresets[id - kUserIdBase];
    if (auto xml = juce::XmlDocument::parse (file))
        proc.restoreState (juce::ValueTree::fromXml (*xml));
}

void ThickrEditor::stepPreset (int delta)
{
    const int count = presetBox.getNumItems();
    if (count == 0) return;
    int idx = presetBox.getSelectedItemIndex();
    idx = (idx + delta + count) % count;
    presetBox.setSelectedItemIndex (idx, juce::sendNotification);
}

void ThickrEditor::savePreset()
{
    userPresetDir().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Guardar preset", userPresetDir().getChildFile ("Mi preset.thickr"), "*.thickr");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == juce::File()) return;
                              f = f.withFileExtension ("thickr");
                              if (auto xml = proc.captureState().createXml())
                                  xml->writeTo (f);
                              refreshPresetList();
                              for (int i = 0; i < userPresets.size(); ++i)
                                  if (userPresets[i] == f)
                                      presetBox.setSelectedId (kUserIdBase + i, juce::dontSendNotification);
                          });
}
